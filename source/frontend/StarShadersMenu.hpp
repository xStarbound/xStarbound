#ifndef STAR_SHADERS_MENU_HPP
#define STAR_SHADERS_MENU_HPP

#include "StarBaseScriptPane.hpp"

namespace Star {

STAR_CLASS(ShadersMenu);

class ShadersMenu : public BaseScriptPane {
public:
  ShadersMenu(Json const& config);

  virtual void show() override;
  void displayed() override;
  void dismissed() override;
};

} // namespace Star

#endif
