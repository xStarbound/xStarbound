#ifndef STAR_USER_GENERATED_CONTENT_SERVICE_HPP
#define STAR_USER_GENERATED_CONTENT_SERVICE_HPP

#include "StarMaybe.hpp"
#include "StarString.hpp"

#include <cstdint>
#include <utility>

namespace Star {

STAR_CLASS(UserGeneratedContentService);

class UserGeneratedContentService {
public:
  virtual ~UserGeneratedContentService() = default;

  // Returns a list of the content the user is currently subscribed to.
  virtual StringList subscribedContentIds() const = 0;

  // If the content has been downloaded successfully, returns the path to the
  // downloaded content directory on the filesystem, otherwise nothing.
  virtual Maybe<String> contentDownloadDirectory(String const& contentId) const = 0;

  // Start downloading subscribed content in the background, returns true when
  // all content is synchronized.
  virtual bool triggerContentDownload() = 0;

  // Subscribes to a Workshop item by content ID (optional platform capability).
  virtual bool subscribeContent(String const& contentId) {
    (void)contentId;
    return false;
  }

  // Requests an explicit download of a specific Workshop item (optional platform capability).
  virtual bool requestContentDownload(String const& contentId, bool highPriority = true) {
    (void)contentId;
    (void)highPriority;
    return false;
  }

  // Returns true if the given Workshop item is installed and ready on disk.
  virtual bool isContentInstalled(String const& contentId) const {
    return contentDownloadDirectory(contentId).isValid();
  }

  // Returns (bytesDownloaded, bytesTotal) if a download is currently active for contentId.
  virtual Maybe<std::pair<uint64_t, uint64_t>> contentDownloadProgress(String const& contentId) const {
    (void)contentId;
    return {};
  }
};

}

#endif
