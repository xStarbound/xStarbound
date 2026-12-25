#include "StarTitleScreen.hpp"
#include "StarAssets.hpp"
#include "StarButtonWidget.hpp"
#include "StarCelestialDatabase.hpp"
#include "StarCharCreation.hpp"
#include "StarCharSelection.hpp"
#include "StarConfirmationDialog.hpp"
#include "StarEncode.hpp"
#include "StarEnvironmentPainter.hpp"
#include "StarGuiContext.hpp"
#include "StarGuiReader.hpp"
#include "StarJsonExtra.hpp"
#include "StarLabelWidget.hpp"
#include "StarListWidget.hpp"
#include "StarLocalization.hpp"
#include "StarModProfilesMenu.hpp"
#include "StarModsMenu.hpp"
#include "StarOptionsMenu.hpp"
#include "StarPaneManager.hpp"
#include "StarPlayer.hpp"
#include "StarRoot.hpp"
#include "StarSteamWorkshopClient.hpp"
#include "StarTextBoxWidget.hpp"
#include "StarTime.hpp"

namespace Star {

TitleScreen::TitleScreen(PlayerStoragePtr playerStorage, MixerPtr mixer,
    ModProfileManagerPtr modProfileManager, SaveSwapCallback onSaveSwap)
    : m_playerStorage(playerStorage),
      m_modProfileManager(std::move(modProfileManager)),
      m_onSaveSwap(std::move(onSaveSwap)),
      m_skipMultiPlayerConnection(false),
      m_mixer(mixer) {
  m_titleState = TitleState::Quit;

  auto assets = Root::singleton().assets();

  m_guiContext = GuiContext::singletonPtr();

  try {
    initBackdropAndMusic();

    initMainMenu();
    initCharSelectionMenu();
    initCharCreationMenu();
    initMultiPlayerMenu();
    initOptionsMenu();
    initModsMenu();
    initModProfilesMenu();
  } catch (std::exception const& e) {
    Logger::error("[xSB] TitleScreen: Exception caught initialising title screen, reloading without mods (only 'base' and 'xSBassets'): {}", outputException(e, true));
    Root::singleton().reload(true);
    Root::singleton().fullyLoad();
    reloadFromAssets();
  }

  Root::singleton().registerReloadListener(m_reloadListener = make_shared<CallbackListener>([this]() {
    m_needsAssetsReload = true;
  }));

  resetModWatcher();
  resetState();
}

void TitleScreen::initBackdropAndMusic() {
  auto assets = Root::singleton().assets();
  // FezzedOne: Needs to be wrapped with an exception handler to avoid unintuitive game closures if issues come up while reloading mods.
  try {
    m_celestialDatabase = make_shared<CelestialMasterDatabase>();
    auto randomWorld = m_celestialDatabase->findRandomWorld(10, 50, [this](CelestialCoordinate const& coordinate) {
                                            return is<TerrestrialWorldParameters>(m_celestialDatabase->parameters(coordinate)->visitableParameters());
                                          })
                           .take();

    if (auto name = m_celestialDatabase->name(randomWorld))
      Logger::info("Title world is {} @ CelestialWorld:{}", Text::stripEscapeCodes(*name), randomWorld);

    SkyParameters skyParameters(randomWorld, m_celestialDatabase);
    m_skyBackdrop = make_shared<Sky>(skyParameters, true);
  } catch (std::exception const& e) {
    Logger::error("Exception caught initialising title screen backdrop, skipping: {}", outputException(e, true));
  }

  try {
    m_musicTrack = make_shared<AmbientNoisesDescription>(assets->json("/interface/windowconfig/title.config:music").toObject(), "/");
  } catch (std::exception const& e) {
    m_musicTrack = {};
    Logger::error("Exception caught initialising title screen music, skipping: {}", outputException(e, true));
  }
}

void TitleScreen::reloadFromAssets() {
  Logger::info("TitleScreen: Rebuilding title screen panes and backdrop after asset reload");

  TitleState prevState = m_titleState;
  bool prevSkipConnect = m_skipMultiPlayerConnection;
  String savedAddress = m_connectionAddress;
  String savedPort = m_connectionPort;
  String savedAccount = m_account;
  String savedPassword = m_password;
  String savedModsStatus;
  if (auto modsMenu = m_paneManager.maybeRegisteredPane<ModsMenu>("modsMenu"))
    savedModsStatus = modsMenu->statusText();

  // Suppress dismiss callbacks while tearing down stale panes.
  m_titleState = TitleState::Quit;
  m_paneManager.deregisterAllPanes();
  m_rightAnchoredButtons.clear();
  m_centerAnchoredButtons.clear();
  m_mainAppPlayer.reset();
  m_serverModWarningDialog.reset();

  m_musicTrackManager.cancelAll();
  m_currentMusicTrack.reset();

  if (m_playerStorage)
    m_playerStorage->reload();
  if (m_guiContext)
    m_guiContext->refreshKeybindings();

  m_cursor = InterfaceCursor();
  if (m_renderer)
    m_environmentPainter = make_shared<EnvironmentPainter>(m_renderer);
  initBackdropAndMusic();

  initMainMenu();
  initCharSelectionMenu();
  initCharCreationMenu();
  initMultiPlayerMenu();
  initOptionsMenu();
  initModsMenu();
  initModProfilesMenu();

  if (m_multiPlayerMenu) {
    setMultiPlayerAddress(savedAddress);
    setMultiPlayerPort(savedPort);
    setMultiPlayerAccount(savedAccount);
    setMultiPlayerPassword(savedPassword);
  }

  m_skipMultiPlayerConnection = prevSkipConnect;
  TitleState targetState = (prevState == TitleState::Quit) ? TitleState::Main : prevState;
  m_titleState = TitleState::Quit;
  switchState(targetState);

  if (!savedModsStatus.empty()) {
    if (auto modsMenu = m_paneManager.maybeRegisteredPane<ModsMenu>("modsMenu"))
      modsMenu->setStatus(savedModsStatus);
  }

  resetModWatcher();
}

void TitleScreen::renderInit(RendererPtr renderer) {
  m_renderer = std::move(renderer);
  m_environmentPainter = make_shared<EnvironmentPainter>(m_renderer);
}

void TitleScreen::render() {
  auto assets = Root::singleton().assets();

  float pixelRatio = m_guiContext->interfaceScale();
  Vec2F screenSize = Vec2F(m_guiContext->windowSize());
  auto skyRenderData = m_skyBackdrop->renderData();

  float pixelRatioBasis = screenSize[1] / 1080.0f;
  float starAndDebrisRatio = lerp(0.0625f, pixelRatioBasis * 2.0f, pixelRatio);
  float orbiterAndPlanetRatio = lerp(0.125f, pixelRatioBasis * 3.0f, pixelRatio);

  m_environmentPainter->renderStars(starAndDebrisRatio, screenSize, skyRenderData);
  m_environmentPainter->renderDebrisFields(starAndDebrisRatio, screenSize, skyRenderData);
  m_environmentPainter->renderBackOrbiters(orbiterAndPlanetRatio, screenSize, skyRenderData);
  m_environmentPainter->renderPlanetHorizon(orbiterAndPlanetRatio, screenSize, skyRenderData);
  m_environmentPainter->renderSky(screenSize, skyRenderData);
  m_environmentPainter->renderFrontOrbiters(orbiterAndPlanetRatio, screenSize, skyRenderData);

  m_renderer->flush();

  auto skyBackdropDarken = jsonToColor(assets->json("/interface/windowconfig/title.config:skyBackdropDarken"));
  m_renderer->render(renderFlatRect(RectF(0, 0, windowWidth(), windowHeight()), skyBackdropDarken.toRgba(), 0.0f));

  m_renderer->flush();

  for (auto& backdropImage : assets->json("/interface/windowconfig/title.config:backdropImages").toArray()) {
    Vec2F offset = jsonToVec2F(backdropImage.get(0)) * interfaceScale();
    String image = backdropImage.getString(1);
    float scale = backdropImage.getFloat(2);
    Vec2F origin = jsonToVec2F(backdropImage.getArray(3, {0.5f, 1.0f}));
    Vec2F imageSize = Vec2F(m_guiContext->textureSize(image)) * interfaceScale() * scale;

    Vec2F position = Vec2F(m_guiContext->windowSize()).piecewiseMultiply(origin);
    position += offset - imageSize.piecewiseMultiply(origin);

    // Optional fifth entry: an object of effects. `drift` slides the image back and forth
    // (amplitude in interface pixels, period in seconds, phase in turns) and `pulse` fades
    // it between two opacities. Both are sine waves, so the motion loops seamlessly.
    Vec4B colour = Vec4B::filled(255);
    Json effects = backdropImage.get(4, Json());
    if (effects.isType(Json::Type::Object)) {
      double now = Time::monotonicTime();
      auto wave = [now](float period, float phase) -> float {
        if (period == 0.0f)
          return 0.0f;
        return (float)std::sin((now / (double)period + (double)phase) * 2.0 * Constants::pi);
      };
      Json drift = effects.get("drift", Json());
      if (drift.isType(Json::Type::Object)) {
        Vec2F amplitude = jsonToVec2F(drift.getArray("amplitude", {0.0f, 0.0f}));
        Vec2F period = jsonToVec2F(drift.getArray("period", {0.0f, 0.0f}));
        Vec2F phase = jsonToVec2F(drift.getArray("phase", {0.0f, 0.0f}));
        position += Vec2F(amplitude[0] * wave(period[0], phase[0]), amplitude[1] * wave(period[1], phase[1])) * interfaceScale();
      }
      Json pulse = effects.get("pulse", Json());
      if (pulse.isType(Json::Type::Object)) {
        float lo = pulse.getFloat("min", 0.0f);
        float hi = pulse.getFloat("max", 1.0f);
        float level = lo + (hi - lo) * (0.5f + 0.5f * wave(pulse.getFloat("period", 0.0f), pulse.getFloat("phase", 0.0f)));
        colour[3] = (uint8_t)std::lround(clamp(level, 0.0f, 1.0f) * 255.0f);
      }
    }

    RectF screenCoords(position, position + imageSize);
    m_guiContext->drawQuad(image, screenCoords, colour);
  }

  m_renderer->flush();

  m_paneManager.render();
  if (m_modsChangedOnDisk && !finishedState())
    renderModChangedBanner();
  renderCursor();

  m_renderer->flush();
}

bool TitleScreen::handleInputEvent(InputEvent const& event) {
  if (auto mouseMove = event.ptr<MouseMoveEvent>()) {
    m_cursorScreenPos = mouseMove->mousePosition;
    if (m_modsChangedOnDisk && !finishedState()) {
      auto ifacePos = Vec2F(m_cursorScreenPos) / interfaceScale();
      m_modChangedBannerHovered = modChangedBannerRect().contains(ifacePos);
    } else {
      m_modChangedBannerHovered = false;
    }
  }

  if (m_modsChangedOnDisk && !finishedState()) {
    if (auto mouseDown = event.ptr<MouseButtonDownEvent>()) {
      if (mouseDown->mouseButton == MouseButton::Left) {
        auto ifacePos = Vec2F(mouseDown->mousePosition) / interfaceScale();
        if (modChangedBannerRect().contains(ifacePos)) {
          reloadModsFromDisk();
          return true;
        }
      }
    }
  }

  if (event.is<KeyDownEvent>()) {
    if (GuiContext::singleton().actions(event).contains(InterfaceAction::TitleBack)) {
      back();
      return true;
    }
  }

  return m_paneManager.sendInputEvent(event);
}

void TitleScreen::update(float dt) {
  if (m_needsAssetsReload) {
    m_needsAssetsReload = false;
    try {
      reloadFromAssets();
    } catch (std::exception const& e) {
      Logger::error("[xSB] TitleScreen: Exception caught reloading title screen, reloading again without mods (only 'base' and 'xSBassets'): {}", outputException(e, true));
      Root::singleton().reload(true);
      reloadFromAssets();
      m_needsAssetsReload = false;
    }
  }

// @FezzedOne: Disabled mod file polling on Windows because Windows's filesystem handling is fucking garbage.
#ifndef STAR_SYSTEM_WINDOWS
  if (!finishedState()) {
    m_modWatchPollAccum += dt;
    if (m_modWatchPollAccum >= 0.5f) {
      m_modWatchPollAccum = 0.0f;
      bool dirtyNow = m_modWatcher.poll();
      if (!dirtyNow) {
        if (auto assets = Root::singleton().assets())
          dirtyNow = assets->filesystemDirty();
      }
      if (dirtyNow && !m_modsChangedOnDisk) {
        m_modsChangedOnDisk = true;
        Logger::info("TitleScreen: Detected mod file changes on disk");
        if (auto modsMenu = m_paneManager.maybeRegisteredPane<ModsMenu>("modsMenu"))
          modsMenu->notifyFilesystemDirty();
      }
    }
  }
#endif

  m_cursor.update(dt);

  for (auto p : m_rightAnchoredButtons)
    p.first->setPosition(Vec2I((int)((float)m_guiContext->windowWidth() / m_guiContext->interfaceScale()), 0) + p.second);
  for (auto p : m_centerAnchoredButtons)
    p.first->setPosition(Vec2I(((int)((float)m_guiContext->windowWidth() / 2) / m_guiContext->interfaceScale()), 0) + p.second);
  m_mainMenu->determineSizeFromChildren();

  m_skyBackdrop->update(dt);
  m_environmentPainter->update(dt);

  m_paneManager.update(dt);

  if (!finishedState()) {
    if (auto audioSample = m_musicTrackManager.updateAmbient(m_musicTrack, m_skyBackdrop->isDayTime())) {
      m_currentMusicTrack = audioSample;
      audioSample->setMixerGroup(MixerGroup::Music);
      audioSample->setLoops(0);
      m_mixer->play(audioSample);
    }
  }
}

bool TitleScreen::textInputActive() const {
  return m_paneManager.keyboardCapturedForTextInput();
}

TitleState TitleScreen::currentState() const {
  return m_titleState;
}

bool TitleScreen::finishedState() const {
  switch (m_titleState) {
    case TitleState::StartSinglePlayer:
    case TitleState::StartMultiPlayer:
    case TitleState::Quit:
      return true;
    default:
      return false;
  }
}

void TitleScreen::resetState() {
  switchState(TitleState::Main);
  if (m_currentMusicTrack)
    m_currentMusicTrack->setVolume(1.0f, 4.0f);
}

void TitleScreen::goToMultiPlayerSelectCharacter(bool skipConnection) {
  m_skipMultiPlayerConnection = skipConnection;
  refreshCharacterSelection();
  switchState(TitleState::MultiPlayerSelectCharacter);
}

void TitleScreen::goToMultiPlayerConnect() {
  m_skipMultiPlayerConnection = false;
  switchState(TitleState::MultiPlayerConnect);
}

void TitleScreen::goToMultiPlayerPrepare(bool skipConnection) {
  m_skipMultiPlayerConnection = skipConnection;
  switchState(TitleState::MultiPlayerPrepare);
}

void TitleScreen::setMultiPlayerPrepareStatus(Maybe<String> const& status) {
  if (status == m_multiPlayerPrepareStatus || !m_multiPlayerMenu)
    return;

  // Interface mods are free to replace the connection menu, so the button may not be there.
  auto button = as<ButtonWidget>(m_multiPlayerMenu->findChild("connect"));
  if (!button)
    return;

  if (!m_multiPlayerPrepareStatus)
    m_connectButtonCaption = button->text();
  button->setText(status.value(m_connectButtonCaption));
  button->setEnabled(!status);
  m_multiPlayerPrepareStatus = status;
}

void TitleScreen::refreshCharacterSelection() {
  m_mainAppPlayer.reset();
  if (auto pane = m_paneManager.registeredPane<CharSelectionPane>("charSelectionMenu"))
    pane->updateCharacterPlates();
}

void TitleScreen::displayServerModWarning(String const& message, std::function<void()> onAccept, std::function<void()> onCancel) {
  auto assets = Root::singleton().assets();
  try {
    m_serverModWarningDialog = make_shared<ConfirmationDialog>();
    m_serverModWarningDialog->displayConfirmation(
        JsonObject{
            {"paneLayout", "/interface/windowconfig/warpout.config:paneLayout"},
            {"title", Localization::getString(assets, "serverModWarning.title", "Unknown Server Mods")},
            {"subtitle", Localization::getString(assets, "serverModWarning.subtitle", "Security Warning")},
            {"message", message},
            {"okCaption", Localization::getString(assets, "serverModWarning.okCaption", "Trust")},
            {"cancelCaption", Localization::getString(assets, "serverModWarning.cancelCaption", "Cancel")},
        },
        [onAccept](Widget*) {
          if (onAccept)
            onAccept();
        },
        [onCancel](Widget*) {
          if (onCancel)
            onCancel();
        });
    m_paneManager.displayPane(PaneLayer::ModalWindow, m_serverModWarningDialog);
  } catch (std::exception const& e) {
    Logger::error("[xSB] Exception thrown while displaying server warning dialogue, cancelling mod synchronisation: {}", outputException(e, true));
    m_serverModWarningDialog.reset();
    onCancel();
  }
}

void TitleScreen::stopMusic() {
  if (m_currentMusicTrack)
    m_currentMusicTrack->stop(8.0f);
}

PlayerPtr TitleScreen::currentlySelectedPlayer() const {
  return m_mainAppPlayer;
}

String TitleScreen::multiPlayerAddress() const {
  return m_connectionAddress;
}

void TitleScreen::setMultiPlayerAddress(String address) {
  if (!m_multiPlayerMenu) return;
  m_multiPlayerMenu->fetchChild<TextBoxWidget>("address")->setText(address);
  m_connectionAddress = std::move(address);
}

String TitleScreen::multiPlayerPort() const {
  return m_connectionPort;
}

void TitleScreen::setMultiPlayerPort(String port) {
  if (!m_multiPlayerMenu) return;
  m_multiPlayerMenu->fetchChild<TextBoxWidget>("port")->setText(port);
  m_connectionPort = std::move(port);
}

String TitleScreen::multiPlayerAccount() const {
  return m_account;
}

void TitleScreen::setMultiPlayerAccount(String account) {
  if (!m_multiPlayerMenu) return;
  m_multiPlayerMenu->fetchChild<TextBoxWidget>("account")->setText(account);
  m_account = std::move(account);
}

String TitleScreen::multiPlayerPassword() const {
  return m_password;
}

void TitleScreen::setMultiPlayerPassword(String password) {
  if (!m_multiPlayerMenu) return;
  m_multiPlayerMenu->fetchChild<TextBoxWidget>("password")->setText(password);
  m_password = std::move(password);
}

void TitleScreen::initMainMenu() {
  m_mainMenu = makeObject<Pane>();
  auto backMenu = makeObject<Pane>();

  auto assets = Root::singleton().assets();

  StringMap<WidgetCallbackFunc> buttonCallbacks;
  buttonCallbacks["singleplayer"] = [=](Widget*) { switchState(TitleState::SinglePlayerSelectCharacter); };
  buttonCallbacks["multiplayer"] = [=](Widget*) { switchState(TitleState::MultiPlayerConnect); };
  buttonCallbacks["options"] = [=](Widget*) { switchState(TitleState::Options); };
  buttonCallbacks["quit"] = [=](Widget*) { switchState(TitleState::Quit); };
  buttonCallbacks["back"] = [=](Widget*) { back(); };
  buttonCallbacks["mods"] = [=](Widget*) { switchState(TitleState::Mods); };
  buttonCallbacks["saves"] = [=](Widget*) { switchState(TitleState::Saves); };
  buttonCallbacks["workshop"] = [=](Widget*) { openWorkshop(); };

  for (auto buttonConfig : assets->json("/interface/windowconfig/title.config:mainMenuButtons").toArray()) {
    String key = buttonConfig.getString("key");
    if (!buttonCallbacks.contains(key))
      continue;
    String image = buttonConfig.getString("button");
    String imageHover = buttonConfig.getString("hover");
    String anchor = buttonConfig.optString("anchor").value("left");
    Vec2I offset = jsonToVec2I(buttonConfig.get("offset"));
    WidgetCallbackFunc callback = buttonCallbacks.get(key);
    bool rightAnchored = buttonConfig.getBool("rightAnchored", false);
    bool hasPressedOffset = buttonConfig.contains("pressedOffset");

    auto button = makeObject<ButtonWidget>(callback, image, imageHover, "", "");
    button->setPosition(offset);
    if (hasPressedOffset) {
      Vec2I pressedOffset = jsonToVec2I(buttonConfig.get("pressedOffset"));
      button->setPressedOffset(pressedOffset);
    }

    if (anchor == "right" || rightAnchored)
      m_rightAnchoredButtons.append({button, offset});
    else if (anchor == "center")
      m_centerAnchoredButtons.append({button, offset});

    if (key == "back")
      backMenu->addChild(key, button);
    else
      m_mainMenu->addChild(key, button);
  }

  m_mainMenu->setAnchor(PaneAnchor::BottomLeft);
  m_mainMenu->lockPosition();

  backMenu->determineSizeFromChildren();
  backMenu->setAnchor(PaneAnchor::BottomLeft);
  backMenu->lockPosition();

  m_paneManager.registerPane("mainMenu", PaneLayer::Hud, m_mainMenu);
  m_paneManager.registerPane("backMenu", PaneLayer::Hud, backMenu);
}

void TitleScreen::initCharSelectionMenu() {
  auto deleteDialog = makeObject<Pane>();

  GuiReader reader;

  reader.registerCallback("delete", [=](Widget*) { deleteDialog->dismiss(); });
  reader.registerCallback("cancel", [=](Widget*) { deleteDialog->dismiss(); });

  reader.construct(Root::singleton().assets()->json("/interface/windowconfig/deletedialog.config"), deleteDialog.get());

  auto charSelectionMenu = makeObject<CharSelectionPane>(m_playerStorage, [=]() {
      if (m_titleState == TitleState::SinglePlayerSelectCharacter)
        switchState(TitleState::SinglePlayerCreateCharacter);
      else if (m_titleState == TitleState::MultiPlayerSelectCharacter)
        switchState(TitleState::MultiPlayerCreateCharacter); }, [=](PlayerPtr mainPlayer) {
      m_mainAppPlayer = mainPlayer;
      m_playerStorage->moveToFront(m_mainAppPlayer->uuid());
      if (m_titleState == TitleState::SinglePlayerSelectCharacter) {
        switchState(TitleState::StartSinglePlayer);
        } else if (m_titleState == TitleState::MultiPlayerSelectCharacter) {
          switchState(TitleState::StartMultiPlayer);
        } }, [=](Uuid playerUuid) {
      auto deleteDialog = m_paneManager.registeredPane("deleteDialog");
      deleteDialog->fetchChild<ButtonWidget>("delete")->setCallback([=](Widget*) {
        m_playerStorage->deletePlayer(playerUuid);
        deleteDialog->dismiss();
      });
      m_paneManager.displayRegisteredPane("deleteDialog"); });
  charSelectionMenu->setAnchor(PaneAnchor::Center);
  charSelectionMenu->lockPosition();

  m_paneManager.registerPane("deleteDialog", PaneLayer::ModalWindow, deleteDialog, [=](PanePtr const&) {
    charSelectionMenu->updateCharacterPlates();
  });
  m_paneManager.registerPane("charSelectionMenu", PaneLayer::Hud, charSelectionMenu);
}

void TitleScreen::initCharCreationMenu() {
  auto charCreationMenu = makeObject<CharCreationPane>([=](PlayerPtr newPlayer) {
    if (newPlayer) {
      m_mainAppPlayer = newPlayer;
      m_playerStorage->savePlayer(m_mainAppPlayer);
      m_playerStorage->moveToFront(m_mainAppPlayer->uuid());
    }
    back();
  });
  charCreationMenu->setAnchor(PaneAnchor::Center);
  charCreationMenu->lockPosition();

  m_paneManager.registerPane("charCreationMenu", PaneLayer::Hud, charCreationMenu);
}

// Degranon: Added a server list pane.
void TitleScreen::populateServerList(ListWidgetPtr list) {
  if (list && !m_serverList.isNull()) {
    list->clear();
    if (!m_serverList.isType(Json::Type::Array)) {
      Logger::warn("TitleScreen: \"serverList\" is not an array in xclient.config; ignoring");
      return;
    }
    String defaultPort = String(toString(Root::singleton().configuration()->get("gameServerPort").toUInt()));
    size_t ignoredEntries = 0;
    for (auto const& server : m_serverList.iterateArray()) {
      if (!server.isType(Json::Type::Object)) {
        ignoredEntries++;
        continue;
      }
      Json address = server.opt("address").value(Json()),
           port = server.opt("port").value(""),
           account = server.opt("account").value("");
      if (address.isType(Json::Type::String) && account.isType(Json::Type::String)) {
        auto listItem = list->addItem();
        auto portString = port.toString();
        listItem->fetchChild<LabelWidget>("shownAddress")->setText(address.toString() + ":" + (portString.empty() ? defaultPort : portString));
        listItem->fetchChild<LabelWidget>("address")->setText(address.toString());
        listItem->fetchChild<LabelWidget>("port")->setText(port.toString());
        listItem->fetchChild<LabelWidget>("account")->setText(account.toString());
        listItem->setData(server);
      } else {
        ignoredEntries++;
      }
    }
    if (ignoredEntries)
      Logger::warn("TitleScreen: Ignored {} invalid server list {} while populating server list",
          ignoredEntries, ignoredEntries == 1 ? "entry" : "entries");
  }
};

void TitleScreen::initMultiPlayerMenu() {
  m_multiPlayerMenu = makeObject<Pane>();
  m_serverSelectPane = makeObject<Pane>();

  GuiReader readerConnect;
  GuiReader readerServer;

  auto assets = Root::singleton().assets();

  m_serverList = Root::singleton().configuration()->get("serverList");
  if (!m_serverList.isType(Json::Type::Array))
    m_serverList = JsonArray();

  readerServer.registerCallback("saveServer", [=](Widget*) {
    Json serverData = JsonObject{
        {"address", multiPlayerAddress()},
        {"account", multiPlayerAccount()},
        {"port", multiPlayerPort()},
        //{"password", multiPlayerPassword()}
    };

    auto serverList = m_serverSelectPane->fetchChild<ListWidget>("serverSelectArea.serverList");
    if (auto const pos = serverList->selectedItem(); pos != NPos) { // Edit existing
      m_serverList = m_serverList.set(pos, serverData);
    } else { // Save new
      m_serverList = m_serverList.insert(0, serverData);
    }

    populateServerList(serverList);
    Root::singleton().configuration()->set("serverList", m_serverList);
  });

  readerServer.construct(assets->json("/interface/windowconfig/serverselect.config"), m_serverSelectPane.get());

  auto serverList = m_serverSelectPane->fetchChild<ListWidget>("serverSelectArea.serverList");

  serverList->registerMemberCallback("delete", [=](Widget* widget) {
    if (auto const pos = serverList->selectedItem(); pos != NPos) {
      m_serverList = m_serverList.eraseIndex(pos);
    }
    populateServerList(serverList);
    Root::singleton().configuration()->set("serverList", m_serverList);
  });

  serverList->setCallback([=](Widget*) {
    if (auto selectedItem = serverList->selectedWidget()) {
      if (selectedItem->findChild<ButtonWidget>("delete")->isHovered())
        return;
      auto& data = selectedItem->data();
      setMultiPlayerAddress(data.getString("address", ""));
      setMultiPlayerPort(data.getString("port", ""));
      setMultiPlayerAccount(data.getString("account", ""));
      setMultiPlayerPassword(data.getString("password", ""));

      if (auto passwordWidget = m_multiPlayerMenu->fetchChild("password"))
        passwordWidget->focus();
    }
  });

  readerConnect.registerCallback("address", [=](Widget* obj) {
    m_connectionAddress = convert<TextBoxWidget>(obj)->getText().trim();
    m_serverSelectPane->fetchChild<ButtonWidget>("save")->setVisibility(multiPlayerAddress().length() > 0);
  });

  readerConnect.registerCallback("port", [=](Widget* obj) {
    m_connectionPort = convert<TextBoxWidget>(obj)->getText().trim();
  });

  readerConnect.registerCallback("account", [=](Widget* obj) {
    m_account = convert<TextBoxWidget>(obj)->getText().trim();
  });

  readerConnect.registerCallback("password", [=](Widget* obj) {
    m_password = convert<TextBoxWidget>(obj)->getText().trim();
  });

  readerConnect.registerCallback("connect", [=](Widget*) {
    switchState(TitleState::MultiPlayerPrepare);
  });
  readerConnect.construct(assets->json("/interface/windowconfig/multiplayer.config"), m_multiPlayerMenu.get());

  populateServerList(serverList);

  m_paneManager.registerPane("multiplayerMenu", PaneLayer::Hud, m_multiPlayerMenu);
  m_paneManager.registerPane("serverList", PaneLayer::Hud, m_serverSelectPane);
}

void TitleScreen::initOptionsMenu() {
  auto optionsMenu = makeObject<OptionsMenu>(&m_paneManager);
  optionsMenu->setAnchor(PaneAnchor::Center);
  optionsMenu->lockPosition();

  m_paneManager.registerPane("optionsMenu", PaneLayer::Hud, optionsMenu, [this](PanePtr const&) {
    back();
  });
}

void TitleScreen::initModsMenu() {
  auto modsMenu = makeObject<ModsMenu>(&m_paneManager, m_modProfileManager, m_onSaveSwap);
  modsMenu->setAnchor(PaneAnchor::Center);
  modsMenu->lockPosition();

  m_paneManager.registerPane("modsMenu", PaneLayer::Hud, modsMenu, [this](PanePtr const&) {
    back();
  });
}

void TitleScreen::initModProfilesMenu() {
  if (!m_modProfileManager)
    return;

  auto profilesMenu = makeObject<ModProfilesMenu>(
      m_modProfileManager,
      [this](ModProfile const&, SaveDirectories const& saveDirs) {
        if (m_onSaveSwap)
          m_onSaveSwap(saveDirs);
      });
  profilesMenu->setAnchor(PaneAnchor::Center);
  profilesMenu->lockPosition();

  m_paneManager.registerPane("modProfilesMenu", PaneLayer::Hud, profilesMenu, [this](PanePtr const&) {
    back();
  });
}

void TitleScreen::openWorkshop() {
  try {
    auto desktopService = m_guiContext->applicationController()->desktopService();
    if (!desktopService) {
      Logger::warn("TitleScreen: DesktopService unavailable; cannot open Steam Workshop");
      return;
    }
    String url = SteamWorkshopClient::workshopHomeUrl();
    auto assets = Root::singleton().assets();
    if (assets->assetExists("/interface/modsmenu/modsmenu.config")) {
      auto cfg = assets->json("/interface/modsmenu/modsmenu.config");
      if (auto webLink = cfg.optString("workshopWebLink"); webLink && !webLink->empty())
        url = *webLink;
      else if (auto wsLink = cfg.optString("workshopLink"); wsLink && !wsLink->empty())
        url = *wsLink;
    }
    desktopService->openUrl(url);
  } catch (std::exception const& e) {
    Logger::warn("TitleScreen: Failed to open Steam Workshop: {}", e.what());
  }
}

void TitleScreen::resetModWatcher() {
  auto& root = Root::singleton();
  StringList roots = root.configuredAssetDirectories();
  roots.appendAll(root.modDirectories());
  StringList activeSources;
  if (auto assets = root.assets())
    activeSources = assets->assetSources();
  m_modWatcher.reset(roots, activeSources);
  m_modsChangedOnDisk = false;
  m_modChangedBannerHovered = false;
  m_modWatchPollAccum = 0.0f;
  m_modChangedBannerText = Localization::getString(
      root.assets(), "modsChangedOnDiskBanner", "Mods changed on disk - Click to Reload");
}

void TitleScreen::reloadModsFromDisk() {
  try {
    auto& root = Root::singleton();
    auto res = root.reloadModsFromFilesystem();

    if (m_modProfileManager && m_onSaveSwap) {
      auto updatedMods = m_modProfileManager->discoverMods(
          root.configuredAssetDirectories(), root.modDirectories(), root.disabledAssetSources());
      auto activeNonLocal = ModProfileManager::extractActiveNonLocalModIds(updatedMods);
      auto dirs = m_modProfileManager->resolveActiveSaveDirectories(activeNonLocal);
      m_onSaveSwap(dirs);
    }

    if (res.assetDelta.empty()) {
      if (auto modsMenu = m_paneManager.maybeRegisteredPane<ModsMenu>("modsMenu"))
        modsMenu->refreshModList();
    }
    resetModWatcher();
  } catch (std::exception const& e) {
    Logger::error("TitleScreen: Failed to reload mods from disk: {}", e.what());
  }
}

RectF TitleScreen::modChangedBannerRect() const {
  Vec2F winIface = Vec2F(m_guiContext->windowSize()) / interfaceScale();
  String const& text = m_modChangedBannerText.empty()
                           ? String("Mods changed on disk - Click to Reload")
                           : m_modChangedBannerText;
  m_guiContext->setDefaultFont();
  m_guiContext->setFontSize(7);
  float const bannerW = std::max(198.0f, static_cast<float>(m_guiContext->stringWidth(text)) + 16.0f);
  float const bannerH = 18.0f;
  float const margin = 8.0f;
  return RectF::withSize(Vec2F(winIface[0] - bannerW - margin, winIface[1] - bannerH - margin), Vec2F(bannerW, bannerH));
}

void TitleScreen::renderModChangedBanner() {
  String const& text = m_modChangedBannerText.empty()
                           ? String("Mods changed on disk - Click to Reload")
                           : m_modChangedBannerText;
  RectF rect = modChangedBannerRect();
  Vec4B borderColor = m_modChangedBannerHovered ? Vec4B(255, 224, 112, 245) : Vec4B(220, 170, 56, 230);
  Vec4B fillColor = m_modChangedBannerHovered ? Vec4B(48, 42, 24, 235) : Vec4B(28, 26, 22, 220);

  m_guiContext->drawInterfaceQuad(rect, borderColor);
  m_guiContext->drawInterfaceQuad(RectF(rect.min() + Vec2F(1.0f, 1.0f), rect.max() - Vec2F(1.0f, 1.0f)), fillColor);

  m_guiContext->setDefaultFont();
  m_guiContext->setFontSize(7);
  m_guiContext->setFontMode(FontMode::Shadow);
  m_guiContext->setFontColor(m_modChangedBannerHovered ? Vec4B(255, 246, 178, 255) : Vec4B(255, 218, 96, 255));
  m_guiContext->renderInterfaceText(
      text,
      TextPositioning(rect.center() + Vec2F(0.0f, 0.5f), HorizontalAnchor::HMidAnchor, VerticalAnchor::VMidAnchor));
  m_guiContext->setFontMode(FontMode::Normal);
  m_renderer->flush();
}

void TitleScreen::switchState(TitleState titleState) {
  if (m_titleState == titleState)
    return;

  m_paneManager.dismissAllPanes();
  m_titleState = titleState;

  // Clear the 'skip multi player connection' flag if we leave the multi player
  // menus
  if (m_titleState < TitleState::MultiPlayerConnect || m_titleState > TitleState::MultiPlayerCreateCharacter)
    m_skipMultiPlayerConnection = false;

  if (titleState == TitleState::Main) {
    m_paneManager.displayRegisteredPane("mainMenu");
  } else {
    m_paneManager.displayRegisteredPane("backMenu");

    if (titleState == TitleState::Options) {
      m_paneManager.displayRegisteredPane("optionsMenu");
    }
    if (titleState == TitleState::Mods) {
      m_paneManager.displayRegisteredPane("modsMenu");
    } else if (titleState == TitleState::Saves) {
      if (m_paneManager.registeredPane("modProfilesMenu"))
        m_paneManager.displayRegisteredPane("modProfilesMenu");
    } else if (titleState == TitleState::SinglePlayerSelectCharacter) {
      m_paneManager.displayRegisteredPane("charSelectionMenu");
    } else if (titleState == TitleState::SinglePlayerCreateCharacter) {
      m_paneManager.displayRegisteredPane("charCreationMenu");
    } else if (titleState == TitleState::MultiPlayerSelectCharacter) {
      m_paneManager.displayRegisteredPane("charSelectionMenu");
    } else if (titleState == TitleState::MultiPlayerCreateCharacter) {
      m_paneManager.displayRegisteredPane("charCreationMenu");
    } else if (titleState == TitleState::MultiPlayerConnect || titleState == TitleState::MultiPlayerPrepare) {
      m_paneManager.displayRegisteredPane("multiplayerMenu");
      m_paneManager.displayRegisteredPane("serverList");
      if (titleState == TitleState::MultiPlayerConnect) {
        if (auto addressWidget = m_multiPlayerMenu->fetchChild("address"))
          addressWidget->focus();
      }
    }
  }

  if (titleState == TitleState::Quit)
    m_musicTrackManager.cancelAll();
}

void TitleScreen::back() {
  if (m_titleState == TitleState::Options)
    switchState(TitleState::Main);
  else if (m_titleState == TitleState::Mods)
    switchState(TitleState::Main);
  else if (m_titleState == TitleState::Saves)
    switchState(TitleState::Main);
  else if (m_titleState == TitleState::SinglePlayerSelectCharacter)
    switchState(TitleState::Main);
  else if (m_titleState == TitleState::SinglePlayerCreateCharacter)
    switchState(TitleState::SinglePlayerSelectCharacter);
  else if (m_titleState == TitleState::MultiPlayerConnect)
    switchState(TitleState::Main);
  else if (m_titleState == TitleState::MultiPlayerPrepare)
    switchState(m_skipMultiPlayerConnection ? TitleState::Main : TitleState::MultiPlayerConnect);
  else if (m_titleState == TitleState::MultiPlayerSelectCharacter)
    switchState(m_skipMultiPlayerConnection ? TitleState::Main : TitleState::MultiPlayerConnect);
  else if (m_titleState == TitleState::MultiPlayerCreateCharacter)
    switchState(TitleState::MultiPlayerSelectCharacter);
}

void TitleScreen::renderCursor() {
  auto assets = Root::singleton().assets();

  Vec2I cursorPos = m_cursorScreenPos;
  Vec2I cursorSize = m_cursor.size();
  Vec2I cursorOffset = m_cursor.offset();
  unsigned int cursorScale = m_cursor.scale(interfaceScale());
  Drawable cursorDrawable = m_cursor.drawable();

  cursorPos[0] -= cursorOffset[0] * cursorScale;
  cursorPos[1] -= (cursorSize[1] - cursorOffset[1]) * cursorScale;

  bool needsToDrawCursor = false,
       hardwareCursorDisabled = Root::singleton().configuration()->get("disableHardwareCursor").optBool().value(false);
  if (hardwareCursorDisabled)
    needsToDrawCursor = true;
  else
    needsToDrawCursor = !m_guiContext->trySetCursor(cursorDrawable, cursorOffset, cursorScale);
  if (needsToDrawCursor) m_guiContext->drawDrawable(cursorDrawable, Vec2F(cursorPos), cursorScale);
  m_guiContext->applicationController()->setCursorVisible(!needsToDrawCursor);
}

float TitleScreen::interfaceScale() const {
  return m_guiContext->interfaceScale();
}

unsigned TitleScreen::windowHeight() const {
  return m_guiContext->windowHeight();
}

unsigned TitleScreen::windowWidth() const {
  return m_guiContext->windowWidth();
}

} // namespace Star
