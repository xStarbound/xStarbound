#ifndef STAR_ASSET_DELTA_HPP
#define STAR_ASSET_DELTA_HPP

#include "StarSet.hpp"
#include "StarString.hpp"

namespace Star {

// Describes the exact set of changes produced by an incremental Assets update.
struct AssetDelta {
  // Asset source paths added or removed during this update.
  StringList addedSources;
  StringList removedSources;

  // Case-insensitive set of every asset path whose effective contents, existence,
  // winning primary source, or applied patches changed.
  CaseInsensitiveStringSet affectedPaths;

  // Lowercase file extensions (without leading dot) touched by affectedPaths.
  CaseInsensitiveStringSet affectedExtensions;

  // Parent directories whose .frames metadata changed (requiring sibling image eviction).
  CaseInsensitiveStringSet affectedFramesDirs;

  // Number of cached asset entries evicted vs preserved in Assets::m_assetsCache.
  size_t evictedCacheEntries = 0;
  size_t preservedCacheEntries = 0;

  // True if source reordering or preprocessor scripts required rebuilding m_files
  // from the cached open AssetSource instances instead of mutating in place.
  bool rebuiltFileIndex = false;

  // Elapsed wall-clock time for the Assets delta step in milliseconds.
  double elapsedMs = 0.0;

  bool empty() const {
    return addedSources.empty() && removedSources.empty() && affectedPaths.empty();
  }
};

} // namespace Star

#endif
