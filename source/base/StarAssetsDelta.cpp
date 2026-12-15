#include "StarAssetPath.hpp"
#include "StarAssets.hpp"
#include "StarDataStreamDevices.hpp"
#include "StarDirectoryAssetSource.hpp"
#include "StarFile.hpp"
#include "StarImageProcessing.hpp"
#include "StarLogging.hpp"
#include "StarMemoryAssetSource.hpp"
#include "StarPackedAssetSource.hpp"
#include "StarSha256.hpp"
#include "StarTime.hpp"

#include <cstring>

namespace Star {

namespace {

  constexpr char const* AssetsPatchSuffix = ".patch";
  constexpr char const* AssetsLuaPatchSuffix = ".patch.lua";
  constexpr char const* AssetsPlutoPatchSuffix = ".patch.pluto";

  bool pathIsInOrUnderDir(String const& assetPath, CaseInsensitiveStringSet const& dirs) {
    if (dirs.empty())
      return false;
    String dir = AssetPath::directory(assetPath);
    while (true) {
      if (dirs.contains(dir))
        return true;
      if (dir == "/" || dir.empty())
        break;
      // Strip trailing slash then step up one directory level.
      String trimmed = dir;
      while (trimmed.size() > 1 && trimmed.endsWith("/"))
        trimmed = trimmed.substr(0, trimmed.size() - 1);
      auto lastSlash = trimmed.findLast('/');
      if (lastSlash == NPos || lastSlash == 0)
        dir = "/";
      else
        dir = trimmed.substr(0, lastSlash + 1);
    }
    return false;
  }

} // namespace

Maybe<String> Assets::patchTargetForFile(String const& filename) {
  if (!filename.contains(AssetsPatchSuffix, String::CaseInsensitive))
    return {};

  if (filename.endsWith(AssetsPatchSuffix, String::CaseInsensitive))
    return filename.substr(0, filename.size() - strlen(AssetsPatchSuffix));
  if (filename.endsWith(AssetsLuaPatchSuffix, String::CaseInsensitive))
    return filename.substr(0, filename.size() - strlen(AssetsLuaPatchSuffix));
  if (filename.endsWith(AssetsPlutoPatchSuffix, String::CaseInsensitive))
    return filename.substr(0, filename.size() - strlen(AssetsPlutoPatchSuffix));

  for (int i = 0; i < 10; ++i) {
    if (filename.endsWith(String(AssetsPatchSuffix) + toString(i), String::CaseInsensitive))
      return filename.substr(0, filename.size() - (strlen(AssetsPatchSuffix) + 1));
  }
  return {};
}

bool Assets::sourceHasPreprocessorScripts(AssetSourcePtr const& source) {
  auto metadata = source->metadata();
  auto scripts = metadata.ptr("scripts");
  if (!scripts || !scripts->isType(Json::Type::Object))
    return false;
  for (char const* group : {"onLoad", "postLoad"}) {
    // FezzedOne: Just to keep existing xStarbound behaviour. The actual warning is handled in
    // `Assets::runSourceLoadScripts`, but this does mean that loading an asset source with
    // a wrongly typed non-null `"onLoad"` or `"postLoad"` value gets the slower loading/reloading path.
    auto val = scripts->opt(group).value(Json());
    if (val.isNull()) continue;
    if (!val.isType(Json::Type::Array))
      return true;
    auto arr = val.toArray();
    if (!arr.empty())
      return true;
  }
  return false;
}

AssetSourcePtr Assets::openSourceUncached(String const& sourcePath) const {
  if (File::isDirectory(sourcePath))
    return std::make_shared<DirectoryAssetSource>(sourcePath, m_settings.pathIgnore, m_settings.releaseAssetFileHandles);
  return std::make_shared<PackedAssetSource>(sourcePath, m_settings.releaseAssetFileHandles);
}

bool Assets::filesystemDirty() const {
  return m_filesystemDirty.load();
}

void Assets::clearFilesystemDirty() {
  m_filesystemDirty = false;
}

void Assets::indexSourceLayer(String const& sourcePath, AssetSourcePtr const& source, CaseInsensitiveStringSet* affectedPaths) {
  m_assetSourcePaths.add(sourcePath, source);

  auto& addedFiles = m_sourceAddedFiles[source];
  auto& addedPatches = m_sourceAddedPatches[source];

  for (auto const& filename : source->assetPaths()) {
    if (auto targetPatchFile = patchTargetForFile(filename)) {
      if (auto p = m_files.ptr(*targetPatchFile)) {
        p->patchSources.append({filename, source});
        addedPatches.append({*targetPatchFile, filename});
        if (affectedPaths)
          affectedPaths->insert(*targetPatchFile);
      }
    }

    auto& descriptor = m_files[filename];
    descriptor.sourceName = filename;
    descriptor.source = source;
    m_fileLayers[filename].append({filename, source});
    addedFiles.append(filename);
    m_filesByExtension[AssetPath::extension(filename).toLower()].insert(filename);

    if (affectedPaths)
      affectedPaths->insert(filename);
  }
}

void Assets::unindexSourceLayer(String const& sourcePath, AssetSourcePtr const& source, CaseInsensitiveStringSet& affectedPaths) {
  // Remove patches contributed by this source from their target descriptors.
  if (auto patched = m_sourceAddedPatches.ptr(source)) {
    for (auto const& entry : *patched) {
      if (auto desc = m_files.ptr(entry.first)) {
        desc->patchSources.filter([&](pair<String, AssetSourcePtr> const& p) {
          return p.second != source;
        });
        affectedPaths.insert(entry.first);
      }
    }
    m_sourceAddedPatches.remove(source);
  }

  // Remove primary files contributed by this source, restoring any shadowed lower-priority layer.
  if (auto files = m_sourceAddedFiles.ptr(source)) {
    for (auto const& filename : *files) {
      affectedPaths.insert(filename);
      auto layersIt = m_fileLayers.find(filename);
      if (layersIt != m_fileLayers.end()) {
        layersIt->second.filter([&](AssetFileLayer const& layer) {
          return layer.source != source;
        });

        if (layersIt->second.empty()) {
          m_fileLayers.erase(layersIt);
          m_files.erase(filename);
          String ext = AssetPath::extension(filename).toLower();
          if (auto extSet = m_filesByExtension.ptr(ext))
            extSet->erase(filename);
        } else {
          auto& desc = m_files[filename];
          desc.sourceName = layersIt->second.back().sourceName;
          desc.source = layersIt->second.back().source;
        }
      }
    }
    m_sourceAddedFiles.remove(source);
  }

  m_assetSourcePaths.removeLeft(sourcePath);
}

void Assets::recomputeDigestLocked() {
  Sha256Hasher digest;
  for (auto const& assetPath : m_files.keys().sorted()) {
    bool digestFile = true;
    for (auto const& pattern : m_settings.digestIgnore) {
      if (assetPath.regexMatch(pattern, false, false)) {
        digestFile = false;
        break;
      }
    }

    if (digestFile) {
      auto const& descriptor = m_files.get(assetPath);
      digest.push(assetPath);
      try {
        digest.push(DataStreamBuffer::serialize(descriptor.source->open(descriptor.sourceName)->size()));
      } catch (IOException const&) {
        m_filesystemDirty = true;
      }
      for (auto const& pair : descriptor.patchSources) {
        try {
          digest.push(DataStreamBuffer::serialize(pair.second->open(pair.first)->size()));
        } catch (IOException const&) {
          m_filesystemDirty = true;
        }
      }
    }
  }
  m_digest = digest.compute();
}

void Assets::quiesceWorkers(MutexLocker& locker) {
  m_pauseWorkers = true;
  m_assetsQueued.broadcast();

  while (true) {
    bool anyWorking = false;
    for (auto const& entry : m_queue) {
      if (entry.second == QueuePriority::Working) {
        anyWorking = true;
        break;
      }
    }
    if (!anyWorking)
      break;
    m_assetsDone.wait(m_assetsMutex);
  }
}

void Assets::resumeWorkers() {
  m_pauseWorkers = false;
  m_assetsQueued.broadcast();
  m_assetsDone.broadcast();
}

void Assets::evictCachesForDelta(AssetDelta& delta, bool sourceAdded, HashSet<AssetSourcePtr> const& removedSources) {
  // Classify affected extensions and changed .frames directories.
  for (auto const& path : delta.affectedPaths) {
    String ext = AssetPath::extension(path).toLower();
    if (!ext.empty())
      delta.affectedExtensions.insert(ext);
    if (ext == "frames")
      delta.affectedFramesDirs.insert(AssetPath::directory(path));
  }

  // Evict only impacted entries from m_assetsCache; keep untouched assets warm.
  size_t evicted = 0;
  size_t preserved = 0;
  for (auto it = m_assetsCache.begin(); it != m_assetsCache.end();) {
    bool shouldEvict = false;
    if (delta.affectedPaths.contains(it->first.path.basePath)) {
      shouldEvict = true;
    } else if (sourceAdded && !it->second) {
      // Negative/broken cache entry may now resolve after adding a source.
      shouldEvict = true;
    } else if (it->first.type == AssetType::Image && pathIsInOrUnderDir(it->first.path.basePath, delta.affectedFramesDirs)) {
      shouldEvict = true;
    } else if (it->first.type == AssetType::Image && !it->first.path.directives.empty() && (delta.affectedExtensions.contains("png") || !delta.affectedFramesDirs.empty())) {
      StringList refPaths;
      it->first.path.directives.forEach([&](auto const& entry, Directives const&) {
        addImageOperationReferences(entry.operation, refPaths);
      });
      for (auto const& ref : refPaths) {
        auto refComponents = AssetPath::split(ref);
        if (delta.affectedPaths.contains(refComponents.basePath) || pathIsInOrUnderDir(refComponents.basePath, delta.affectedFramesDirs)) {
          shouldEvict = true;
          break;
        }
      }
    }

    if (shouldEvict) {
      it = m_assetsCache.erase(it);
      ++evicted;
    } else {
      ++it;
      ++preserved;
    }
  }
  delta.evictedCacheEntries = evicted;
  delta.preservedCacheEntries = preserved;

  // Drop pending queue items referencing evicted/affected paths (or PostProcess items whose cache entry was evicted).
  for (auto it = m_queue.begin(); it != m_queue.end();) {
    if (delta.affectedPaths.contains(it->first.path.basePath) || (it->first.type == AssetType::Image && pathIsInOrUnderDir(it->first.path.basePath, delta.affectedFramesDirs)) || (it->second == QueuePriority::PostProcess && !m_assetsCache.contains(it->first)))
      it = m_queue.erase(it);
    else
      ++it;
  }

  // Evict affected frames specifications and directory frames lookups.
  if (!delta.affectedFramesDirs.empty() || !delta.affectedPaths.empty()) {
    for (auto it = m_framesSpecifications.begin(); it != m_framesSpecifications.end();) {
      if (delta.affectedPaths.contains(it->first) || pathIsInOrUnderDir(it->first, delta.affectedFramesDirs))
        it = m_framesSpecifications.erase(it);
      else
        ++it;
    }
    for (auto it = m_bestFramesFiles.begin(); it != m_bestFramesFiles.end();) {
      if (delta.affectedPaths.contains(it->first) || delta.affectedPaths.contains(it->second) || pathIsInOrUnderDir(it->first, delta.affectedFramesDirs))
        it = m_bestFramesFiles.erase(it);
      else
        ++it;
    }
  }

  // Evict Lua patch script contexts belonging to removed sources or changed patch scripts.
  {
    RecursiveMutexLocker luaLocker(m_luaMutex);
    StringList removedPrefixes;
    for (auto const& removed : removedSources) {
      auto ptrVal = (size_t)removed.get();
      char bytes[sizeof(size_t) + 1] = {};
      std::memcpy(bytes, &ptrVal, sizeof(ptrVal));
      removedPrefixes.append(String(bytes));
    }

    for (auto it = m_patchContexts.begin(); it != m_patchContexts.end();) {
      bool evictCtx = false;
      for (auto const& prefix : removedPrefixes) {
        if (!prefix.empty() && it->first.beginsWith(prefix)) {
          evictCtx = true;
          break;
        }
      }
      if (!evictCtx) {
        for (auto const& path : delta.affectedPaths) {
          if ((path.endsWith(".lua", String::CaseInsensitive) || path.endsWith(".pluto", String::CaseInsensitive)) && it->first.endsWith(path, String::CaseInsensitive)) {
            evictCtx = true;
            break;
          }
        }
      }

      if (evictCtx)
        it = m_patchContexts.erase(it);
      else
        ++it;
    }
  }
}

void Assets::rebuildIndexFromCachedSources(StringList const& newAssetSources, AssetDelta& delta, MutexLocker& assetsLocker) {
  delta.rebuiltFileIndex = true;

  // Snapshot previous effective descriptor state so we still compute an exact file-level diff.
  struct FileSignature {
    AssetSourcePtr source;
    List<pair<String, AssetSourcePtr>> patches;
  };
  CaseInsensitiveStringMap<FileSignature> oldSnapshot;
  oldSnapshot.reserve(m_files.size());
  for (auto const& entry : m_files)
    oldSnapshot[entry.first] = FileSignature{entry.second.source, entry.second.patchSources};

  // Clear only in-memory file indexes; m_openedSources stays warm for untouched mods.
  m_assetSourcePaths.clear();
  m_fileLayers.clear();
  m_sourceAddedFiles.clear();
  m_sourceAddedPatches.clear();
  m_files.clear();
  m_filesByExtension.clear();
  m_assetSources.clear();
  m_hasPreprocessorScripts = false;

  List<pair<String, AssetSourcePtr>> sources;
  sources.reserve(newAssetSources.size());
  for (auto const& sourcePath : newAssetSources) {
    AssetSourcePtr source;
    if (auto cached = m_openedSources.ptr(sourcePath)) {
      source = *cached;
    } else {
      Logger::info("Loading new asset source dynamically: '{}'", sourcePath);
      try {
        source = openSourceUncached(sourcePath);
      } catch (StarException const& e) {
        Logger::warn("Assets: Skipping unreadable or deleted asset source '{}': {}", sourcePath, e.what());
        m_filesystemDirty = true;
        continue;
      }
      m_openedSources[sourcePath] = source;
    }

    m_assetSources.append(sourcePath);
    if (sourceHasPreprocessorScripts(source))
      m_hasPreprocessorScripts = true;

    indexSourceLayer(sourcePath, source);
    sources.append(make_pair(sourcePath, source));

    if (sourceHasPreprocessorScripts(source)) {
      assetsLocker.unlock();
      runSourceLoadScripts("onLoad", sourcePath, source, sources);
      assetsLocker.lock();
    }
  }

  if (m_hasPreprocessorScripts) {
    for (auto const& pair : sources) {
      if (sourceHasPreprocessorScripts(pair.second)) {
        assetsLocker.unlock();
        runSourceLoadScripts("postLoad", pair.first, pair.second, sources);
        assetsLocker.lock();
      }
    }
  }

  // Diff old vs new descriptors to populate exact affectedPaths.
  // Preprocessor scripts (onLoad/postLoad) allocate fresh MemoryAssetSource instances on each run,
  // so compare their actual bytes rather than raw pointer identity to avoid false-positive invalidations.
  auto sourcesEqualForPath = [](String const& path, AssetSourcePtr const& a, AssetSourcePtr const& b) -> bool {
    if (a == b)
      return true;
    auto* memA = dynamic_cast<MemoryAssetSource*>(a.get());
    auto* memB = dynamic_cast<MemoryAssetSource*>(b.get());
    if (memA && memB) {
      try {
        return memA->read(path) == memB->read(path);
      } catch (...) {
        return false;
      }
    }
    return false;
  };
  auto patchListsEqual = [&](List<pair<String, AssetSourcePtr>> const& a, List<pair<String, AssetSourcePtr>> const& b) -> bool {
    if (a.size() != b.size())
      return false;
    for (size_t i = 0; i < a.size(); ++i) {
      if (a[i].first != b[i].first)
        return false;
      if (!sourcesEqualForPath(a[i].first, a[i].second, b[i].second))
        return false;
    }
    return true;
  };

  for (auto const& entry : m_files) {
    auto oldIt = oldSnapshot.find(entry.first);
    if (oldIt == oldSnapshot.end() || !sourcesEqualForPath(entry.first, oldIt->second.source, entry.second.source) || !patchListsEqual(oldIt->second.patches, entry.second.patchSources)) {
      delta.affectedPaths.insert(entry.first);
    }
  }
  for (auto const& entry : oldSnapshot) {
    if (!m_files.contains(entry.first))
      delta.affectedPaths.insert(entry.first);
  }
}

AssetDelta Assets::applySourceDelta(StringList const& newAssetSources, bool checkFilesystem) {
  auto startSeconds = Time::monotonicTime();
  AssetDelta delta;

  MutexLocker assetsLocker(m_assetsMutex);
  if (!checkFilesystem && newAssetSources == m_assetSources)
    return delta;

  quiesceWorkers(assetsLocker);

  try {
    HashSet<AssetSourcePtr> removedSourcePtrs;
    StringSet staleSourcePaths;
    bool anyDirectoryChanged = false;

    if (checkFilesystem) {
      // Validate every cached source on disk: release stale/deleted/replaced .pak handles
      // immediately (critical on Windows so delete-pending files finalize) and refresh
      // unpacked DirectoryAssetSources to pick up deleted/added/edited asset files.
      for (auto const& entry : m_openedSources) {
        if (auto* pak = dynamic_cast<PackedAssetSource*>(entry.second.get())) {
          if (pak->isStale()) {
            Logger::info("Assets: Packed asset source '{}' changed or was deleted on disk; releasing handle", entry.first);
            pak->releaseHandle();
            staleSourcePaths.add(entry.first);
            removedSourcePtrs.add(entry.second);
          }
        } else if (auto* dir = dynamic_cast<DirectoryAssetSource*>(entry.second.get())) {
          auto changes = dir->refresh();
          if (changes.rootMissing) {
            Logger::info("Assets: Directory asset source '{}' was removed from disk", entry.first);
            staleSourcePaths.add(entry.first);
            removedSourcePtrs.add(entry.second);
            for (auto const& p : changes.removedPaths) {
              delta.affectedPaths.insert(p);
              if (auto target = patchTargetForFile(p))
                delta.affectedPaths.insert(*target);
            }
          } else if (!changes.empty()) {
            anyDirectoryChanged = true;
            auto markAffected = [&](String const& p) {
              delta.affectedPaths.insert(p);
              if (auto target = patchTargetForFile(p))
                delta.affectedPaths.insert(*target);
            };
            for (auto const& p : changes.addedPaths)
              markAffected(p);
            for (auto const& p : changes.removedPaths)
              markAffected(p);
            for (auto const& p : changes.modifiedPaths)
              markAffected(p);
            if (changes.metadataChanged) {
              for (auto const& p : dir->assetPaths())
                markAffected(p);
            }
          }
        }
      }

      for (auto const& stalePath : staleSourcePaths)
        m_openedSources.remove(stalePath);
    }

    // Filter out any requested sources that no longer exist on disk when checking filesystem.
    StringList effectiveNewSources;
    effectiveNewSources.reserve(newAssetSources.size());
    for (auto const& path : newAssetSources) {
      if (checkFilesystem) {
        FileIdentity id = File::fileIdentity(path);
        if (!id.exists || id.deletePending) {
          Logger::warn("Assets: Skipping missing or delete-pending asset source '{}'", path);
          continue;
        }
      }
      effectiveNewSources.append(path);
    }

    if (effectiveNewSources == m_assetSources && staleSourcePaths.empty() && !anyDirectoryChanged) {
      m_filesystemDirty = false;
      resumeWorkers();
      return delta;
    }

    StringSet oldSet = StringSet::from(m_assetSources);
    StringSet newSet = StringSet::from(effectiveNewSources);

    for (auto const& path : m_assetSources) {
      if (!newSet.contains(path))
        delta.removedSources.append(path);
    }
    for (auto const& path : effectiveNewSources) {
      if (!oldSet.contains(path))
        delta.addedSources.append(path);
    }

    // Track removed AssetSource pointers for Lua patch context cleanup & release handles immediately.
    for (auto const& removedPath : delta.removedSources) {
      if (auto src = m_openedSources.ptr(removedPath)) {
        if (auto* pak = dynamic_cast<PackedAssetSource*>(src->get()))
          pak->releaseHandle();
        removedSourcePtrs.add(*src);
        m_openedSources.remove(removedPath);
      }
    }

    // Determine whether remaining sources kept identical relative order AND any additions
    // are strictly appended at the end (no mid-stack insertion, no preprocessor scripts,
    // and no in-place filesystem mutations).
    StringList oldRemaining;
    for (auto const& path : m_assetSources) {
      if (newSet.contains(path))
        oldRemaining.append(path);
    }
    StringList newRemaining;
    bool allAdditionsAtEnd = true;
    bool seenAdded = false;
    for (auto const& path : effectiveNewSources) {
      if (oldSet.contains(path)) {
        newRemaining.append(path);
        if (seenAdded)
          allAdditionsAtEnd = false;
      } else {
        seenAdded = true;
      }
    }

    // Open newly added sources up front so we know if any use preprocessor scripts.
    List<pair<String, AssetSourcePtr>> openedAdditions;
    bool additionsHaveScripts = false;
    bool anyOpenFailed = false;
    StringList actuallyValidNewSources;
    actuallyValidNewSources.reserve(effectiveNewSources.size());
    StringSet failedAdditions;
    for (auto const& addedPath : delta.addedSources) {
      Logger::info("Loading new asset source dynamically: '{}'", addedPath);
      try {
        auto source = openSourceUncached(addedPath);
        m_openedSources[addedPath] = source;
        if (sourceHasPreprocessorScripts(source))
          additionsHaveScripts = true;
        openedAdditions.append(make_pair(addedPath, source));
      } catch (StarException const& e) {
        Logger::warn("Assets: Failed to open asset source '{}': {}", addedPath, e.what());
        failedAdditions.add(addedPath);
        anyOpenFailed = true;
      }
    }
    if (anyOpenFailed) {
      for (auto const& path : effectiveNewSources) {
        if (!failedAdditions.contains(path))
          actuallyValidNewSources.append(path);
      }
      delta.addedSources.filter([&](String const& p) { return !failedAdditions.contains(p); });
    } else {
      actuallyValidNewSources = std::move(effectiveNewSources);
    }

    bool canUseInPlaceFastPath = (oldRemaining == newRemaining) && allAdditionsAtEnd && !m_hasPreprocessorScripts && !additionsHaveScripts && staleSourcePaths.empty() && !anyDirectoryChanged;

    if (canUseInPlaceFastPath) {
      // Pure O(|changed mod files|) removal + append without touching any unchanged source!
      for (auto const& removedPath : delta.removedSources) {
        if (auto src = m_assetSourcePaths.maybeRight(removedPath))
          unindexSourceLayer(removedPath, *src, delta.affectedPaths);
      }
      for (auto const& added : openedAdditions)
        indexSourceLayer(added.first, added.second, &delta.affectedPaths);
      m_assetSources = actuallyValidNewSources;
    } else {
      rebuildIndexFromCachedSources(actuallyValidNewSources, delta, assetsLocker);
    }

    evictCachesForDelta(delta, !delta.addedSources.empty() || !staleSourcePaths.empty() || anyDirectoryChanged, removedSourcePtrs);
    recomputeDigestLocked();
    if (!anyOpenFailed)
      m_filesystemDirty = false;
  } catch (...) {
    resumeWorkers();
    throw;
  }

  resumeWorkers();
  delta.elapsedMs = (Time::monotonicTime() - startSeconds) * 1000.0;

  Logger::info("Assets: Granular delta applied in {:.2f} ms (+{} / -{} sources, {} affected files, {} evicted / {} cached kept{})",
      delta.elapsedMs,
      delta.addedSources.size(),
      delta.removedSources.size(),
      delta.affectedPaths.size(),
      delta.evictedCacheEntries,
      delta.preservedCacheEntries,
      delta.rebuiltFileIndex ? ", index rebuilt from cached sources" : ", fast in-place");

  return delta;
}

AssetDelta Assets::addAssetSource(String const& sourcePath) {
  StringList nextSources = assetSources();
  if (nextSources.contains(sourcePath))
    return {};
  nextSources.append(sourcePath);
  return applySourceDelta(nextSources);
}

AssetDelta Assets::removeAssetSource(String const& sourcePath) {
  StringList nextSources = assetSources();
  if (!nextSources.contains(sourcePath))
    return {};
  nextSources.remove(sourcePath);
  return applySourceDelta(nextSources);
}

AssetDelta Assets::reloadAssetSource(String const& sourcePath) {
  StringList currentSources = assetSources();
  if (!currentSources.contains(sourcePath))
    return addAssetSource(sourcePath);

  // Drop the single source from the open-source cache and rebuild its contribution cleanly.
  StringList withoutSource = currentSources;
  withoutSource.remove(sourcePath);
  AssetDelta removeDelta = applySourceDelta(withoutSource);
  AssetDelta addDelta = applySourceDelta(currentSources);

  addDelta.removedSources = removeDelta.removedSources;
  for (auto const& p : removeDelta.affectedPaths)
    addDelta.affectedPaths.insert(p);
  for (auto const& ext : removeDelta.affectedExtensions)
    addDelta.affectedExtensions.insert(ext);
  for (auto const& dir : removeDelta.affectedFramesDirs)
    addDelta.affectedFramesDirs.insert(dir);
  addDelta.evictedCacheEntries += removeDelta.evictedCacheEntries;
  addDelta.elapsedMs += removeDelta.elapsedMs;
  return addDelta;
}

} // namespace Star
