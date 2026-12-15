#include "StarDesktopService_pc_steam.hpp"
#include "StarDesktopService_sdl.hpp"
#include "StarLogging.hpp"

#include "SDL.h"
#include "steam_api.h"

namespace Star {

SteamDesktopService::SteamDesktopService(PcPlatformServicesStatePtr) {}

void SteamDesktopService::openUrl(String const& url) {
  String targetUrl = url;
  // ActivateGameOverlayToWebPage requires a full http(s):// URL (isteamfriends.h).
  static String const SteamWorkshopPrefix = "steam://url/SteamWorkshopPage/";
  if (targetUrl.beginsWith(SteamWorkshopPrefix))
    targetUrl = strf("https://steamcommunity.com/app/{}/workshop/", targetUrl.substr(SteamWorkshopPrefix.size()));

  if (SteamFriends() && SteamUtils() && SteamUtils()->IsOverlayEnabled()) {
    Logger::info("SteamDesktopService: Opening '{}' in Steam Overlay", targetUrl);
    SteamFriends()->ActivateGameOverlayToWebPage(targetUrl.utf8Ptr(), k_EActivateGameOverlayToWebPageMode_Default);
    return;
  }

  // If the in-game Steam Overlay renderer is not attached (e.g. launched without gameoverlayrenderer
  // or overlay disabled in Steam settings), prefer opening Steam Community/Workshop URLs in the
  // Steam client rather than a standalone web browser.
#if SDL_VERSION_ATLEAST(2, 0, 14)
  if (SteamFriends()) {
    String steamUri;
    if (url.beginsWith("steam://")) {
      steamUri = url;
    } else if (targetUrl.beginsWith("https://steamcommunity.com/") || targetUrl.beginsWith("http://steamcommunity.com/")) {
      steamUri = strf("steam://openurl/{}", targetUrl);
    }
    if (!steamUri.empty()) {
      Logger::info("SteamDesktopService: Steam Overlay unavailable; opening '{}' in Steam client", steamUri);
      if (SDL_OpenURL(steamUri.utf8Ptr()) == 0)
        return;
      Logger::warn("SteamDesktopService: SDL_OpenURL('{}') failed: {}", steamUri, SDL_GetError());
    }
  }
#endif

  Logger::info("SteamDesktopService: Steam Overlay unavailable; falling back to system browser for '{}'", targetUrl);
  SdlDesktopService().openUrl(targetUrl);
}

}
