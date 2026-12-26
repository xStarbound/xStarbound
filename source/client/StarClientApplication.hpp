#ifndef STAR_CLIENT_APPLICATION_HPP
#define STAR_CLIENT_APPLICATION_HPP

#include "StarCinematic.hpp"
#include "StarErrorScreen.hpp"
#include "StarGameTypes.hpp"
#include "StarKeyBindings.hpp"
#include "StarMainApplication.hpp"
#include "StarMainInterface.hpp"
#include "StarMainMixer.hpp"
#include "StarModProfileManager.hpp"
#include "StarServerModSync.hpp"
#include "StarTitleScreen.hpp"
#include "StarUniverseClient.hpp"
#include "StarUniverseServer.hpp"
#include "StarWorldPainter.hpp"

namespace Star {

STAR_CLASS(Input);
STAR_CLASS(Voice);

class ClientApplication : public Application {
protected:
  virtual void startup(StringList const& cmdLineArgs) override;
  virtual void shutdown() override;

  virtual void applicationInit(ApplicationControllerPtr appController) override;
  virtual void renderInit(RendererPtr renderer) override;

  virtual void windowChanged(WindowMode windowMode, Vec2U screenSize) override;

  virtual void processInput(InputEvent const& event) override;

  virtual void update(bool shiftHeld = false) override;
  virtual void render() override;

  virtual void getAudioData(int16_t* stream, size_t len) override;

public:
  void renderReload();
  void reloadShaders();
  void setPostProcessLayerPasses(String const& layer, unsigned passes);
  void setPostProcessGroupEnabled(String const& group, bool enabled, Maybe<bool> save = {});
  bool postProcessGroupEnabled(String const& group) const;
  Json postProcessGroups() const;
  unsigned framesSkipped() const;

private:
  struct PostProcessGroup {
    bool enabled;
    Maybe<String> configKey;
  };

  struct PostProcessLayer {
    StringList effects;
    unsigned passes;
    PostProcessGroup* group;
    RenderStage stage = RenderStage::PostWorld;
    Maybe<String> configFlag;
    Maybe<String> onlyWhenGlobalTrue;
  };

  String preprocessShaderSource(AssetsConstPtr const& assets, String const& sourcePath, String const& source, JsonObject const& defines, Set<String>& includedPaths) const;
  bool hasActivePostProcessLayers(Maybe<RenderStage> stage = {});
  void runRenderStage(RenderStage stage);
  void applySavedShaderParameters();
  enum class MainAppState {
    Quit,
    Startup,
    Mods,
    ModsWarning,
    Splash,
    Error,
    Title,
    SinglePlayer,
    MultiPlayer
  };

  struct PendingMultiPlayerConnection {
    Variant<P2PNetworkingPeerId, HostAddressWithPort> server;
    String account;
    String password;
    bool forceLegacyConnection = false;
  };

  void changeState(MainAppState newState, bool shiftHeld = false);
  void setError(String const& error);
  void setError(String const& error, std::exception const& e);

  void updateMods(float dt, bool shiftHeld = false);
  void updateModsWarning(float dt, bool shiftHeld = false);
  void updateSplash(float dt);
  void updateError(float dt);
  void updateTitle(float dt);
  void updateRunning(float dt);

  void initBootModSelection();
  void initModProfileManager();
  void switchSaveProfile(SaveDirectories const& dirs);
  void beginMultiPlayerPrepare();
  void updateMultiPlayerPrepare();
  void cancelMultiPlayerPrepare();
  void applyServerModSyncPlan(ServerModSyncPlan const& plan, ServerModList const& serverList);
  void finishMultiPlayerPrepare();
  Maybe<String> multiPlayerPrepareStatus() const;

  bool isActionTaken(InterfaceAction action) const;
  bool isActionTakenEdge(InterfaceAction action) const;

  void updateCamera(float dt);

  RootUPtr m_root;
  ThreadFunction<void> m_rootLoader;
  MainAppState m_state = MainAppState::Startup;

  // Valid after applicationInit is called
  MainMixerPtr m_mainMixer;
  GuiContextPtr m_guiContext;
  InputPtr m_input;
  VoicePtr m_voice;

  // Valid after renderInit is called the first time
  CinematicPtr m_cinematicOverlay;
  ErrorScreenPtr m_errorScreen;

  // Valid if main app state >= Title
  PlayerStoragePtr m_playerStorage;
  StatisticsPtr m_statistics;
  UniverseClientPtr m_universeClient;
  TitleScreenPtr m_titleScreen;

  // Valid if main app state > Title
  PlayerPtr m_player;
  WorldPainterPtr m_worldPainter;
  WorldRenderData m_renderData;
  MainInterfacePtr m_mainInterface;

  // Valid if main app state == SinglePlayer
  UniverseServerPtr m_universeServer;

  float m_cameraXOffset = 0.0f;
  float m_cameraYOffset = 0.0f;
  bool m_snapBackCameraOffset = false;
  int m_cameraOffsetDownTicks = 0;
  Vec2F m_cameraPositionSmoother;
  Vec2F m_cameraSmoothDelta;

  // int m_minInterfaceScale = 2;
  // int m_maxInterfaceScale = 3;
  // Vec2F m_crossoverRes;

  Vec2F m_controllerLeftStick;
  Vec2F m_controllerRightStick;
  List<KeyDownEvent> m_heldKeyEvents;
  List<KeyDownEvent> m_edgeKeyEvents;

  Maybe<PendingMultiPlayerConnection> m_pendingMultiPlayerConnection;
  Maybe<HostAddressWithPort> m_currentRemoteJoin;

  struct ServerPrepareState {
    enum class Phase {
      Probing,
      AwaitingSecurityWarning,
      DownloadingWorkshopMods,
      ApplyingMods
    };
    Phase phase = Phase::Probing;
    String displayAddress;
    bool skipConnectionScreen = false;
    ThreadFunction<ServerModProbeResult> probeThread;
    ServerModList serverModList;
    ServerModSyncPlan syncPlan;
    StringList pendingWorkshopDownloads;
    double downloadStartTime = 0.0;
    size_t installedDownloads = 0;
    // Updates left before the plan is applied, so the "loading" status is drawn first.
    unsigned applyDelayUpdates = 0;
  };
  ModProfileManagerPtr m_modProfileManager;
  String m_activePlayerStorageDir;
  String m_activeUniverseStorageDir;
  shared_ptr<ServerPrepareState> m_serverPrepareState;
  StringSet m_bootWorkshopDownloadRequested;
  double m_bootWorkshopDownloadStart = 0.0;

  bool m_skipWorkshop = false;
  unsigned m_framesSkipped = 0;

  ListenerPtr m_reloadListener;
  bool m_reloadFailed = false;
  bool m_errorScreenReloadPending = false;
  StringMap<PostProcessGroup> m_postProcessGroups;
  List<PostProcessLayer> m_postProcessLayers;
  StringMap<size_t> m_labelledPostProcessLayers;
  bool m_forceStaticCacheRebuild = true;
};

} // namespace Star

#endif
