#ifndef STAR_USER_GENERATED_CONTENT_SERVICE_PC_STEAM_HPP
#define STAR_USER_GENERATED_CONTENT_SERVICE_PC_STEAM_HPP

#include "StarConfig.hpp"
#include "StarString.hpp"
#include "StarUserGeneratedContentService.hpp"
#include "StarPlatformServices_pc.hpp"

#include "steam_api.h"

namespace Star {

STAR_CLASS(SteamUserGeneratedContentService);

class SteamUserGeneratedContentService : public UserGeneratedContentService {
public:
  SteamUserGeneratedContentService(PcPlatformServicesStatePtr state);

  StringList subscribedContentIds() const override;
  Maybe<String> contentDownloadDirectory(String const& contentId) const override;
  bool triggerContentDownload() override;
  bool subscribeContent(String const& contentId) override;
  bool requestContentDownload(String const& contentId, bool highPriority = true) override;
  bool isContentInstalled(String const& contentId) const override;
  Maybe<std::pair<uint64_t, uint64_t>> contentDownloadProgress(String const& contentId) const override;

private:
  STEAM_CALLBACK(SteamUserGeneratedContentService, onDownloadResult, DownloadItemResult_t, m_callbackDownloadResult);

  HashMap<PublishedFileId_t, bool> m_currentDownloadState;
};

}

#endif
