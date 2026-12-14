#ifndef STAR_MOD_DIRECTORY_WATCHER_HPP
#define STAR_MOD_DIRECTORY_WATCHER_HPP

#include "StarFile.hpp"
#include "StarList.hpp"
#include "StarMap.hpp"
#include "StarSet.hpp"
#include "StarString.hpp"

namespace Star {

// Lightweight, non-blocking, zero-thread filesystem change detector for mod roots
// and loaded asset sources across Windows, Linux, macOS, and FreeBSD.
//
// Uses native OS notifications (FindFirstChangeNotificationW on Windows, inotify on Linux,
// kqueue EVFILT_VNODE on macOS/FreeBSD) combined with lightweight FileIdentity checks
// so symlinked .pak targets and cross-filesystem moves are also caught cleanly.
class ModDirectoryWatcher {
public:
  ModDirectoryWatcher();
  ~ModDirectoryWatcher();

  ModDirectoryWatcher(ModDirectoryWatcher const&) = delete;
  ModDirectoryWatcher& operator=(ModDirectoryWatcher const&) = delete;

  // Resets watches to the given mod root directories and loaded asset source paths.
  void reset(StringList const& rootDirectories, StringList const& activeAssetSources = {});

  // Releases all native OS watch handles/descriptors.
  void clear();

  // Performs a non-blocking poll for filesystem changes since the last reset().
  // Returns true once any change is detected (remains true until reset() or clearDirty()).
  bool poll();

  bool dirty() const;
  void clearDirty();

private:
  void pollNativeWatches();
  bool pollSourceSnapshots();

  bool m_dirty = false;
  double m_lastSnapshotPollTime = 0.0;

  StringList m_rootDirectories;
  StringMap<FileIdentity> m_sourceSnapshots;
  StringMap<StringSet> m_rootListingSnapshots;
  StringMap<StringMap<FileIdentity>> m_unpackedSourceTrees;

#ifdef STAR_SYSTEM_WINDOWS
  List<void*> m_winHandles;
#elif defined(STAR_SYSTEM_LINUX)
  int m_inotifyFd = -1;
  List<int> m_watchDescriptors;
#elif defined(STAR_SYSTEM_MACOS) || defined(STAR_SYSTEM_MACOSX) || defined(__APPLE__) || defined(STAR_SYSTEM_FREEBSD) || defined(__FreeBSD__)
  int m_kqueueFd = -1;
  List<int> m_watchedDirFds;
#endif
};

} // namespace Star

#endif
