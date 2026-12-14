#ifndef STAR_STEAM_WORKSHOP_CLIENT_HPP
#define STAR_STEAM_WORKSHOP_CLIENT_HPP

#include "StarEither.hpp"
#include "StarJson.hpp"
#include "StarMaybe.hpp"
#include "StarString.hpp"

#include <cstdint>
#include <functional>

namespace Star {

struct WorkshopItemInfo {
  String workshopId;
  String title;
  String description;
  uint64_t fileSizeBytes = 0;
  StringList childIds;
  bool isCollection = false;
};

// Lightweight Steam Workshop helper supporting:
//  - Parsing Workshop item / collection IDs and URLs
//  - Detecting Workshop IDs from local directory/pak paths and _metadata
//  - Querying Steam Workshop collections & published file metadata over HTTPS
//    via bundled soup::HttpRequest (no extra dependencies, works with or without Steam running)
//  - Resolving locally installed Workshop directories
class SteamWorkshopClient {
public:
  static constexpr uint32_t StarboundAppId = 211820;

  static String workshopHomeUrl();
  static String workshopItemUrl(String const& workshopId);
  static String workshopCollectionUrl(String const& collectionId);

  // Extracts a numeric Steam PublishedFileId from either raw digits ("1543219534")
  // or a Steam Workshop URL ("https://steamcommunity.com/sharedfiles/filedetails/?id=1543219534").
  static Maybe<String> parseWorkshopId(String const& idOrUrl);

  // Detects a Steam Workshop ID from mod metadata ("steamContentId") or path conventions
  // (e.g. ".../workshop/content/211820/1543219534/contents.pak" or ".../workshop_mods/000_1543219534/contents.pak").
  static Maybe<String> detectWorkshopId(String const& sourcePath, JsonObject const& metadata);
  static Maybe<String> extractWorkshopIdFromPath(String const& sourcePath);

  // Pure JSON parsers for Steam Web API responses (also directly unit-testable offline).
  static Either<String, StringList> parseCollectionDetailsJson(Json const& responseJson);
  static StringMap<WorkshopItemInfo> parsePublishedFileDetailsJson(Json const& responseJson);

  // Queries Steam Web API ISteamRemoteStorage/GetCollectionDetails/v1/ over HTTPS.
  // Returns ordered child Workshop item IDs or an error string.
  static Either<String, StringList> fetchCollectionItems(String const& collectionIdOrUrl);

  // Queries Steam Web API ISteamRemoteStorage/GetPublishedFileDetails/v1/ over HTTPS.
  static Either<String, StringMap<WorkshopItemInfo>> fetchItemDetails(StringList const& workshopIds);

  // Searches an optional platform UGC callback and local search directories to find
  // an already-downloaded directory containing the given Workshop ID.
  static Maybe<String> findLocalWorkshopDirectory(
      String const& workshopId,
      StringList const& searchRoots,
      std::function<Maybe<String>(String const&)> const& ugcResolver = {});
};

} // namespace Star

#endif
