#ifndef STAR_DESKTOP_SERVICE_SDL_HPP
#define STAR_DESKTOP_SERVICE_SDL_HPP

#include "StarDesktopService.hpp"

namespace Star {

class SdlDesktopService : public DesktopService {
public:
  void openUrl(String const& url) override;
};

}

#endif
