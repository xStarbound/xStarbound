#include "StarClientApplication.hpp"
#include "StarConfiguration.hpp"
#include "StarLexicalCast.hpp"
#include "StarLocalization.hpp"
#include "StarLogging.hpp"
#include "StarNetPacketSocket.hpp"
#include "StarPlayerStorage.hpp"
#include "StarRoot.hpp"
#include "StarStatistics.hpp"
#include "StarSteamWorkshopClient.hpp"
#include "StarTcp.hpp"
#include "StarTime.hpp"
#include "StarUniverseConnection.hpp"

namespace Star {

void ClientApplication::initBootModSelection() {
  if (!m_modProfileManager)
    m_modProfileManager = make_shared<ModProfileManager>(m_root->toStoragePath(""));

  if (!m_modProfileManager->hasBootModSelection())
    return;

  // Use inspectLocalOnly=false so Root::assets() is NOT lazily constructed before we apply disabled sources.
  auto configuredMods = m_modProfileManager->discoverMods(
      m_root->configuredAssetDirectories(), {}, {}, false);
  StringSet disabledPaths = m_modProfileManager->computeBootDisabledPaths(configuredMods);
  Logger::info("ClientApplication: Applying saved boot mod list ({} of {} configured sources disabled)",
      disabledPaths.size(), configuredMods.size());
  m_root->setDisabledAssetSources(disabledPaths);
}

void ClientApplication::initModProfileManager() {
  if (!m_modProfileManager)
    m_modProfileManager = make_shared<ModProfileManager>(m_root->toStoragePath(""));

  auto allMods = m_modProfileManager->discoverMods(
      m_root->configuredAssetDirectories(), m_root->modDirectories(), m_root->disabledAssetSources());
  StringList initialNonLocalIds = ModProfileManager::extractActiveNonLocalModIds(allMods);

  // Preserve existing saves under storage/player and storage/universe seamlessly on first run.
  m_modProfileManager->bindInitialLegacyCombination(initialNonLocalIds);

  SaveDirectories dirs = m_modProfileManager->resolveActiveSaveDirectories(initialNonLocalIds);
  m_activePlayerStorageDir = dirs.playerDirectory;
  m_activeUniverseStorageDir = dirs.universeDirectory;

  Logger::info("ClientApplication: Active save profile '{}' (player='{}', universe='{}')",
      dirs.combinationKey, m_activePlayerStorageDir, m_activeUniverseStorageDir);
}

void ClientApplication::switchSaveProfile(SaveDirectories const& dirs) {
  m_activePlayerStorageDir = dirs.playerDirectory;
  m_activeUniverseStorageDir = dirs.universeDirectory;

  if (m_playerStorage && m_playerStorage->storageDirectory() != m_activePlayerStorageDir)
    m_playerStorage->switchStorageDirectory(m_activePlayerStorageDir);

  if (m_statistics) {
    m_statistics->writeStatistics();
    m_statistics = make_shared<Statistics>(m_activePlayerStorageDir, appController()->statisticsService());
  }

  if (m_titleScreen)
    m_titleScreen->refreshCharacterSelection();

  Logger::info("ClientApplication: Switched save profile to '{}' (player='{}', universe='{}')",
      dirs.combinationKey, m_activePlayerStorageDir, m_activeUniverseStorageDir);
}

void ClientApplication::beginMultiPlayerPrepare() {
  auto state = make_shared<ServerPrepareState>();
  bool isP2P = m_pendingMultiPlayerConnection && m_pendingMultiPlayerConnection->server.is<P2PNetworkingPeerId>();
  state->skipConnectionScreen = isP2P;

  if (!isP2P) {
    auto rawAddressString = m_titleScreen->multiPlayerAddress().trim();
    bool forceLegacyConnection = rawAddressString.beginsWith('@');
    auto addressString = rawAddressString.trimBeg("@");
    auto portString = m_titleScreen->multiPlayerPort().trim();
    portString = portString.empty() ? toString(m_root->configuration()->get("gameServerPort").toUInt()) : portString;

    auto port = maybeLexicalCast<uint16_t>(portString);
    if (!port) {
      setError(strf("invalid port: {}", portString));
      return;
    }

    auto address = HostAddressWithPort::lookup(addressString, *port);
    if (address.isLeft()) {
      setError(address.left());
      return;
    }

    m_pendingMultiPlayerConnection = PendingMultiPlayerConnection{
        address.right(),
        m_titleScreen->multiPlayerAccount(),
        m_titleScreen->multiPlayerPassword(),
        forceLegacyConnection};

    auto configuration = m_root->configuration();
    configuration->setPath("title.multiPlayerAddress", m_titleScreen->multiPlayerAddress());
    configuration->setPath("title.multiPlayerPort", m_titleScreen->multiPlayerPort());
    configuration->setPath("title.multiPlayerAccount", m_titleScreen->multiPlayerAccount());

    state->displayAddress = toString(address.right());
  } else {
    state->displayAddress = "P2P Host";
  }

  // Respect '@' forced-legacy retail mode: send zero xSB-specific pre-connect probes.
  if (m_pendingMultiPlayerConnection && m_pendingMultiPlayerConnection->forceLegacyConnection) {
    Logger::info("ClientApplication: Forced legacy retail connection to '{}'; skipping mod list probe",
        state->displayAddress);
    m_serverPrepareState = std::move(state);
    finishMultiPlayerPrepare();
    return;
  }

  auto pendingCopy = *m_pendingMultiPlayerConnection;
  unsigned probeTimeoutMs = 5000;
#ifdef __MINGW32__
  P2PNetworkingServicePtr p2pService = nullptr;
#else
  P2PNetworkingServicePtr p2pService = appController()->p2pNetworkingService();
#endif

  state->phase = ServerPrepareState::Phase::Probing;
  state->probeThread = Thread::invoke("ClientApplication::probeServerMods", [pendingCopy, probeTimeoutMs, p2pService]() -> ServerModProbeResult {
    ServerModProbeResult res;
    try {
      PacketSocketUPtr socket;
      if (auto address = pendingCopy.server.ptr<HostAddressWithPort>()) {
        socket = TcpPacketSocket::open(TcpSocket::connectTo(*address, probeTimeoutMs));
      } else if (auto peerId = pendingCopy.server.ptr<P2PNetworkingPeerId>()) {
        if (!p2pService) {
          res.error = String("No P2P networking service available");
          return res;
        }
        auto peerRes = p2pService->connectToPeer(*peerId);
        if (peerRes.isLeft()) {
          res.error = String(strf("Cannot join peer: {}", peerRes.left()));
          return res;
        }
        socket = P2PPacketSocket::open(std::move(peerRes.right()));
      }
      if (!socket) {
        res.error = String("Unable to open server probe socket");
        return res;
      }
      return ServerModSync::probeServerModList(UniverseConnection(std::move(socket)), probeTimeoutMs);
    } catch (std::exception const& e) {
      res.error = String(strf("Join failed! Error connecting to server: {}", e.what()));
      return res;
    }
  });

  m_serverPrepareState = std::move(state);
}

void ClientApplication::updateMultiPlayerPrepare() {
  if (!m_serverPrepareState)
    return;

  auto state = m_serverPrepareState;

  if (state->phase == ServerPrepareState::Phase::Probing) {
    if (state->probeThread.isRunning())
      return;

    ServerModProbeResult probe = state->probeThread.finish();
    if (!probe.supported) {
      if (probe.error && probe.error->beginsWith("Join failed!")) {
        m_serverPrepareState.reset();
        setError(*probe.error);
        return;
      }
      Logger::info("ClientApplication: Server '{}' does not stream a mod list (vanilla/legacy); continuing to character selection",
          state->displayAddress);
      finishMultiPlayerPrepare();
      return;
    }

    state->serverModList = std::move(probe.modList);

    // If the server only advertised a Steam Workshop collection ID, expand its items.
    if (state->serverModList.mods.empty() && !state->serverModList.workshopCollectionId.empty()) {
      auto colItems = SteamWorkshopClient::fetchCollectionItems(state->serverModList.workshopCollectionId);
      if (colItems.isRight()) {
        for (auto const& wid : colItems.right()) {
          ServerModEntry entry;
          entry.workshopId = wid;
          entry.modId = strf("steam:{}", wid);
          entry.name = strf("Workshop Mod {}", wid);
          entry.required = true;
          state->serverModList.mods.append(std::move(entry));
        }
      }
    }

    auto allMods = m_modProfileManager->discoverMods(
        m_root->configuredAssetDirectories(), m_root->modDirectories(), m_root->disabledAssetSources());

    StringList searchRoots = m_root->configuredAssetDirectories();
    searchRoots.appendAll(m_root->modDirectories());
    auto steamWorkshopDirectory = m_root->configuration()->get("steamWorkshopDirectory");
    if (steamWorkshopDirectory.isType(Json::Type::String)) {
      auto customWs = steamWorkshopDirectory.toString();
      if (!customWs.empty())
        searchRoots.append(customWs);
    }

    auto ugcService = appController()->userGeneratedContentService();
    state->syncPlan = ServerModSync::planSync(
        state->serverModList,
        state->displayAddress,
        allMods,
        *m_modProfileManager,
        m_root->configuration(),
        searchRoots,
        ugcService ? [&](String const& id) { return ugcService->contentDownloadDirectory(id); }
                   : std::function<Maybe<String>(String const&)>{});

    auto proceedWithSync = [this, state]() {
      auto ugc = appController()->userGeneratedContentService();
      if (ugc && !state->syncPlan.missingWorkshopMods.empty()) {
        state->pendingWorkshopDownloads.clear();
        for (auto const& missing : state->syncPlan.missingWorkshopMods) {
          ugc->subscribeContent(missing.workshopId);
          ugc->requestContentDownload(missing.workshopId, true);
          state->pendingWorkshopDownloads.append(missing.workshopId);
        }
        state->downloadStartTime = Time::monotonicTime();
        state->phase = ServerPrepareState::Phase::DownloadingWorkshopMods;
        Logger::info("ClientApplication: Triggered Steam Workshop download for {} missing server mod(s)",
            state->pendingWorkshopDownloads.size());
      } else {
        state->applyDelayUpdates = 2;
        state->phase = ServerPrepareState::Phase::ApplyingMods;
      }
    };

    if (state->syncPlan.requiresSecurityWarning) {
      state->phase = ServerPrepareState::Phase::AwaitingSecurityWarning;
      m_titleScreen->displayServerModWarning(
          state->syncPlan.securityWarningMessage,
          [this, state, proceedWithSync]() {
            if (m_serverPrepareState != state)
              return;
            ServerModSync::markServerTrusted(
                m_root->configuration(), state->syncPlan.serverKey, state->serverModList.serverName);
            proceedWithSync();
          },
          [this, state]() {
            if (m_serverPrepareState != state)
              return;
            bool skipConn = state->skipConnectionScreen;
            m_serverPrepareState.reset();
            if (skipConn)
              m_titleScreen->resetState();
            else
              m_titleScreen->goToMultiPlayerConnect();
          });
    } else {
      proceedWithSync();
    }
    return;
  }

  if (state->phase == ServerPrepareState::Phase::DownloadingWorkshopMods) {
    auto ugc = appController()->userGeneratedContentService();
    bool allReady = true;
    size_t installed = 0;
    if (ugc) {
      for (auto const& wid : state->pendingWorkshopDownloads) {
        if (ugc->isContentInstalled(wid))
          ++installed;
        else
          allReady = false;
      }
    }
    state->installedDownloads = installed;

    bool timedOut = (Time::monotonicTime() - state->downloadStartTime) > 60.0;
    if (allReady || timedOut) {
      if (ugc) {
        for (auto const& wid : state->pendingWorkshopDownloads) {
          if (auto dir = ugc->contentDownloadDirectory(wid)) {
            if (!state->syncPlan.resolvedWorkshopDirsToMount.contains(*dir))
              state->syncPlan.resolvedWorkshopDirsToMount.append(*dir);
          }
        }
      }
      if (timedOut && !allReady)
        Logger::warn("ClientApplication: Timed out waiting for some Steam Workshop downloads; proceeding with available mods");

      state->applyDelayUpdates = 2;
      state->phase = ServerPrepareState::Phase::ApplyingMods;
    }
    return;
  }

  if (state->phase == ServerPrepareState::Phase::ApplyingMods) {
    // Applying the plan reloads mods on this thread, which freezes the window while it runs.
    if (state->applyDelayUpdates > 0) {
      --state->applyDelayUpdates;
      return;
    }
    applyServerModSyncPlan(state->syncPlan, state->serverModList);
    finishMultiPlayerPrepare();
  }
}

Maybe<String> ClientApplication::multiPlayerPrepareStatus() const {
  if (!m_serverPrepareState)
    return {};

  auto const& state = *m_serverPrepareState;
  switch (state.phase) {
    case ServerPrepareState::Phase::Probing:
      return Localization::getString("serverModSync.statusChecking", "Checking mods...");
    case ServerPrepareState::Phase::DownloadingWorkshopMods:
      return Localization::format("serverModSync.statusDownloading", "Mods <done>/<total>...",
          {{"done", toString(state.installedDownloads)}, {"total", toString(state.pendingWorkshopDownloads.size())}});
    case ServerPrepareState::Phase::ApplyingMods:
      return Localization::getString("serverModSync.statusApplying", "Loading mods...");
    default:
      // The trust warning dialogue is up and speaks for itself.
      return {};
  }
}

void ClientApplication::applyServerModSyncPlan(ServerModSyncPlan const& plan, ServerModList const& serverList) {
  // 1. Mount any newly resolved/downloaded Workshop directories and granularly hotload only the delta.
  StringList nextModDirs = m_root->modDirectories();
  for (auto const& dir : plan.resolvedWorkshopDirsToMount) {
    if (!nextModDirs.contains(dir) && !m_root->configuredAssetDirectories().contains(dir))
      nextModDirs.append(dir);
  }

  if (!serverList.mods.empty()) {
    auto allMods = m_modProfileManager->discoverMods(
        m_root->configuredAssetDirectories(), nextModDirs, m_root->disabledAssetSources());
    StringSet disabledPaths = ModProfileManager::computeDisabledPathsForModIds(allMods, plan.targetEnabledModIds);
    m_root->reloadModsGranular(nextModDirs, disabledPaths);
  }

  // 2. Match & swap BOTH player and universe save directories for ALL non-local mods
  //    BEFORE navigating to the "Choose a character" screen.
  m_modProfileManager->recordCombinationLabel(
      plan.targetSaveDirectories.combinationKey,
      strf("Server: {}", serverList.serverName),
      plan.nonLocalModIdsForSave);
  m_modProfileManager->save();

  switchSaveProfile(plan.targetSaveDirectories);
}

void ClientApplication::finishMultiPlayerPrepare() {
  bool skipConn = m_serverPrepareState ? m_serverPrepareState->skipConnectionScreen : false;
  m_serverPrepareState.reset();
  m_titleScreen->goToMultiPlayerSelectCharacter(skipConn);
}

void ClientApplication::cancelMultiPlayerPrepare() {
  if (!m_serverPrepareState)
    return;
  if (m_serverPrepareState->probeThread.isRunning())
    m_serverPrepareState->probeThread.finish();
  m_serverPrepareState.reset();
}

} // namespace Star
