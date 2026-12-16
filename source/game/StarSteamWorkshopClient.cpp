#include "StarSteamWorkshopClient.hpp"
#include "StarFile.hpp"
#include "StarLexicalCast.hpp"
#include "StarLogging.hpp"

#include "HttpRequest.hpp"

#include <cctype>

namespace Star {

namespace {

  bool isAllDigits(std::string const& s) {
    if (s.empty())
      return false;
    for (unsigned char c : s) {
      if (!std::isdigit(c))
        return false;
    }
    return true;
  }

  bool isPlausibleWorkshopId(std::string const& s) {
    // Steam PublishedFileIds for Starbound are numeric, typically 8-12 digits (>= 6 digits).
    return s.size() >= 6 && s.size() <= 16 && isAllDigits(s);
  }

  Either<String, Json> postSteamWebApiForm(String const& apiPath, std::string const& formBody) {
    try {
      soup::HttpRequest req("POST", "api.steampowered.com", apiPath.utf8());
      req.setHeader("Content-Type", "application/x-www-form-urlencoded");
      req.setHeader("Accept", "application/json");
      req.setPayload(formBody);

      auto resp = req.execute();
      if (!resp)
        return makeLeft(String("Failed to connect to api.steampowered.com"));
      if (resp->status_code < 200 || resp->status_code >= 300)
        return makeLeft(String(strf("Steam Web API returned HTTP {} ({})", resp->status_code, resp->status_text)));

      return makeRight(Json::parseJson(String(resp->body)));
    } catch (std::exception const& e) {
      return makeLeft(String(strf("Steam Web API request failed: {}", e.what())));
    }
  }

} // namespace

String SteamWorkshopClient::workshopHomeUrl() {
  return strf("https://steamcommunity.com/app/{}/workshop/", StarboundAppId);
}

String SteamWorkshopClient::workshopItemUrl(String const& workshopId) {
  return strf("https://steamcommunity.com/sharedfiles/filedetails/?id={}", workshopId);
}

String SteamWorkshopClient::workshopCollectionUrl(String const& collectionId) {
  return workshopItemUrl(collectionId);
}

Maybe<String> SteamWorkshopClient::parseWorkshopId(String const& idOrUrl) {
  String trimmed = idOrUrl.trim();
  if (trimmed.empty())
    return {};

  std::string raw = trimmed.utf8();
  if (isPlausibleWorkshopId(raw))
    return trimmed;

  // Look for query parameter "id=<digits>" in Steam URLs.
  for (char const* markerCStr : {"?id=", "&id=", "filedetails/"}) {
    std::string marker(markerCStr);
    auto pos = raw.find(marker);
    if (pos != std::string::npos) {
      size_t start = pos + marker.size();
      size_t end = start;
      while (end < raw.size() && std::isdigit(static_cast<unsigned char>(raw[end])))
        ++end;
      std::string candidate = raw.substr(start, end - start);
      if (isPlausibleWorkshopId(candidate))
        return String(candidate);
    }
  }

  return {};
}

Maybe<String> SteamWorkshopClient::extractWorkshopIdFromPath(String const& sourcePath) {
  String normalized = sourcePath.replace("\\", "/");
  StringList parts = normalized.split('/');

  // Walk segments from leaf towards root so the closest workshop folder wins.
  for (size_t i = parts.size(); i > 0; --i) {
    std::string segment = parts[i - 1].utf8();
    if (segment.empty() || segment == "contents.pak")
      continue;

    // Pattern 1: ".../211820/<workshopId>" or pure numeric directory segment.
    if (isPlausibleWorkshopId(segment) && segment != "211820")
      return String(segment);

    // Pattern 2: "<index>_<workshopId>" (e.g. "000_1543219534" in local workshop_mods mirrors).
    auto underscore = segment.rfind('_');
    if (underscore != std::string::npos && underscore + 1 < segment.size()) {
      std::string tail = segment.substr(underscore + 1);
      // Strip optional .pak extension if named "<prefix>_<id>.pak".
      if (tail.size() > 4 && tail.substr(tail.size() - 4) == ".pak")
        tail = tail.substr(0, tail.size() - 4);
      if (isPlausibleWorkshopId(tail))
        return String(tail);
    }
  }
  return {};
}

Maybe<String> SteamWorkshopClient::detectWorkshopId(String const& sourcePath, JsonObject const& metadata) {
  if (auto contentId = metadata.ptr("steamContentId")) {
    String idStr = contentId->isType(Json::Type::String) ? contentId->toString() : contentId->repr();
    if (auto parsed = parseWorkshopId(idStr))
      return parsed;
  }
  if (auto link = metadata.ptr("link")) {
    if (link->isType(Json::Type::String) && link->toString().contains("steamcommunity.com")) {
      if (auto parsed = parseWorkshopId(link->toString()))
        return parsed;
    }
  }
  return extractWorkshopIdFromPath(sourcePath);
}

Either<String, StringList> SteamWorkshopClient::parseCollectionDetailsJson(Json const& responseJson) {
  auto response = responseJson.opt("response");
  if (!response || !response->isType(Json::Type::Object))
    return makeLeft(String("Invalid Steam collection response: missing 'response' object"));

  auto detailsArr = response->optArray("collectiondetails");
  if (!detailsArr || detailsArr->empty())
    return makeLeft(String("Steam collection not found or empty"));

  Json const& entry = detailsArr->first();
  if (entry.getInt("result", 0) != 1)
    return makeLeft(String(strf("Steam collection lookup returned error code {}", entry.getInt("result", 0))));

  StringList childIds;
  if (auto children = entry.optArray("children")) {
    for (auto const& child : *children) {
      String id = child.getString("publishedfileid", "");
      if (auto parsed = parseWorkshopId(id)) {
        if (!childIds.contains(*parsed))
          childIds.append(*parsed);
      }
    }
  }
  return makeRight(std::move(childIds));
}

StringMap<WorkshopItemInfo> SteamWorkshopClient::parsePublishedFileDetailsJson(Json const& responseJson) {
  StringMap<WorkshopItemInfo> items;
  auto response = responseJson.opt("response");
  if (!response || !response->isType(Json::Type::Object))
    return items;

  auto detailsArr = response->optArray("publishedfiledetails");
  if (!detailsArr)
    return items;

  for (auto const& entry : *detailsArr) {
    if (entry.getInt("result", 0) != 1)
      continue;
    String id = entry.getString("publishedfileid", "");
    if (id.empty())
      continue;

    WorkshopItemInfo info;
    info.workshopId = id;
    info.title = entry.getString("title", strf("Workshop Mod {}", id));
    info.description = entry.getString("description", "");
    if (auto sz = entry.opt("file_size")) {
      if (sz->isType(Json::Type::Int))
        info.fileSizeBytes = static_cast<uint64_t>(std::max<int64_t>(0, sz->toInt()));
      else if (sz->isType(Json::Type::String))
        info.fileSizeBytes = maybeLexicalCast<uint64_t>(sz->toString()).value(0);
    }
    items[id] = std::move(info);
  }
  return items;
}

Either<String, StringList> SteamWorkshopClient::fetchCollectionItems(String const& collectionIdOrUrl) {
  auto parsedId = parseWorkshopId(collectionIdOrUrl);
  if (!parsedId)
    return makeLeft(String(strf("Invalid Steam Workshop Collection ID or URL: '{}'", collectionIdOrUrl)));

  std::string body = "collectioncount=1&publishedfileids[0]=" + parsedId->utf8();
  auto resp = postSteamWebApiForm("/ISteamRemoteStorage/GetCollectionDetails/v1/", body);
  if (resp.isLeft())
    return makeLeft(resp.left());

  return parseCollectionDetailsJson(resp.right());
}

Either<String, StringMap<WorkshopItemInfo>> SteamWorkshopClient::fetchItemDetails(StringList const& workshopIds) {
  StringList validIds;
  for (auto const& raw : workshopIds) {
    if (auto parsed = parseWorkshopId(raw)) {
      if (!validIds.contains(*parsed))
        validIds.append(*parsed);
    }
  }
  if (validIds.empty())
    return makeRight(StringMap<WorkshopItemInfo>{});

  std::string body = "itemcount=" + std::to_string(validIds.size());
  for (size_t i = 0; i < validIds.size(); ++i)
    body += "&publishedfileids[" + std::to_string(i) + "]=" + validIds[i].utf8();

  auto resp = postSteamWebApiForm("/ISteamRemoteStorage/GetPublishedFileDetails/v1/", body);
  if (resp.isLeft())
    return makeLeft(resp.left());

  return makeRight(parsePublishedFileDetailsJson(resp.right()));
}

Maybe<String> SteamWorkshopClient::findLocalWorkshopDirectory(
    String const& workshopId,
    StringList const& searchRoots,
    std::function<Maybe<String>(String const&)> const& ugcResolver) {
  auto parsed = parseWorkshopId(workshopId);
  if (!parsed)
    return {};

  if (ugcResolver) {
    if (auto dir = ugcResolver(*parsed)) {
      if (File::isDirectory(*dir))
        return dir;
    }
  }

  for (auto const& root : searchRoots) {
    if (root.empty() || !File::isDirectory(root))
      continue;

    // Direct match: <root>/<workshopId>
    String direct = File::relativeTo(root, *parsed);
    if (File::isDirectory(direct))
      return direct;

    // Check if root itself is the workshop mod folder (e.g. from xsbinit assetDirectories).
    if (extractWorkshopIdFromPath(root) == *parsed)
      return root;

    // Scan child directories for "<prefix>_<workshopId>" (e.g. workshop_mods/000_1543219534).
    try {
      for (auto const& entry : File::dirList(root, true)) {
        if (!entry.second)
          continue;
        String candidate = File::relativeTo(root, entry.first);
        if (extractWorkshopIdFromPath(candidate) == *parsed)
          return candidate;
      }
    } catch (StarException const& e) {
      Logger::warn("[xSB] SteamWorkshopClient: Filesystem error occurred while searching Workshop mod directory at '{}', skipping directory: {}", root, e.what());
    }
  }

  return {};
}

} // namespace Star
