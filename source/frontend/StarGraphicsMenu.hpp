#ifndef STAR_GRAPHICS_MENU_HPP
#define STAR_GRAPHICS_MENU_HPP

#include "StarPane.hpp"
#include "StarPaneManager.hpp"

namespace Star {

STAR_CLASS(ShadersMenu);
STAR_CLASS(GraphicsMenu);

class GraphicsMenu : public Pane {
public:
  GraphicsMenu(PaneManager* manager = nullptr);

  void show() override;
  void dismissed() override;

  void toggleFullscreen();

private:
  static StringList const ConfigKeys;

  void initConfig();
  void syncGui();

  void apply();
  void applyWindowSettings();
  void displayShaders();

  List<Vec2U> m_resList;
  List<float> m_zoomList;
  List<float> m_interfaceScaleList;

  JsonObject m_localChanges;
  ShadersMenuPtr m_shadersMenu;
  PaneManager* m_paneManager;
};

}

#endif
