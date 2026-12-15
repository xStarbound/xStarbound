#include "StarUserGeneratedContentService_pc_steam.hpp"
#include "StarLexicalCast.hpp"
#include "StarLogging.hpp"

namespace Star {

SteamUserGeneratedContentService::SteamUserGeneratedContentService(PcPlatformServicesStatePtr)
    : m_callbackDownloadResult(this, &SteamUserGeneratedContentService::onDownloadResult) {};

StringList SteamUserGeneratedContentService::subscribedContentIds() const {
  List<PublishedFileId_t> contentIds(SteamUGC()->GetNumSubscribedItems(), {});
  SteamUGC()->GetSubscribedItems(contentIds.ptr(), contentIds.size());
  return contentIds.transformed([](PublishedFileId_t id) {
    return String(toString(id));
  });
}

Maybe<String> SteamUserGeneratedContentService::contentDownloadDirectory(String const& contentId) const {
  PublishedFileId_t id = lexicalCast<PublishedFileId_t>(contentId);
  uint32 itemState = SteamUGC()->GetItemState(id);
  if (itemState & k_EItemStateInstalled) {
    char path[4096];
    if (SteamUGC()->GetItemInstallInfo(id, nullptr, path, sizeof(path), nullptr))
      return String(path);
  }
  return {};
}

bool SteamUserGeneratedContentService::triggerContentDownload() {
  List<PublishedFileId_t> contentIds(SteamUGC()->GetNumSubscribedItems(), {});
  SteamUGC()->GetSubscribedItems(contentIds.ptr(), contentIds.size());

  for (uint64 contentId : contentIds) {
    if (!m_currentDownloadState.contains(contentId)) {
      uint32 itemState = SteamUGC()->GetItemState(contentId);
      if (!(itemState & k_EItemStateInstalled) || itemState & k_EItemStateNeedsUpdate) {
        SteamUGC()->DownloadItem(contentId, true);
        itemState = SteamUGC()->GetItemState(contentId);
        m_currentDownloadState[contentId] = !(itemState & k_EItemStateDownloading);
      } else {
        m_currentDownloadState[contentId] = true;
      }
    }
  }

  bool allDownloaded = true;
  for (auto const& p : m_currentDownloadState) {
    if (!p.second)
      allDownloaded = false;
  }

  return allDownloaded;
}

bool SteamUserGeneratedContentService::subscribeContent(String const& contentId) {
  auto maybeId = maybeLexicalCast<PublishedFileId_t>(contentId);
  if (!maybeId || *maybeId == 0)
    return false;
  SteamUGC()->SubscribeItem(*maybeId);
  return true;
}

bool SteamUserGeneratedContentService::requestContentDownload(String const& contentId, bool highPriority) {
  auto maybeId = maybeLexicalCast<PublishedFileId_t>(contentId);
  if (!maybeId || *maybeId == 0)
    return false;
  uint32 itemState = SteamUGC()->GetItemState(*maybeId);
  if ((itemState & k_EItemStateInstalled) && !(itemState & k_EItemStateNeedsUpdate)) {
    m_currentDownloadState[*maybeId] = true;
    return true;
  }
  bool started = SteamUGC()->DownloadItem(*maybeId, highPriority);
  if (started)
    m_currentDownloadState[*maybeId] = false;
  return started;
}

bool SteamUserGeneratedContentService::isContentInstalled(String const& contentId) const {
  auto maybeId = maybeLexicalCast<PublishedFileId_t>(contentId);
  if (!maybeId || *maybeId == 0)
    return false;
  uint32 itemState = SteamUGC()->GetItemState(*maybeId);
  return (itemState & k_EItemStateInstalled) != 0 && (itemState & k_EItemStateDownloading) == 0;
}

Maybe<std::pair<uint64_t, uint64_t>> SteamUserGeneratedContentService::contentDownloadProgress(String const& contentId) const {
  auto maybeId = maybeLexicalCast<PublishedFileId_t>(contentId);
  if (!maybeId || *maybeId == 0)
    return {};
  uint64 downloaded = 0;
  uint64 total = 0;
  if (SteamUGC()->GetItemDownloadInfo(*maybeId, &downloaded, &total))
    // FezzedOne: Apparently, MSVC needs explicit casts from `uint64` to `uint64_t` here.
    return std::make_pair<uint64_t, uint64_t>((uint64_t)downloaded, (uint64_t)total);
  return {};
}

void SteamUserGeneratedContentService::onDownloadResult(DownloadItemResult_t* result) {
  m_currentDownloadState[result->m_nPublishedFileId] = true;
}


} // namespace Star
