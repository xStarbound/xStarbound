#ifndef STAR_DIRECTORY_ASSET_SOURCE_HPP
#define STAR_DIRECTORY_ASSET_SOURCE_HPP

#include "StarAssetSource.hpp"
#include "StarFile.hpp"
#include "StarString.hpp"

namespace Star {

STAR_CLASS(DirectoryAssetSource);

class DirectoryAssetSource : public AssetSource {
public:
  struct DirectoryChanges {
    bool rootMissing = false;
    bool metadataChanged = false;
    StringList addedPaths;
    StringList removedPaths;
    StringList modifiedPaths;

    bool empty() const {
      return !rootMissing && !metadataChanged && addedPaths.empty() && removedPaths.empty() && modifiedPaths.empty();
    }
  };

  // Any file that forms an asset path that matches any of the patterns in
  // 'ignorePatterns' is ignored.
  DirectoryAssetSource(String const& baseDirectory, StringList const& ignorePatterns = {}, bool releaseFileHandles = false);

  JsonObject metadata() const override;
  StringList assetPaths() const override;

  IODevicePtr open(String const& path) override;
  ByteArray read(String const& path) override;

  // Converts an asset path to the path on the filesystem
  String toFilesystem(String const& path) const;

  // Update metadata file or add a new one.
  void setMetadata(JsonObject metadata);

  // Re-scans the directory on disk to detect deleted, added, or modified files/metadata.
  DirectoryChanges refresh();

  bool releasesFileHandles() const;

private:
  void scanAll(String const& assetDirectory, StringList& output, StringMap<FileIdentity>* identities = nullptr) const;
  bool readMetadataFromDisk(Maybe<String>& outMetadataFile, JsonObject& outMetadata, FileIdentity& outIdentity) const;

  String m_baseDirectory;
  List<String> m_ignorePatterns;
  bool m_releaseFileHandles = false;
  Maybe<String> m_metadataFile;
  FileIdentity m_metadataIdentity;
  JsonObject m_metadata;
  StringList m_assetPaths;
  StringMap<FileIdentity> m_fileIdentities;
};

}

#endif
