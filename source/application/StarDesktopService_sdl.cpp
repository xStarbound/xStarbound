#include "StarDesktopService_sdl.hpp"
#include "StarLogging.hpp"

#include "SDL.h"

namespace Star {

void SdlDesktopService::openUrl(String const& url) {
  String targetUrl = url;
  // Translate steam:// SteamWorkshopPage URIs to HTTPS web URLs when opening outside Steam overlay.
  static String const SteamWorkshopPrefix = "steam://url/SteamWorkshopPage/";
  if (targetUrl.beginsWith(SteamWorkshopPrefix))
    targetUrl = strf("https://steamcommunity.com/app/{}/workshop/", targetUrl.substr(SteamWorkshopPrefix.size()));

#if SDL_VERSION_ATLEAST(2, 0, 14)
  if (SDL_OpenURL(targetUrl.utf8Ptr()) != 0)
    Logger::warn("SdlDesktopService: failed to open URL '{}': {}", targetUrl, SDL_GetError());
#else
  Logger::warn("SdlDesktopService: SDL_OpenURL unavailable in this SDL2 version; cannot open '{}'", targetUrl);
#endif
}

}
