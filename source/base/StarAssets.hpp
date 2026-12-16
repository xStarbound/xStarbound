#ifndef STAR_ASSETS_HPP
#define STAR_ASSETS_HPP

#include "StarAssetDelta.hpp"
#include "StarAssetPath.hpp"
#include "StarAssetSource.hpp"
#include "StarBiMap.hpp"
#include "StarJson.hpp"
#include "StarOrderedMap.hpp"
#include "StarRect.hpp"
#include "StarRefPtr.hpp"
#include "StarThread.hpp"

namespace Star {

STAR_CLASS(Font);
STAR_CLASS(Audio);
STAR_CLASS(Image);
STAR_STRUCT(FramesSpecification);
STAR_CLASS(Assets);
STAR_CLASS(LuaContext);

STAR_EXCEPTION(AssetException, StarException);

// The contents of an assets .frames file, which can be associated with one or
// more images, and specifies named sub-rects of those images.
struct FramesSpecification {
  // Get the target sub-rect of a given frame name (which can be an alias).
  // Returns nothing if the frame name is not found.
  Maybe<RectU> getRect(String const& frame) const;

  // The full path to the .frames file from which this was loaded.
  String framesFile;
  // Named sub-frames
  StringMap<RectU> frames;
  // Aliases for named sub-frames, always points to a valid frame name in the
  // 'frames' map.
  StringMap<String> aliases;
};

// The assets system can load image, font, json, and data assets from a set of
// sources.  Each source is either a directory on the filesystem or a single
// packed asset file.
//
// Assets is thread safe and performs TTL caching.
class Assets {
public:
  struct Settings {
    // TTL for cached assets
    float assetTimeToLive = 30;

    // @LumiKalt: Images that directives refer to (blend and mask images) are slow to decode compared to applying them and are needed again
    // whenever another image that uses them is loaded.
    // Thus, they are kept this many seconds after their last use instead of assetTimeToLive, but only as many of them (most
    // recently used first) as fit in referenceImagePixelBudget pixels together.
    float referenceImageTimeToLive = 300.0f;
    uint64_t referenceImagePixelBudget = 16 * 1024 * 1024;
    // @FezzedOne: Maximum permitted pixel count for some image operations. Prevents certain exploits.
    uint64_t imageOperationPixelLimit = 16 * 1024 * 1024;
    // @FezzedOne: Maximum permitted length for image directive strings. Longer strings will not be parsed in asset paths or by `Image:process`.
    uint64_t directiveStringLengthLimit = 16 * 1024 * 1024;
    // @FezzedOne: Time to live for cached directives. The cache is used to avoid having to parse the same long directives over and over again.
    float directivesCacheTimeToLive = 300.0f;

    // Audio under this length will be automatically decompressed
    float audioDecompressLimit;

    // Number of background worker threads
    unsigned workerPoolSize;

    // If given, if an image is unable to load, will log the error and load
    // this path instead
    Maybe<String> missingImage;

    // Same, but for audio
    Maybe<String> missingAudio;

    // When loading assets from a directory, will automatically ignore any
    // files whose asset paths matching any of the given patterns.
    StringList pathIgnore;

    // Same, but only ignores the file for the purposes of calculating the
    // digest.
    StringList digestIgnore;

    // FezzedOne: The Lua garbage collector pause value.
    float luaGcPause;

    // FezzedOne: The Lua garbage collector step multiplier value.
    float luaGcStepMultiplier;

    // Release .pak and unpacked asset OS file handles between reads so mod files
    // can be deleted or replaced freely while the game is running (enabled by default on Windows).
#ifdef STAR_SYSTEM_WINDOWS
    bool releaseAssetFileHandles = true;
#else
    bool releaseAssetFileHandles = false;
#endif

    bool loadedOnlyBase = false;
  };

  enum class AssetType {
    Json,
    Image,
    Audio,
    Font,
    Bytes
  };

  enum class QueuePriority {
    None,
    Working,
    PostProcess,
    Load,
    LoadAndPersist
  };

  struct AssetId {
    AssetType type;
    AssetPath path;

    bool operator==(AssetId const& assetId) const;
  };

  struct AssetIdHash {
    size_t operator()(AssetId const& id) const;
  };

  struct AssetData {
    virtual ~AssetData() = default;

    // Should return true if this asset is shared and still in use, so freeing
    // it from cache will not really free the resource, so it should persist in
    // the cache.
    virtual bool shouldPersist() const = 0;

    double time = 0.0;
    bool needsPostProcessing = false;
    bool overridePersistence = false;

    // @LumiKalt: Set on images that some directive chain uses as a reference image
    bool isReference = false;
  };

  struct JsonData : AssetData {
    bool shouldPersist() const override;

    Json json;
  };

  // Image data for an image, sub-frame, or post-processed image.
  struct ImageData : AssetData {
    bool shouldPersist() const override;

    ImageConstPtr image;

    // *Optional* sub-frames data for this image, only will exist when the
    // image is a top-level image and has an associated frames file.
    FramesSpecificationConstPtr frames;

    // If this image aliases another asset entry, this will be true and
    // shouldPersist will never be true (to ensure that this alias and its
    // target can be removed from the cache).
    bool alias = false;
  };

  struct AudioData : AssetData {
    bool shouldPersist() const override;

    AudioConstPtr audio;
  };

  struct FontData : AssetData {
    bool shouldPersist() const override;

    FontConstPtr font;
  };

  struct BytesData : AssetData {
    bool shouldPersist() const override;

    ByteArrayConstPtr bytes;
  };

  struct AssetFileDescriptor {
    // The mixed case original source name;
    String sourceName;
    // The source that has the primary asset copy
    AssetSourcePtr source;
    // List of source names and sources for patches to this file.
    List<pair<String, AssetSourcePtr>> patchSources;
  };

  Assets(Settings settings, StringList assetSources);
  ~Assets();

  // Returns a list of all the asset source paths used by Assets in load order.
  StringList assetSources() const;

  // Granularly updates the active asset source list in load order without
  // re-opening untouched sources or evicting unrelated cached assets.
  // When checkFilesystem is true, also validates all open .pak and directory sources
  // against disk for manually deleted, replaced, or modified files/mods.
  AssetDelta applySourceDelta(StringList const& newAssetSources, bool checkFilesystem = false);

  // Convenience helpers for adding, removing, or refreshing a single asset source.
  AssetDelta addAssetSource(String const& sourcePath);
  AssetDelta removeAssetSource(String const& sourcePath);
  AssetDelta reloadAssetSource(String const& sourcePath);

  // True if a read encountered a missing/deleted/modified file on disk before reload.
  bool filesystemDirty() const;
  void clearFilesystemDirty();

  void setLoadedOnlyBase(bool loadedOnlyBase);

  // Returns a list of all the asset patch sources used by an asset.
  StringList assetPatchSources(String const& path) const;

  // Return metadata for the given loaded asset source path
  JsonObject assetSourceMetadata(String const& sourcePath) const;

  // FezzedOne: Return asset paths for the given loaded asset source path.
  StringList assetSourcePaths(String const& sourcePath) const;

  // An imperfect sha256 digest of the contents of all combined asset sources.
  // Useful for detecting if there are mismatched assets between a client and
  // server or if assets sources have changed from a previous load.
  ByteArray digest() const;

  // Is there an asset associated with the given path?  Path must not contain
  // sub-paths or directives.
  bool assetExists(String const& path) const;

  // Returns both the asset's source and its patch sources.
  Maybe<AssetFileDescriptor> assetDescriptor(String const& path) const;

  // The name of the asset source within which the path exists.
  String assetSource(String const& path) const;

  // Returns the asset source path, if any, for a given asset source pointer.
  Maybe<String> assetSourcePath(AssetSourcePtr const& source) const;

  // Scans for all assets with the given suffix in any directory.
  StringList scan(String const& suffix) const;
  // Scans for all assets matching both prefix and suffix (prefix may be, for
  // example, a directory)
  StringList scan(String const& prefix, String const& suffix) const;
  // Scans all assets for files with the given extension, which is specially
  // indexed and much faster than a normal scan.  Extension may contain leading
  // '.' character or it may be omitted.
  CaseInsensitiveStringSet scanExtension(String const& extension) const;

  // Get json asset with an optional sub-path.  The sub-path portion of the
  // path refers to a key in the top-level object, and may use dot notation
  // for deeper field access and [] notation for array access.  Example:
  // "/path/to/json:key1.key2.key3[4]".
  Json json(String const& path, bool forcePersistence = false) const;

  // Either returns the json v, or, if v is a string type, returns the json
  // pointed to by interpreting v as a string path.
  Json fetchJson(Json const& v, String const& dir = "/", bool forcePersistence = false) const;

  // Load all the given jsons using background processing.
  void queueJsons(StringList const& paths, bool forcePersistence = false) const;
  void queueJsons(CaseInsensitiveStringSet const& paths, bool forcePersistence = false) const;

  // Returns *either* an image asset or a sub-frame.  Frame files are JSON
  // descriptor files that reference a particular image and label separate
  // sub-rects of the image.  If the given path has a ':' sub-path, then the
  // assets system will look for an associated .frames named either
  // <full-path-minus-extension>.frames or default.frames, going up to assets
  // root.  May return the same ImageConstPtr for different paths if the paths
  // are equivalent or they are aliases of other image paths.
  ImageConstPtr image(AssetPath const& path, bool forcePersistence = false) const;
  // Load images using background processing
  void queueImages(StringList const& paths, bool forcePersistence = false) const;
  void queueImages(CaseInsensitiveStringSet const& paths, bool forcePersistence = false) const;
  // Return the given image *if* it is already loaded, otherwise queue it for
  // loading.
  ImageConstPtr tryImage(AssetPath const& path, bool forcePersistence = false) const;

  // Returns the best associated FramesSpecification for a given image path, if
  // it exists.  The given path must not contain sub-paths or directives, and
  // this function may return nullptr if no frames file is associated with the
  // given image path.
  FramesSpecificationConstPtr imageFrames(String const& path) const;

  // Returns a pointer to a shared audio asset;
  AudioConstPtr audio(String const& path, bool forcePersistence = false) const;
  // Load audios using background processing
  void queueAudios(StringList const& paths, bool forcePersistence = false) const;
  void queueAudios(CaseInsensitiveStringSet const& paths, bool forcePersistence = false) const;
  // Return the given audio *if* it is already loaded, otherwise queue it for
  // loading.
  AudioConstPtr tryAudio(String const& path, bool forcePersistence = false) const;

  // Returns pointer to shared font asset
  FontConstPtr font(String const& path, bool forcePersistence = false) const;

  // Returns a bytes asset (Reads asset as an opaque binary blob)
  ByteArrayConstPtr bytes(String const& path, bool forcePersistence = false) const;

  // FezzedOne: Allows a given asset to expire.
  void allowExpiry(String const& path);

  // Bypass asset caching and open an asset file directly.
  IODevicePtr openFile(String const& basePath) const;

  // Clear all cached assets that are not queued, persistent, or broken.
  void clearCache();

  // Run a cleanup pass and remove any assets past their time to live.
  void cleanup();

  // From OpenStarbound: Hot-reload assets.
  void hotReload();

  // FezzedOne: Get asset loading settings.
  Settings settings() const;

private: // FezzedOne: These all should be private!
  static FramesSpecification parseFramesSpecification(Json const& frameConfig, String path);

  void queueAssets(List<AssetId> const& assetIds, bool forcePersistence = false) const;
  // From OpenStarbound. Assets mutex must be locked before calling.
  void queueAsset(AssetId const& assetId, bool forcePersistence = false) const;
  shared_ptr<AssetData> tryAsset(AssetId const& id, bool forcePersistence = false) const;
  shared_ptr<AssetData> getAsset(AssetId const& id, bool forcePersistence = false) const;

  void workerMain();

  // All methods below assume that the asset mutex is locked when calling.

  // Do some processing that might take a long time and should not hold the
  // assets mutex during it.  Unlocks the assets mutex while the function is in
  // progress and re-locks it on return or before exception is thrown.
  template <typename Function>
  decltype(auto) unlockDuring(Function f) const;

  // Returns the best frames specification for the given image path, if it exists.
  FramesSpecificationConstPtr bestFramesSpecification(String const& basePath) const;

  IODevicePtr open(String const& basePath) const;
  ByteArray read(String const& basePath) const;
  ImageConstPtr readImage(String const& path) const;

  // WasabiRaptor's recursive patch checking code, «downstreamed» from OpenStarbound.
  Json checkPatchArray(String const& path, AssetSourcePtr const& source, Json const result, JsonArray const patchData) const;

  Json readJson(String const& basePath) const;

  // Load / post process an asset and log any exception.  Returns true if the
  // work was performed (whether successful or not), false if the work is
  // blocking on something.
  bool doLoad(AssetId const& id, bool forcePersistence = false) const;
  bool doPost(AssetId const& id, bool forcePersistence = false) const;

  // Assets can recursively depend on other assets, so the main entry point for
  // loading assets is in this separate method, and is safe for other loading
  // methods to call recursively.  If there is an error loading the asset, this
  // method will throw.  If, and only if, the asset is blocking on another busy
  // asset, this method will return null.
  shared_ptr<AssetData> loadAsset(AssetId const& id, bool forcePersistence = false) const;

  shared_ptr<AssetData> loadJson(AssetPath const& path) const;
  shared_ptr<AssetData> loadImage(AssetPath const& path) const;
  shared_ptr<AssetData> loadAudio(AssetPath const& path) const;
  shared_ptr<AssetData> loadFont(AssetPath const& path) const;
  shared_ptr<AssetData> loadBytes(AssetPath const& path) const;

  shared_ptr<AssetData> postProcessAudio(shared_ptr<AssetData> const& original) const;

  // Updates time on the given asset (with smearing).
  void freshen(shared_ptr<AssetData> const& asset) const;

  struct AssetFileLayer {
    String sourceName;
    AssetSourcePtr source;
  };

  static Maybe<String> patchTargetForFile(String const& filename);
  static bool sourceHasPreprocessorScripts(AssetSourcePtr const& source);
  AssetSourcePtr openSourceUncached(String const& sourcePath) const;
  void indexSourceLayer(String const& sourcePath, AssetSourcePtr const& source, CaseInsensitiveStringSet* affectedPaths = nullptr);
  void unindexSourceLayer(String const& sourcePath, AssetSourcePtr const& source, CaseInsensitiveStringSet& affectedPaths);
  void runSourceLoadScripts(String const& groupName, String const& sourcePath, AssetSourcePtr const& source, List<pair<String, AssetSourcePtr>> const& sources);
  void rebuildIndexFromCachedSources(StringList const& newAssetSources, AssetDelta& delta, MutexLocker& assetsLocker);
  void evictCachesForDelta(AssetDelta& delta, bool sourceAdded, HashSet<AssetSourcePtr> const& removedSources);
  void recomputeDigestLocked();
  void quiesceWorkers(MutexLocker& locker);
  void resumeWorkers();

  Settings m_settings;

  mutable Mutex m_assetsMutex;

  mutable ConditionVariable m_assetsQueued;
  mutable OrderedHashMap<AssetId, QueuePriority, AssetIdHash> m_queue;

  mutable ConditionVariable m_assetsDone;
  mutable HashMap<AssetId, shared_ptr<AssetData>, AssetIdHash> m_assetsCache;

  mutable StringMap<String> m_bestFramesFiles;
  mutable StringMap<FramesSpecificationConstPtr> m_framesSpecifications;

  // From OpenStarbound: Stuff for the Lua engine.
  RefPtr<RefCounter> m_luaEngine; // Kae: dumb but to avoid including Lua.hpp in here...
  mutable StringMap<LuaContextPtr> m_patchContexts;
  mutable RecursiveMutex m_luaMutex;

  // Paths of all used asset sources, in load order.
  StringList m_assetSources;

  // Maps an asset path to the loaded asset source and vice versa
  BiMap<String, AssetSourcePtr> m_assetSourcePaths;

  // Cache of opened disk/packed AssetSources by path so untouched mods are never re-opened on delta updates.
  StringMap<AssetSourcePtr> m_openedSources;

  // Ordered stack of base sources per asset path; back() always matches m_files[path].source.
  CaseInsensitiveStringMap<List<AssetFileLayer>> m_fileLayers;

  // Reverse provenance indexes for O(|mod files|) incremental removal.
  HashMap<AssetSourcePtr, StringList> m_sourceAddedFiles;
  HashMap<AssetSourcePtr, List<pair<String, String>>> m_sourceAddedPatches;

  // Maps the source asset name to the source containing it
  // FezzedOne: Apparently must be case-insensitive because of Windowsisms in the base assets and mods.
  CaseInsensitiveStringMap<AssetFileDescriptor> m_files;
  // Maps an extension to the files with that extension
  CaseInsensitiveStringMap<CaseInsensitiveStringSet> m_filesByExtension;

  ByteArray m_digest;

  List<ThreadFunction<void>> m_workerThreads;
  atomic<bool> m_stopThreads;
  atomic<bool> m_pauseWorkers;
  mutable atomic<bool> m_filesystemDirty{false};
  bool m_hasPreprocessorScripts = false;
};

} // namespace Star

#endif
