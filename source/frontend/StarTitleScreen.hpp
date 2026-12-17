#ifndef STAR_TITLE_HPP
#define STAR_TITLE_HPP

#include "StarSky.hpp"
#include "StarAmbient.hpp"
#include "StarListener.hpp"
#include "StarModDirectoryWatcher.hpp"
#include "StarModProfileManager.hpp"
#include "StarRegisteredPaneManager.hpp"
#include "StarInterfaceCursor.hpp"
#include "StarListWidget.hpp"

#include <functional>

namespace Star {

STAR_CLASS(Player);
STAR_CLASS(PlayerStorage);
STAR_CLASS(CharCreationPane);
STAR_CLASS(CharSelectionPane);
STAR_CLASS(OptionsMenu);
STAR_CLASS(ModsMenu);
STAR_CLASS(ModProfilesMenu);
STAR_CLASS(ConfirmationDialog);
STAR_CLASS(GuiContext);
STAR_CLASS(Pane);
STAR_CLASS(PaneManager);
STAR_CLASS(Mixer);
STAR_CLASS(EnvironmentPainter);
STAR_CLASS(CelestialMasterDatabase);
STAR_CLASS(ButtonWidget);

STAR_CLASS(TitleScreen);

enum class TitleState {
  Main,
  Options,
  Mods,
  Saves,
  SinglePlayerSelectCharacter,
  SinglePlayerCreateCharacter,
  MultiPlayerConnect,
  MultiPlayerPrepare,
  MultiPlayerSelectCharacter,
  MultiPlayerCreateCharacter,
  StartSinglePlayer,
  StartMultiPlayer,
  Quit
};

class TitleScreen {
public:
  using SaveSwapCallback = std::function<void(SaveDirectories const&)>;

  TitleScreen(PlayerStoragePtr playerStorage, MixerPtr mixer,
      ModProfileManagerPtr modProfileManager = {}, SaveSwapCallback onSaveSwap = {});

  void renderInit(RendererPtr renderer);

  void render();

  bool handleInputEvent(InputEvent const& event);
  void update(float dt);

  bool textInputActive() const;

  TitleState currentState() const;
  // TitleState is StartSinglePlayer, StartMultiPlayer, or Quit
  bool finishedState() const;
  void resetState();
  // Switches to multi player select character screen immediately, skipping the
  // connection screen if 'skipConnection' is true.  If the player backs out of
  // the multiplayer menu, the skip connection is forgotten.
  void goToMultiPlayerSelectCharacter(bool skipConnection);
  void goToMultiPlayerConnect();
  void goToMultiPlayerPrepare(bool skipConnection);
  // While a status is set, the connection menu's "connect" button shows it in place of its
  // caption and is disabled, so a join that is busy syncing mods says so and can't be re-clicked.
  void setMultiPlayerPrepareStatus(Maybe<String> const& status);

  // Refreshes character selection plates after swapping PlayerStorage directories.
  void refreshCharacterSelection();

  // Displays a modal security confirmation dialog before downloading/syncing mods from an unknown server.
  void displayServerModWarning(String const& message, std::function<void()> onAccept, std::function<void()> onCancel);

  void stopMusic();

  PlayerPtr currentlySelectedPlayer() const;

  String multiPlayerAddress() const;
  void setMultiPlayerAddress(String address);

  String multiPlayerPort() const;
  void setMultiPlayerPort(String port);

  String multiPlayerAccount() const;
  void setMultiPlayerAccount(String account);

  String multiPlayerPassword() const;
  void setMultiPlayerPassword(String password);

private:
  void initMainMenu();
  void initCharSelectionMenu();
  void initCharCreationMenu();
  void initMultiPlayerMenu();
  void initOptionsMenu();
  void initModsMenu();
  void initModProfilesMenu();
  void initBackdropAndMusic();
  void reloadFromAssets();
  void openWorkshop();
  void resetModWatcher();
  void reloadModsFromDisk();
  RectF modChangedBannerRect() const;
  void renderModChangedBanner();

  void renderCursor();

  void switchState(TitleState titleState);
  void back();
  void populateServerList(ListWidgetPtr list);

  float interfaceScale() const;
  unsigned windowHeight() const;
  unsigned windowWidth() const;

  GuiContext* m_guiContext;

  RendererPtr m_renderer;
  EnvironmentPainterPtr m_environmentPainter;
  PanePtr m_multiPlayerMenu;
  // Degranon's server list pane.
  PanePtr m_serverSelectPane;
  Json m_serverList;

  RegisteredPaneManager<String> m_paneManager;

  Vec2I m_cursorScreenPos;
  InterfaceCursor m_cursor;
  TitleState m_titleState;

  PanePtr m_mainMenu;
  List<pair<ButtonWidgetPtr, Vec2I>> m_rightAnchoredButtons;
  List<pair<ButtonWidgetPtr, Vec2I>> m_centerAnchoredButtons;

  PlayerPtr m_mainAppPlayer;
  PlayerStoragePtr m_playerStorage;
  ModProfileManagerPtr m_modProfileManager;
  SaveSwapCallback m_onSaveSwap;
  ConfirmationDialogPtr m_serverModWarningDialog;
  Maybe<String> m_multiPlayerPrepareStatus;
  String m_connectButtonCaption;

  bool m_skipMultiPlayerConnection;
  String m_connectionAddress;
  String m_connectionPort;
  String m_account;
  String m_password;

  CelestialMasterDatabasePtr m_celestialDatabase;

  MixerPtr m_mixer;

  SkyPtr m_skyBackdrop;

  AmbientNoisesDescriptionPtr m_musicTrack;
  AudioInstancePtr m_currentMusicTrack;
  AmbientManager m_musicTrackManager;

  ListenerPtr m_reloadListener;
  bool m_needsAssetsReload = false;
  ModDirectoryWatcher m_modWatcher;
  float m_modWatchPollAccum = 0.0f;
  bool m_modsChangedOnDisk = false;
  bool m_modChangedBannerHovered = false;
  String m_modChangedBannerText;
};

}

#endif
