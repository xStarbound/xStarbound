#include "StarShadersMenu.hpp"
#include "StarInterfaceLuaBindings.hpp"

namespace Star {

ShadersMenu::ShadersMenu(Json const& config) : BaseScriptPane(config) {
  m_script.setLuaRoot(make_shared<LuaRoot>());
}

void ShadersMenu::show() {
  BaseScriptPane::show();
}

void ShadersMenu::displayed() {
  BaseScriptPane::displayed();
}

void ShadersMenu::dismissed() {
  BaseScriptPane::dismissed();
}

}
