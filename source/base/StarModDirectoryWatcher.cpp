#include "StarModDirectoryWatcher.hpp"
#include "StarLogging.hpp"
#include "StarTime.hpp"

#ifdef STAR_SYSTEM_WINDOWS
#include "StarString_windows.hpp"
#include <windows.h>
#elif defined(STAR_SYSTEM_LINUX)
#include <errno.h>
#include <sys/inotify.h>
#include <unistd.h>
#elif defined(STAR_SYSTEM_MACOS) || defined(STAR_SYSTEM_MACOSX) || defined(__APPLE__) || defined(STAR_SYSTEM_FREEBSD) || defined(__FreeBSD__)
#include <errno.h>
#include <fcntl.h>
#include <sys/event.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace Star {

namespace {

constexpr double SnapshotPollIntervalSeconds = 2.0;
constexpr size_t MaxSubdirWatches = 128;

StringSet listModRootEntries(String const& dir) {
  StringSet entries;
  if (!File::isDirectory(dir))
    return entries;
  try {
    for (auto const& e : File::dirList(dir, true)) {
      if (e.first.beginsWith(".") || e.first.beginsWith("_"))
        continue;
      if (e.second || e.first.endsWith(".pak"))
        entries.add(e.first);
    }
  } catch (IOException const&) {
  }
  return entries;
}

} // namespace

ModDirectoryWatcher::ModDirectoryWatcher() = default;

ModDirectoryWatcher::~ModDirectoryWatcher() {
  clear();
}

void ModDirectoryWatcher::clear() {
#ifdef STAR_SYSTEM_WINDOWS
  for (void* h : m_winHandles) {
    if (h && h != INVALID_HANDLE_VALUE)
      FindCloseChangeNotification((HANDLE)h);
  }
  m_winHandles.clear();
#elif defined(STAR_SYSTEM_LINUX)
  if (m_inotifyFd >= 0) {
    for (int wd : m_watchDescriptors)
      ::inotify_rm_watch(m_inotifyFd, wd);
    ::close(m_inotifyFd);
    m_inotifyFd = -1;
  }
  m_watchDescriptors.clear();
#elif defined(STAR_SYSTEM_MACOS) || defined(STAR_SYSTEM_MACOSX) || defined(__APPLE__) || defined(STAR_SYSTEM_FREEBSD) || defined(__FreeBSD__)
  for (int fd : m_watchedDirFds) {
    if (fd >= 0)
      ::close(fd);
  }
  m_watchedDirFds.clear();
  if (m_kqueueFd >= 0) {
    ::close(m_kqueueFd);
    m_kqueueFd = -1;
  }
#endif

  m_rootDirectories.clear();
  m_sourceSnapshots.clear();
  m_rootListingSnapshots.clear();
  m_dirty = false;
  m_lastSnapshotPollTime = 0.0;
}

void ModDirectoryWatcher::reset(StringList const& rootDirectories, StringList const& activeAssetSources) {
  clear();

  StringSet seenRoots;
  for (auto const& dir : rootDirectories) {
    if (dir.empty() || seenRoots.contains(dir))
      continue;
    seenRoots.add(dir);
    if (!File::isDirectory(dir))
      continue;
    m_rootDirectories.append(dir);
    m_rootListingSnapshots[dir] = listModRootEntries(dir);
  }

  for (auto const& src : activeAssetSources) {
    if (src.empty() || m_sourceSnapshots.contains(src))
      continue;
    FileIdentity id = File::fileIdentity(src);
    if (id.exists)
      m_sourceSnapshots[src] = id;
  }

#ifdef STAR_SYSTEM_WINDOWS
  DWORD constexpr NotifyFilter =
      FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE;
  for (auto const& dir : m_rootDirectories) {
    HANDLE h = FindFirstChangeNotificationW(stringToUtf16(dir).get(), TRUE, NotifyFilter);
    if (h != INVALID_HANDLE_VALUE && h != NULL)
      m_winHandles.append((void*)h);
  }
#elif defined(STAR_SYSTEM_LINUX)
  m_inotifyFd = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
  if (m_inotifyFd >= 0) {
    uint32_t constexpr Mask =
        IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_CLOSE_WRITE | IN_MODIFY | IN_DELETE_SELF | IN_MOVE_SELF;
    size_t watchedSubdirs = 0;
    for (auto const& dir : m_rootDirectories) {
      int wd = ::inotify_add_watch(m_inotifyFd, dir.utf8Ptr(), Mask);
      if (wd >= 0)
        m_watchDescriptors.append(wd);

      // Also watch immediate unpacked mod directories (capped to stay well under inotify limits).
      if (watchedSubdirs < MaxSubdirWatches) {
        try {
          for (auto const& entry : File::dirList(dir, true)) {
            if (!entry.second || entry.first.beginsWith(".") || entry.first.beginsWith("_"))
              continue;
            if (watchedSubdirs >= MaxSubdirWatches)
              break;
            String subDir = File::relativeTo(dir, entry.first);
            int subWd = ::inotify_add_watch(m_inotifyFd, subDir.utf8Ptr(), Mask);
            if (subWd >= 0) {
              m_watchDescriptors.append(subWd);
              ++watchedSubdirs;
            }
          }
        } catch (IOException const&) {
        }
      }
    }
  }
#elif defined(STAR_SYSTEM_MACOS) || defined(STAR_SYSTEM_MACOSX) || defined(__APPLE__) || defined(STAR_SYSTEM_FREEBSD) || defined(__FreeBSD__)
  m_kqueueFd = ::kqueue();
  if (m_kqueueFd >= 0) {
    int openFlags = O_RDONLY | O_CLOEXEC;
#ifdef O_EVTONLY
    openFlags = O_EVTONLY | O_CLOEXEC;
#endif
    unsigned int constexpr Fflags =
        NOTE_DELETE | NOTE_WRITE | NOTE_EXTEND | NOTE_ATTRIB | NOTE_LINK | NOTE_RENAME | NOTE_REVOKE;
    for (auto const& dir : m_rootDirectories) {
      int fd = ::open(dir.utf8Ptr(), openFlags);
      if (fd < 0)
        continue;
      struct kevent ev;
      EV_SET(&ev, fd, EVFILT_VNODE, EV_ADD | EV_CLEAR, Fflags, 0, nullptr);
      if (::kevent(m_kqueueFd, &ev, 1, nullptr, 0, nullptr) == 0) {
        m_watchedDirFds.append(fd);
      } else {
        ::close(fd);
      }
    }
  }
#endif

  m_lastSnapshotPollTime = Time::monotonicTime();
  m_dirty = false;
}

void ModDirectoryWatcher::pollNativeWatches() {
#ifdef STAR_SYSTEM_WINDOWS
  for (void* h : m_winHandles) {
    if (!h || h == INVALID_HANDLE_VALUE)
      continue;
    while (WaitForSingleObject((HANDLE)h, 0) == WAIT_OBJECT_0) {
      m_dirty = true;
      if (!FindNextChangeNotification((HANDLE)h))
        break;
    }
  }
#elif defined(STAR_SYSTEM_LINUX)
  if (m_inotifyFd < 0)
    return;
  alignas(struct inotify_event) char buf[4096];
  while (true) {
    ssize_t n = ::read(m_inotifyFd, buf, sizeof(buf));
    if (n > 0) {
      m_dirty = true;
    } else {
      break;
    }
  }
#elif defined(STAR_SYSTEM_MACOS) || defined(STAR_SYSTEM_MACOSX) || defined(__APPLE__) || defined(STAR_SYSTEM_FREEBSD) || defined(__FreeBSD__)
  if (m_kqueueFd < 0)
    return;
  struct kevent events[16];
  struct timespec zeroTimeout = {0, 0};
  int n = ::kevent(m_kqueueFd, nullptr, 0, events, 16, &zeroTimeout);
  if (n > 0)
    m_dirty = true;
#endif
}

bool ModDirectoryWatcher::pollSourceSnapshots() {
  double now = Time::monotonicTime();
  if (now - m_lastSnapshotPollTime < SnapshotPollIntervalSeconds)
    return false;
  m_lastSnapshotPollTime = now;

  // Check active .pak / source paths (catches deleted/replaced symlinked .pak targets too).
  for (auto const& pair : m_sourceSnapshots) {
    FileIdentity cur = File::fileIdentity(pair.first);
    if (!cur.exists || cur.deletePending || cur != pair.second)
      return true;
  }

  // Check top-level mod root directory listings for added/removed mods.
  for (auto const& pair : m_rootListingSnapshots) {
    if (!File::isDirectory(pair.first))
      return true;
    if (listModRootEntries(pair.first) != pair.second)
      return true;
  }

  return false;
}

bool ModDirectoryWatcher::poll() {
  if (m_dirty)
    return true;
  pollNativeWatches();
  if (!m_dirty && pollSourceSnapshots())
    m_dirty = true;
  return m_dirty;
}

bool ModDirectoryWatcher::dirty() const {
  return m_dirty;
}

void ModDirectoryWatcher::clearDirty() {
  m_dirty = false;
}

} // namespace Star
