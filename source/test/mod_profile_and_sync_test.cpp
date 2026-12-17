#include "StarConfiguration.hpp"
#include "StarDirectoryAssetSource.hpp"
#include "StarFile.hpp"
#include "StarModDirectoryWatcher.hpp"
#include "StarModProfileManager.hpp"
#include "StarNetPacketSocket.hpp"
#include "StarNetPackets.hpp"
#include "StarPackedAssetSource.hpp"
#include "StarPlayerStorage.hpp"
#include "StarRoot.hpp"
#include "StarServerModSync.hpp"
#include "StarSteamWorkshopClient.hpp"
#include "StarThread.hpp"
#include "StarUniverseConnection.hpp"
#include "StarVersion.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

class TempStorageGuard {
public:
  TempStorageGuard() {
    path = File::temporaryFileName();
    File::makeDirectoryRecursive(path);
  }
  ~TempStorageGuard() {
    try {
      File::removeDirectoryRecursive(path);
    } catch (...) {
    }
  }
  String sub(String const& rel) const {
    return File::relativeTo(path, rel);
  }
  String writeFile(String const& rel, String const& content) const {
    String full = sub(rel);
    File::makeDirectoryRecursive(File::dirName(full));
    File::writeFile(content, full);
    return full;
  }

  String path;
};

} // namespace

TEST(SteamWorkshopClientTest, ParsesIdsUrlsPathsAndApiJson) {
  EXPECT_EQ(SteamWorkshopClient::parseWorkshopId("1543219534"), Maybe<String>("1543219534"));
  EXPECT_EQ(
      SteamWorkshopClient::parseWorkshopId("https://steamcommunity.com/sharedfiles/filedetails/?id=3242163103&searchtext=starbound"),
      Maybe<String>("3242163103"));
  EXPECT_FALSE(SteamWorkshopClient::parseWorkshopId("not-a-workshop-id").isValid());

  EXPECT_EQ(
      SteamWorkshopClient::extractWorkshopIdFromPath("/home/user/.local/share/Steam/steamapps/workshop/content/211820/1543219534/contents.pak"),
      Maybe<String>("1543219534"));
  EXPECT_EQ(
      SteamWorkshopClient::extractWorkshopIdFromPath("/game/dist/workshop_mods/042_862287085/contents.pak"),
      Maybe<String>("862287085"));

  JsonObject metaWithId{{"steamContentId", "2781180334"}};
  EXPECT_EQ(SteamWorkshopClient::detectWorkshopId("/mods/custom.pak", metaWithId), Maybe<String>("2781180334"));

  // Collection JSON response parsing.
  Json collectionResp = Json::parseJson(R"({
    "response": {
      "result": 1,
      "collectiondetails": [{
        "publishedfileid": "999999999",
        "result": 1,
        "children": [
          {"publishedfileid": "1543219534", "sortorder": 0},
          {"publishedfileid": "3242163103", "sortorder": 1},
          {"publishedfileid": "1543219534", "sortorder": 2}
        ]
      }]
    }
  })");
  auto parsedChildren = SteamWorkshopClient::parseCollectionDetailsJson(collectionResp);
  ASSERT_TRUE(parsedChildren.isRight());
  EXPECT_EQ(parsedChildren.right(), (StringList{"1543219534", "3242163103"}));

  // Published file details JSON response parsing.
  Json detailsResp = Json::parseJson(R"({
    "response": {
      "publishedfiledetails": [{
        "publishedfileid": "1543219534",
        "result": 1,
        "title": "Cool Gameplay Mod",
        "description": "Adds cool stuff",
        "file_size": "4096"
      }]
    }
  })");
  auto details = SteamWorkshopClient::parsePublishedFileDetailsJson(detailsResp);
  ASSERT_TRUE(details.contains("1543219534"));
  EXPECT_EQ(details["1543219534"].title, "Cool Gameplay Mod");
  EXPECT_EQ(details["1543219534"].fileSizeBytes, 4096u);

  // Local workshop mirror discovery.
  TempStorageGuard tmp;
  String mirrorMod = tmp.sub("workshop_mods/007_3486708429");
  File::makeDirectoryRecursive(mirrorMod);
  auto found = SteamWorkshopClient::findLocalWorkshopDirectory("3486708429", {tmp.sub("workshop_mods")});
  ASSERT_TRUE(found.isValid());
  EXPECT_EQ(*found, mirrorMod);
}

TEST(ModProfileManagerTest, LocalVsNonLocalClassificationAndSaveIsolation) {
  TempStorageGuard tmp;
  String storageDir = tmp.sub("storage");
  File::makeDirectoryRecursive(File::relativeTo(storageDir, "player"));
  File::makeDirectoryRecursive(File::relativeTo(storageDir, "universe"));

  // Shader-only mod -> auto-detected as local-only.
  String shaderMod = tmp.sub("mods/shader_mod");
  tmp.writeFile("mods/shader_mod/_metadata", R"({"name": "shader_mod"})");
  tmp.writeFile("mods/shader_mod/rendering/effects/glow.frag", "// glsl");
  tmp.writeFile("mods/shader_mod/client.config.patch", "[]");

  // Gameplay mod -> non-local.
  String weaponMod = tmp.sub("mods/weapon_mod");
  tmp.writeFile("mods/weapon_mod/_metadata", R"({"name": "weapon_mod", "steamContentId": "1543219534"})");
  tmp.writeFile("mods/weapon_mod/items/cool.activeitem", "{}");

  // Explicit clientSide metadata mod -> local-only.
  String qolMod = tmp.sub("mods/qol_mod");
  tmp.writeFile("mods/qol_mod/_metadata", R"({"name": "qol_mod", "clientSide": true})");
  tmp.writeFile("mods/qol_mod/scripts/helper.lua", "-- lua");

  EXPECT_TRUE(ModProfileManager::isModLocalOnlyByMetadataOrAssets(shaderMod, {{"name", "shader_mod"}}));
  EXPECT_FALSE(ModProfileManager::isModLocalOnlyByMetadataOrAssets(weaponMod, {{"name", "weapon_mod"}}));
  EXPECT_TRUE(ModProfileManager::isModLocalOnlyByMetadataOrAssets(qolMod, {{"name", "qol_mod"}, {"clientSide", true}}));

  // Combination key is deterministic, order-independent, and "vanilla" when empty.
  EXPECT_EQ(ModProfileManager::computeModCombinationKey({}), "vanilla");
  String keyAB = ModProfileManager::computeModCombinationKey({"steam:1543219534", "mod:alpha"});
  String keyBA = ModProfileManager::computeModCombinationKey({"mod:alpha", "steam:1543219534", "steam:1543219534"});
  EXPECT_EQ(keyAB, keyBA);
  EXPECT_TRUE(keyAB.beginsWith("combo_"));

  ModProfileManager mgr(storageDir);
  auto mods = mgr.discoverMods({tmp.sub("mods")}, {}, {});
  ASSERT_EQ(mods.size(), 3u);

  // Only weapon_mod should appear in active non-local mod IDs.
  StringList nonLocal = ModProfileManager::extractActiveNonLocalModIds(mods);
  EXPECT_EQ(nonLocal, (StringList{"steam:1543219534"}));

  // Binding initial combination preserves legacy storage/player and storage/universe.
  mgr.bindInitialLegacyCombination(nonLocal);
  SaveDirectories legacyDirs = mgr.resolveSaveDirectories(nonLocal);
  EXPECT_TRUE(legacyDirs.usesLegacyRoot);
  EXPECT_EQ(legacyDirs.playerDirectory, File::relativeTo(storageDir, "player"));
  EXPECT_EQ(legacyDirs.universeDirectory, File::relativeTo(storageDir, "universe"));

  // Switching to a different non-local mod combination isolates both player & universe saves!
  SaveDirectories otherDirs = mgr.resolveSaveDirectories({"steam:1543219534", "steam:3242163103"});
  EXPECT_FALSE(otherDirs.usesLegacyRoot);
  EXPECT_TRUE(otherDirs.playerDirectory.contains("profiles"));
  EXPECT_TRUE(otherDirs.universeDirectory.contains("profiles"));
  EXPECT_NE(otherDirs.playerDirectory, legacyDirs.playerDirectory);
  EXPECT_NE(otherDirs.universeDirectory, legacyDirs.universeDirectory);

  // Profile persistence round-trip.
  ModProfile pack;
  pack.id = "pack-1";
  pack.name = "Multiplayer Pack";
  pack.enabledModIds = {"steam:1543219534", "steam:3242163103"};
  pack.steamCollectionId = String("998877665");
  mgr.upsertProfile(pack);
  mgr.setActiveProfileId("pack-1");
  mgr.save();

  ModProfileManager reloaded(storageDir);
  ASSERT_TRUE(reloaded.profileById("pack-1").isValid());
  EXPECT_EQ(reloaded.profileById("pack-1")->name, "Multiplayer Pack");
  EXPECT_EQ(reloaded.profileById("pack-1")->steamCollectionId, Maybe<String>("998877665"));
  EXPECT_EQ(reloaded.activeProfileId(), "pack-1");
}

TEST(ModProfileManagerTest, DuplicateProfileCopiesSaveFilesIntoIndependentSlot) {
  TempStorageGuard tmp;
  String storageDir = tmp.sub("storage");

  ModProfileManager mgr(storageDir);
  ModProfile src;
  src.id = "main-id";
  src.name = "Main Save";
  src.enabledModIds = {"steam:1543219534", "mod:shader"};
  src.localOnlyModIds = {"mod:shader"};
  src.customSaveSlot = String("main_save");
  mgr.upsertProfile(src);
  mgr.setActiveProfileId(src.id);
  mgr.save();

  SaveDirectories srcDirs = mgr.resolveProfileSaveDirectories(src);
  File::makeDirectoryRecursive(srcDirs.playerDirectory);
  File::makeDirectoryRecursive(srcDirs.universeDirectory);
  File::writeFile(String("player-binary-v1"), File::relativeTo(srcDirs.playerDirectory, "hero.player"));
  File::makeDirectoryRecursive(File::relativeTo(srcDirs.playerDirectory, "nested"));
  File::writeFile(String("nested-meta"), File::relativeTo(srcDirs.playerDirectory, "nested/info.json"));
  File::writeFile(String("world-data-v1"), File::relativeTo(srcDirs.universeDirectory, "alpha_0_0.world"));
  File::writeFile(String("transient-lock"), File::relativeTo(srcDirs.universeDirectory, "universe.lock"));

  // 1. Default duplicate (same textbox name -> appends "(Copy)") copies player & universe, skips .lock.
  auto dup1 = mgr.duplicateProfile(src.id, src.name);
  EXPECT_EQ(dup1.profile.name, "Main Save (Copy)");
  EXPECT_NE(dup1.profile.id, src.id);
  ASSERT_TRUE(dup1.profile.customSaveSlot.isValid());
  EXPECT_NE(dup1.saveDirectories.playerDirectory, srcDirs.playerDirectory);
  EXPECT_NE(dup1.saveDirectories.universeDirectory, srcDirs.universeDirectory);
  EXPECT_EQ(dup1.copiedFiles, 3u);
  EXPECT_EQ(File::readFileString(File::relativeTo(dup1.saveDirectories.playerDirectory, "hero.player")), "player-binary-v1");
  EXPECT_EQ(File::readFileString(File::relativeTo(dup1.saveDirectories.playerDirectory, "nested/info.json")), "nested-meta");
  EXPECT_EQ(File::readFileString(File::relativeTo(dup1.saveDirectories.universeDirectory, "alpha_0_0.world")), "world-data-v1");
  EXPECT_FALSE(File::exists(File::relativeTo(dup1.saveDirectories.universeDirectory, "universe.lock")));

  // Modifying duplicated save does NOT affect the original save.
  File::writeFile(String("player-mutated"), File::relativeTo(dup1.saveDirectories.playerDirectory, "hero.player"));
  EXPECT_EQ(File::readFileString(File::relativeTo(srcDirs.playerDirectory, "hero.player")), "player-binary-v1");

  // 2. Second duplicate avoids both name and save-slot collisions.
  auto dup2 = mgr.duplicateProfile(src.id);
  EXPECT_EQ(dup2.profile.name, "Main Save (Copy 2)");
  EXPECT_NE(dup2.saveDirectories.combinationKey, dup1.saveDirectories.combinationKey);
  EXPECT_EQ(File::readFileString(File::relativeTo(dup2.saveDirectories.playerDirectory, "hero.player")), "player-binary-v1");

  // 3. Explicit custom name is honored.
  auto dupCustom = mgr.duplicateProfile(src.id, String("Experimental Branch"));
  EXPECT_EQ(dupCustom.profile.name, "Experimental Branch");
  EXPECT_EQ(dupCustom.copiedFiles, 3u);

  // 4. In-place rename preserves ID, mod list, and customSaveSlot (never creates a duplicate or drops slot).
  size_t countBeforeRename = mgr.profiles().size();
  auto renamed = mgr.renameProfile(dupCustom.profile.id, "Experimental Renamed");
  EXPECT_EQ(mgr.profiles().size(), countBeforeRename);
  EXPECT_EQ(renamed.id, dupCustom.profile.id);
  EXPECT_EQ(renamed.name, "Experimental Renamed");
  EXPECT_EQ(renamed.customSaveSlot, dupCustom.profile.customSaveSlot);
  EXPECT_EQ(renamed.enabledModIds, dupCustom.profile.enabledModIds);
  EXPECT_THROW(mgr.renameProfile(dupCustom.profile.id, src.name), StarException);

  // Reloading from disk preserves all duplicated & renamed profiles and distinct slots.
  ModProfileManager reloaded(storageDir);
  ASSERT_TRUE(reloaded.profileByName("Main Save (Copy)").isValid());
  ASSERT_TRUE(reloaded.profileByName("Main Save (Copy 2)").isValid());
  ASSERT_TRUE(reloaded.profileByName("Experimental Renamed").isValid());
  EXPECT_FALSE(reloaded.profileByName("Experimental Branch").isValid());
  EXPECT_EQ(reloaded.resolveProfileSaveDirectories(*reloaded.profileByName("Experimental Renamed")).playerDirectory,
      dupCustom.saveDirectories.playerDirectory);

  // Refuses cleanly when save isolation is disabled.
  mgr.setSaveIsolationEnabled(false);
  EXPECT_THROW(mgr.duplicateProfile(src.id), StarException);
}

TEST(ModProfileManagerTest, UpdateActiveSaveModListKeepsCurrentSaveDirectory) {
  TempStorageGuard tmp;
  String storageDir = tmp.sub("storage");
  File::makeDirectoryRecursive(File::relativeTo(storageDir, "player"));
  File::makeDirectoryRecursive(File::relativeTo(storageDir, "universe"));

  ModProfileManager mgr(storageDir);
  mgr.bindInitialLegacyCombination({"mod:initial"});

  // Case 1: Active profile with explicit customSaveSlot keeps its slot when mods are enabled/disabled.
  ModProfile custom;
  custom.id = "custom-id";
  custom.name = "My Playthrough";
  custom.enabledModIds = {"mod:alpha"};
  custom.customSaveSlot = String("my_playthrough");
  mgr.upsertProfile(custom);
  mgr.setActiveProfileId(custom.id);
  SaveDirectories beforeCustom = mgr.resolveActiveSaveDirectories({"mod:alpha"});

  auto [updatedCustom, afterCustom] = mgr.updateActiveSaveModList(
      {"mod:alpha", "mod:beta", "mod:shader"}, {"mod:shader"}, {"mod:alpha", "mod:beta"}, beforeCustom);
  EXPECT_EQ(updatedCustom.id, "custom-id");
  EXPECT_EQ(updatedCustom.enabledModIds, (StringList{"mod:alpha", "mod:beta", "mod:shader"}));
  EXPECT_EQ(afterCustom.playerDirectory, beforeCustom.playerDirectory);
  EXPECT_EQ(afterCustom.universeDirectory, beforeCustom.universeDirectory);

  // Case 2: Active profile WITHOUT customSaveSlot (auto combo_<hash> directory) gets pinned via @dir:<key>
  // so adding/removing mods stays on the exact same save directory instead of isolating into a new empty one.
  ModProfile combo;
  combo.id = "combo-id";
  combo.name = "Combo Save";
  combo.enabledModIds = {"mod:one"};
  mgr.upsertProfile(combo);
  mgr.setActiveProfileId(combo.id);
  SaveDirectories beforeCombo = mgr.resolveActiveSaveDirectories({"mod:one"});
  ASSERT_FALSE(beforeCombo.usesLegacyRoot);

  auto [updatedCombo, afterCombo] = mgr.updateActiveSaveModList(
      {"mod:one", "mod:two"}, {}, {"mod:one", "mod:two"}, beforeCombo);
  EXPECT_EQ(updatedCombo.id, "combo-id");
  ASSERT_TRUE(updatedCombo.customSaveSlot.isValid());
  EXPECT_TRUE(updatedCombo.customSaveSlot->beginsWith("@dir:"));
  EXPECT_EQ(afterCombo.playerDirectory, beforeCombo.playerDirectory);
  EXPECT_EQ(afterCombo.universeDirectory, beforeCombo.universeDirectory);

  // Case 3: No active profile, currently on legacy storage root -> auto-creates a pinned @legacy profile
  // and keeps using storage/player + storage/universe even after changing non-local mods.
  mgr.setActiveProfileId("");
  SaveDirectories beforeLegacy = mgr.resolveActiveSaveDirectories({"mod:initial"});
  ASSERT_TRUE(beforeLegacy.usesLegacyRoot);

  auto [createdLegacy, afterLegacy] = mgr.updateActiveSaveModList(
      {"mod:initial", "mod:brand_new"}, {}, {"mod:initial", "mod:brand_new"}, beforeLegacy);
  EXPECT_EQ(createdLegacy.name, "Default Save");
  EXPECT_EQ(createdLegacy.customSaveSlot, Maybe<String>("@legacy"));
  EXPECT_TRUE(afterLegacy.usesLegacyRoot);
  EXPECT_EQ(afterLegacy.playerDirectory, beforeLegacy.playerDirectory);
  EXPECT_EQ(afterLegacy.universeDirectory, beforeLegacy.universeDirectory);

  // Persists cleanly across reload.
  mgr.save();
  ModProfileManager reloaded(storageDir);
  EXPECT_EQ(reloaded.activeProfileId(), createdLegacy.id);
  EXPECT_EQ(reloaded.resolveActiveSaveDirectories({"mod:initial", "mod:brand_new"}).playerDirectory,
      beforeLegacy.playerDirectory);
  ASSERT_TRUE(reloaded.profileById("combo-id").isValid());
  EXPECT_EQ(reloaded.resolveProfileSaveDirectories(*reloaded.profileById("combo-id")).playerDirectory,
      beforeCombo.playerDirectory);
}

TEST(ServerModSyncTest, ProbeLoopbackNewServerAndVanillaFallback) {
  // 1. New xSB server streaming a Workshop mod list over LocalPacketSocket pair.
  {
    auto sockets = LocalPacketSocket::openPair();
    UniverseConnection clientConn(std::move(sockets.first));
    UniverseConnection serverConn(std::move(sockets.second));

    Uuid serverUuid;
    ServerModList advertised;
    advertised.serverName = "Modded Test Server";
    advertised.serverUuid = serverUuid;
    advertised.workshopCollectionId = "555666777";
    advertised.requireMods = true;
    advertised.mods.append(ServerModEntry{"steam:1543219534", "1543219534", "Cool Mod", "1.2", false, true});
    advertised.mods.append(ServerModEntry{"steam:3242163103", "3242163103", "Extra Planets", "2.0", false, true});

    auto serverThread = Thread::invoke("TestServerProbe", [&]() {
      serverConn.receiveAny(3000);
      auto req = as<ProtocolRequestPacket>(serverConn.pullSingle());
      ASSERT_NE(req, nullptr);
      EXPECT_EQ(req->requestProtocolVersion, xSbModListQueryProtocolVersion);

      auto resp = make_shared<ProtocolResponsePacket>(true);
      resp->setCompressionMode(PacketCompressionMode::Disabled);
      serverConn.pushSingle(resp);
      serverConn.pushSingle(make_shared<ServerModListPacket>(advertised));
      serverConn.sendAll(3000);
    });

    ServerModProbeResult probe = ServerModSync::probeServerModList(std::move(clientConn), 3000);
    serverThread.finish();

    ASSERT_TRUE(probe.supported);
    EXPECT_FALSE(probe.error.isValid());
    EXPECT_EQ(probe.modList.serverName, "Modded Test Server");
    EXPECT_EQ(probe.modList.serverUuid, serverUuid);
    EXPECT_EQ(probe.modList.workshopCollectionId, "555666777");
    ASSERT_EQ(probe.modList.mods.size(), 2u);
    EXPECT_EQ(probe.modList.mods[0].workshopId, "1543219534");
    EXPECT_EQ(probe.modList.mods[1].name, "Extra Planets");
  }

  // 2. Vanilla 1.4.4 / older server rejects protocol 749 with allowed=false -> graceful fallback.
  {
    auto sockets = LocalPacketSocket::openPair();
    UniverseConnection clientConn(std::move(sockets.first));
    UniverseConnection serverConn(std::move(sockets.second));

    auto serverThread = Thread::invoke("TestVanillaProbe", [&]() {
      serverConn.receiveAny(3000);
      auto req = as<ProtocolRequestPacket>(serverConn.pullSingle());
      ASSERT_NE(req, nullptr);
      EXPECT_NE(req->requestProtocolVersion, StarProtocolVersion);
      serverConn.pushSingle(make_shared<ProtocolResponsePacket>(false));
      serverConn.sendAll(3000);
    });

    ServerModProbeResult probe = ServerModSync::probeServerModList(std::move(clientConn), 3000);
    serverThread.finish();

    EXPECT_FALSE(probe.supported);
    EXPECT_FALSE(probe.error.isValid());
  }
}

TEST(ServerModSyncTest, SecurityWarningForUnknownServerAndNonLocalSaveSwap) {
  TempStorageGuard tmp;
  String storageDir = tmp.sub("storage");
  ModProfileManager profileMgr(storageDir);
  auto config = make_shared<Configuration>(JsonObject{}, JsonObject{{"trustedModServers", JsonObject{}}});

  // Local client has: 1 enabled local-only shader mod + 1 installed gameplay mod.
  ModEntry localShader;
  localShader.id = "mod:my_shaders";
  localShader.sourcePath = "/mods/my_shaders";
  localShader.enabled = true;
  localShader.isLocalOnly = true;

  ModEntry localModA;
  localModA.id = "steam:1543219534";
  localModA.workshopId = String("1543219534");
  localModA.sourcePath = "/workshop/1543219534";
  localModA.enabled = true;
  localModA.isLocalOnly = false;

  ServerModList serverList;
  serverList.serverName = "Unknown Community Server";
  serverList.serverUuid = Uuid();
  serverList.mods.append(ServerModEntry{"steam:1543219534", "1543219534", "Mod A", "1.0", false, true});
  serverList.mods.append(ServerModEntry{"steam:9876543210", "9876543210", "Server Exclusive Mod", "1.0", false, true});

  // Unknown server must trigger the security warning and identify missing Workshop mod.
  ServerModSyncPlan plan = ServerModSync::planSync(
      serverList, "play.example.com:21025", {localShader, localModA}, profileMgr, config, {});

  EXPECT_FALSE(plan.serverIsTrusted);
  EXPECT_TRUE(plan.requiresSecurityWarning);
  // The dialogue supplies its own title and no longer lists individual mods (58925d2).
  EXPECT_TRUE(plan.securityWarningMessage.contains("Unknown Community Server"));
  EXPECT_TRUE(plan.securityWarningMessage.contains("play.example.com:21025"));
  ASSERT_EQ(plan.missingWorkshopMods.size(), 1u);
  EXPECT_EQ(plan.missingWorkshopMods[0].workshopId, "9876543210");

  // Local-only shader mod stays enabled, but is EXCLUDED from the non-local save key!
  EXPECT_TRUE(plan.targetEnabledModIds.contains("mod:my_shaders"));
  EXPECT_TRUE(plan.targetEnabledModIds.contains("steam:1543219534"));
  EXPECT_TRUE(plan.targetEnabledModIds.contains("steam:9876543210"));
  EXPECT_FALSE(plan.nonLocalModIdsForSave.contains("mod:my_shaders"));
  EXPECT_EQ(plan.nonLocalModIdsForSave.size(), 2u);
  EXPECT_EQ(
      plan.targetSaveDirectories.combinationKey,
      ModProfileManager::computeModCombinationKey({"steam:1543219534", "steam:9876543210"}));

  // Once user clicks "Trust & Sync", server is trusted and warning won't nag next time.
  ServerModSync::markServerTrusted(config, plan.serverKey, serverList.serverName);
  ServerModSyncPlan trustedPlan = ServerModSync::planSync(
      serverList, "play.example.com:21025", {localShader, localModA}, profileMgr, config, {});
  EXPECT_TRUE(trustedPlan.serverIsTrusted);
  EXPECT_FALSE(trustedPlan.requiresSecurityWarning);
}

TEST(RootAndSaveSwapIntegrationTest, GranularReloadAndPlayerStorageDirectorySwitch) {
  TempStorageGuard tmp;

  // Minimal synthetic base + xSBassets matching current engine asset version.
  String assetsDir = tmp.sub("assets");
  String modsDir = tmp.sub("mods");
  String storageDir = tmp.sub("storage");
  File::makeDirectoryRecursive(modsDir);
  File::makeDirectoryRecursive(storageDir);

  tmp.writeFile("assets/base/_metadata", R"({"name": "base", "priority": -9999})");
  tmp.writeFile("assets/base/emotes.config", R"({"emoteBindings": {}})");
  tmp.writeFile("assets/base/codex.config", R"({"defaultItemConfig": {}})");
  tmp.writeFile("assets/base/test_data.json", R"({"value": "vanilla"})");
  tmp.writeFile("assets/xsb/_metadata",
      strf(R"({{"name": "xSBassets", "version": "{}", "priority": -9998}})", xSbAssetVersionString));

  // Mod 1: shader-only (client-side) mod -> must reset 0 Root game databases.
  String shaderModPath = tmp.sub("mods/shader_only");
  tmp.writeFile("mods/shader_only/_metadata", R"({"name": "shader_only", "priority": 0})");
  tmp.writeFile("mods/shader_only/rendering/effects/test.frag", "// shader");

  // Mod 2: gameplay mod patching /emotes.config -> must reset EmoteProcessor only.
  String gameplayModPath = tmp.sub("mods/gameplay_mod");
  tmp.writeFile("mods/gameplay_mod/_metadata", R"({"name": "gameplay_mod", "priority": 1})");
  tmp.writeFile("mods/gameplay_mod/test_data.json", R"({"value": "modded"})");
  tmp.writeFile("mods/gameplay_mod/emotes.config.patch", R"([{"op": "add", "path": "/extra", "value": true}])");

  Root::Settings settings;
  settings.assetsSettings.assetTimeToLive = 60.0f;
  settings.assetsSettings.audioDecompressLimit = 4.0f;
  settings.assetsSettings.workerPoolSize = 1;
  settings.assetsSettings.luaGcPause = 100.0f;
  settings.assetsSettings.luaGcStepMultiplier = 100.0f;
  settings.assetDirectories = {assetsDir};
  settings.defaultConfiguration = JsonObject{
      {"clearPlayerFiles", false},
      {"clearUniverseFiles", false},
      {"streamWorkshopMods", true},
      {"serverName", "Integration Test Server"},
      {"serverWorkshopMods", JsonArray{"1543219534"}},
      {"serverWorkshopCollection", "777888999"},
  };
  settings.storageDirectory = storageDir;
  settings.logFileBackups = 0;
  settings.logLevel = LogLevel::Error;
  settings.quiet = true;
  settings.maxModDataSize = 1024 * 1024;

  Root root(settings);

  // Warm assets and two databases (EmoteProcessor + CodexDatabase).
  auto assets = root.assets();
  auto codexBefore = root.codexDatabase();
  auto emoteBefore = root.emoteProcessor();
  EXPECT_EQ(assets->json("/test_data.json").getString("value"), "vanilla");

  // 1. Dynamically add modsDir with gameplay_mod disabled (only shader_only added).
  auto resShader = root.reloadModsGranular({modsDir}, {gameplayModPath});
  EXPECT_EQ(resShader.assetDelta.addedSources, StringList{shaderModPath});
  EXPECT_EQ(resShader.resetDatabaseCount, 0u);
  EXPECT_TRUE(resShader.triggeredReloadListeners);
  // Both databases stay warm and identical pointer!
  EXPECT_EQ(root.codexDatabase().get(), codexBefore.get());
  EXPECT_EQ(root.emoteProcessor().get(), emoteBefore.get());

  // 2. Dynamically enable gameplay_mod -> only EmoteProcessor resets; CodexDatabase stays warm!
  auto resGameplay = root.setDisabledAssetSources({});
  EXPECT_EQ(resGameplay.assetDelta.addedSources, StringList{gameplayModPath});
  EXPECT_EQ(root.assets()->json("/test_data.json").getString("value"), "modded");
  EXPECT_EQ(root.codexDatabase().get(), codexBefore.get());
  EXPECT_NE(root.emoteProcessor().get(), emoteBefore.get());

  // 3. ServerModSync::buildServerModList streams configured Workshop mods; loaded mods without a Workshop ID are left out.
  auto serverManifest = ServerModSync::buildServerModList(root, Uuid());
  ASSERT_TRUE(serverManifest.isValid());
  EXPECT_EQ(serverManifest->serverName, "Integration Test Server");
  EXPECT_EQ(serverManifest->workshopCollectionId, "777888999");
  bool foundConfiguredWorkshop = false;
  bool foundGameplayMod = false;
  bool foundShaderMod = false;
  for (auto const& m : serverManifest->mods) {
    if (m.workshopId == "1543219534")
      foundConfiguredWorkshop = true;
    if (m.modId == "mod:gameplay_mod")
      foundGameplayMod = true;
    if (m.modId == "mod:shader_only")
      foundShaderMod = true;
  }
  EXPECT_TRUE(foundConfiguredWorkshop);
  EXPECT_FALSE(foundGameplayMod); // Non-Workshop mods can't be synced, so they are no longer listed.
  EXPECT_FALSE(foundShaderMod); // Client-only shader mod is NOT streamed as a required gameplay mod!

  // Settings grouped under "workshopSync" win over the top-level ones this Root was configured
  // with; settings missing from the group still fall back to them.
  root.configuration()->set("workshopSync", JsonObject{{"serverWorkshopMods", JsonArray{"3242163103"}}});
  auto groupedManifest = ServerModSync::buildServerModList(root, Uuid());
  ASSERT_TRUE(groupedManifest.isValid());
  EXPECT_EQ(groupedManifest->workshopCollectionId, "777888999");
  bool foundGroupedWorkshop = false;
  for (auto const& m : groupedManifest->mods) {
    EXPECT_NE(m.workshopId, "1543219534");
    if (m.workshopId == "3242163103")
      foundGroupedWorkshop = true;
  }
  EXPECT_TRUE(foundGroupedWorkshop);

  // A null in the group (the default for "serverWorkshopMods") also falls back to the top level.
  root.configuration()->set("workshopSync", JsonObject{{"serverWorkshopMods", Json()}});
  auto nullGroupManifest = ServerModSync::buildServerModList(root, Uuid());
  ASSERT_TRUE(nullGroupManifest.isValid());
  bool foundTopLevelWorkshop = false;
  for (auto const& m : nullGroupManifest->mods) {
    if (m.workshopId == "1543219534")
      foundTopLevelWorkshop = true;
  }
  EXPECT_TRUE(foundTopLevelWorkshop);

  // 4. PlayerStorage runtime directory switching isolates metadata & saves per mod combination.
  ModProfileManager profileMgr(storageDir);
  SaveDirectories slotA = profileMgr.resolveSaveDirectories({"steam:1543219534"});
  SaveDirectories slotB = profileMgr.resolveSaveDirectories({"steam:3242163103"});
  ASSERT_NE(slotA.playerDirectory, slotB.playerDirectory);

  PlayerStorage storage(slotA.playerDirectory);
  storage.setMetadata("profileTag", "slotA");
  EXPECT_EQ(storage.getMetadata("profileTag").toString(), "slotA");

  storage.switchStorageDirectory(slotB.playerDirectory);
  EXPECT_EQ(storage.storageDirectory(), slotB.playerDirectory);
  EXPECT_TRUE(storage.getMetadata("profileTag").isNull());
  storage.setMetadata("profileTag", "slotB");

  // Switching back to slotA restores slotA's isolated metadata intact!
  storage.switchStorageDirectory(slotA.playerDirectory);
  EXPECT_EQ(storage.getMetadata("profileTag").toString(), "slotA");

  // 5. Disabling a parent mod gracefully cascade-skips a still-enabled addon requiring it.
  String addonModPath = tmp.sub("mods/gameplay_addon");
  tmp.writeFile("mods/gameplay_addon/_metadata",
      R"({"name":"gameplay_addon","friendlyName":"Gameplay Addon","requires":["gameplay_mod"]})");
  tmp.writeFile("mods/gameplay_addon/interface/addon.config", R"({"addon":true})");

  // With both enabled, addon loads cleanly.
  root.reloadModsGranular({modsDir}, {});
  EXPECT_TRUE(root.assets()->assetSources().contains(addonModPath));

  // Disabling gameplay_mod alone auto-skips gameplay_addon instead of throwing missing-dependency error.
  ASSERT_NO_THROW(root.setDisabledAssetSources({gameplayModPath}));
  EXPECT_FALSE(root.assets()->assetSources().contains(gameplayModPath));
  EXPECT_FALSE(root.assets()->assetSources().contains(addonModPath));
  EXPECT_TRUE(root.assets()->assetSources().contains(shaderModPath));

  // Re-enabling gameplay_mod restores gameplay_addon automatically.
  ASSERT_NO_THROW(root.setDisabledAssetSources({}));
  EXPECT_TRUE(root.assets()->assetSources().contains(gameplayModPath));
  EXPECT_TRUE(root.assets()->assetSources().contains(addonModPath));

  // 6. Nested .item, .config, .config.patch, and .pak deletion & moving inside mod folders!
  String stagingDir = tmp.sub("moved_aside");
  File::makeDirectoryRecursive(stagingDir);

  tmp.writeFile("assets/base/interface/windowconfig/base_panel.config", R"({"source": "base", "width": 100})");
  String nestedItemFs = tmp.writeFile("mods/real_assets_mod/items/generic/other/xsb_test_orb.item",
      R"({"itemName": "xsb_test_orb", "rarity": "Common", "shortdescription": "Test Orb", "description": "Hotload test"})");
  String nestedConfigFs = tmp.writeFile("mods/real_assets_mod/interface/windowconfig/xsb_test_panel.config",
      R"({"title": "Test Panel", "enabled": true})");
  String nestedOverrideFs = tmp.writeFile("mods/real_assets_mod/interface/windowconfig/base_panel.config",
      R"({"source": "mod", "width": 250})");
  String nestedPatchFs = tmp.writeFile("mods/real_assets_mod/emotes.config.patch",
      R"([{"op": "add", "path": "/modAdded", "value": true}])");
  tmp.writeFile("mods/real_assets_mod/_metadata",
      R"({"name": "real_assets_mod", "friendlyName": "Real Assets Mod", "priority": 2})");

  String pakSrcDir = tmp.sub("pak_src");
  tmp.writeFile("pak_src/_metadata", R"({"name": "real_pak_mod", "friendlyName": "Real Pak Mod", "priority": 3})");
  tmp.writeFile("pak_src/items/generic/other/xsb_pak_gem.item",
      R"({"itemName": "xsb_pak_gem", "rarity": "Rare", "shortdescription": "Pak Gem"})");
  tmp.writeFile("pak_src/interface/windowconfig/xsb_pak_panel.config",
      R"({"pakPanel": true})");
  String pakPath = File::relativeTo(modsDir, "real_pak_mod.pak");
  {
    DirectoryAssetSource ds(pakSrcDir);
    PackedAssetSource::build(ds, pakPath, {}, {});
  }

  root.reloadModsFromFilesystem();
  ASSERT_TRUE(root.assets()->assetExists("/items/generic/other/xsb_test_orb.item"));
  ASSERT_TRUE(root.assets()->assetExists("/interface/windowconfig/xsb_test_panel.config"));
  ASSERT_EQ(root.assets()->json("/interface/windowconfig/base_panel.config").getString("source"), "mod");
  ASSERT_TRUE(root.assets()->json("/emotes.config").getBool("modAdded"));
  ASSERT_TRUE(root.assets()->assetExists("/items/generic/other/xsb_pak_gem.item"));
  ASSERT_TRUE(root.assets()->assetExists("/interface/windowconfig/xsb_pak_panel.config"));

  ModDirectoryWatcher watcher;
  watcher.reset({assetsDir, modsDir}, root.assets()->assetSources());
  EXPECT_FALSE(watcher.poll());

  // 6a. Move a nested .item file OUT of the unpacked mod folder -> watcher detects it immediately,
  //     reload cleanly removes the item and marks ItemDatabase + ReloadListeners dirty (keeping CodexDatabase warm).
  String movedItemFs = File::relativeTo(stagingDir, "xsb_test_orb.item");
  File::rename(nestedItemFs, movedItemFs);
  EXPECT_TRUE(watcher.poll());

  auto resItemRemoved = root.reloadModsFromFilesystem();
  EXPECT_FALSE(root.assets()->assetExists("/items/generic/other/xsb_test_orb.item"));
  EXPECT_TRUE(hasDbFlag(resItemRemoved.dirtyDatabaseMask, RootDatabaseFlag::ItemDatabase));
  EXPECT_TRUE(hasDbFlag(resItemRemoved.dirtyDatabaseMask, RootDatabaseFlag::ReloadListeners));
  EXPECT_EQ(root.codexDatabase().get(), codexBefore.get());

  // 6b. Move the nested .item file BACK IN -> watcher detects it, reload restores it cleanly!
  watcher.reset({assetsDir, modsDir}, root.assets()->assetSources());
  EXPECT_FALSE(watcher.poll());
  File::rename(movedItemFs, nestedItemFs);
  EXPECT_TRUE(watcher.poll());

  auto resItemRestored = root.reloadModsFromFilesystem();
  EXPECT_TRUE(root.assets()->assetExists("/items/generic/other/xsb_test_orb.item"));
  EXPECT_EQ(root.assets()->json("/items/generic/other/xsb_test_orb.item").getString("itemName"), "xsb_test_orb");
  EXPECT_TRUE(hasDbFlag(resItemRestored.dirtyDatabaseMask, RootDatabaseFlag::ItemDatabase));

  // 6c. Delete nested .config override, custom .config, and .config.patch inside the unpacked mod folder!
  watcher.reset({assetsDir, modsDir}, root.assets()->assetSources());
  EXPECT_FALSE(watcher.poll());
  File::remove(nestedOverrideFs);
  File::remove(nestedConfigFs);
  File::remove(nestedPatchFs);
  EXPECT_TRUE(watcher.poll());

  // Mid-session read before reload must fall back cleanly to lower layer and mark filesystemDirty!
  root.hotReload();
  EXPECT_EQ(root.assets()->json("/interface/windowconfig/base_panel.config").getString("source"), "base");
  EXPECT_FALSE(root.assets()->json("/emotes.config").contains("modAdded"));
  EXPECT_TRUE(root.assets()->filesystemDirty());

  auto emotePreDelete = root.emoteProcessor();
  auto resConfigsDeleted = root.reloadModsFromFilesystem();
  EXPECT_FALSE(root.assets()->filesystemDirty());
  EXPECT_FALSE(root.assets()->assetExists("/interface/windowconfig/xsb_test_panel.config"));
  EXPECT_EQ(root.assets()->json("/interface/windowconfig/base_panel.config").getString("source"), "base");
  EXPECT_TRUE(hasDbFlag(resConfigsDeleted.dirtyDatabaseMask, RootDatabaseFlag::EmoteProcessor));
  EXPECT_TRUE(hasDbFlag(resConfigsDeleted.dirtyDatabaseMask, RootDatabaseFlag::ReloadListeners));
  EXPECT_NE(root.emoteProcessor().get(), emotePreDelete.get());

  // 6d. Move the entire .pak mod (with real .item + .config assets) OUT of modsDir, then BACK IN!
  watcher.reset({assetsDir, modsDir}, root.assets()->assetSources());
  EXPECT_FALSE(watcher.poll());
  String movedPakFs = File::relativeTo(stagingDir, "real_pak_mod.pak");
  File::rename(pakPath, movedPakFs);
  EXPECT_TRUE(watcher.poll());

  auto resPakRemoved = root.reloadModsFromFilesystem();
  EXPECT_FALSE(root.assets()->assetExists("/items/generic/other/xsb_pak_gem.item"));
  EXPECT_FALSE(root.assets()->assetExists("/interface/windowconfig/xsb_pak_panel.config"));
  EXPECT_TRUE(hasDbFlag(resPakRemoved.dirtyDatabaseMask, RootDatabaseFlag::ItemDatabase));
  EXPECT_TRUE(hasDbFlag(resPakRemoved.dirtyDatabaseMask, RootDatabaseFlag::ReloadListeners));

  watcher.reset({assetsDir, modsDir}, root.assets()->assetSources());
  EXPECT_FALSE(watcher.poll());
  File::rename(movedPakFs, pakPath);
  EXPECT_TRUE(watcher.poll());

  auto resPakRestored = root.reloadModsFromFilesystem();
  EXPECT_TRUE(root.assets()->assetExists("/items/generic/other/xsb_pak_gem.item"));
  EXPECT_TRUE(root.assets()->assetExists("/interface/windowconfig/xsb_pak_panel.config"));
  EXPECT_EQ(root.assets()->json("/items/generic/other/xsb_pak_gem.item").getString("itemName"), "xsb_pak_gem");
  EXPECT_TRUE(hasDbFlag(resPakRestored.dirtyDatabaseMask, RootDatabaseFlag::ItemDatabase));
}

TEST(ModProfileManagerTest, BootModListOverridesSteamSubscriptions) {
  TempStorageGuard tmp;
  String storageDir = tmp.sub("storage");
  String configuredModsDir = tmp.sub("mods");
  String steamSubDir = tmp.sub("steam_subs");

  tmp.writeFile("mods/local_ui/_metadata", R"({"name": "local_ui", "localOnly": true})");
  tmp.writeFile("mods/local_ui/interface/tweak.config", R"({"ok": true})");
  tmp.writeFile("mods/wanted_mod/_metadata", R"({"name": "wanted_mod", "steamContentId": "111222333"})");
  tmp.writeFile("mods/wanted_mod/items/a.item", R"({"itemName": "a"})");

  // Extra Steam subscriptions that are NOT in the user's saved boot mod list!
  tmp.writeFile("steam_subs/999888777/_metadata", R"({"name": "unwanted_steam_sub", "steamContentId": "999888777"})");
  tmp.writeFile("steam_subs/999888777/items/b.item", R"({"itemName": "b"})");
  // Plus a duplicate Steam copy of wanted_mod.
  tmp.writeFile("steam_subs/111222333/_metadata", R"({"name": "wanted_mod", "steamContentId": "111222333"})");
  tmp.writeFile("steam_subs/111222333/items/a.item", R"({"itemName": "a"})");

  {
    ModProfileManager mgr(storageDir);
    EXPECT_FALSE(mgr.hasBootModSelection());
    mgr.setBootModSelection(
        {"mod:local_ui", "steam:111222333"},
        {File::relativeTo(steamSubDir, "111222333")});
    mgr.save();
  }

  // Simulate fresh boot: reload from disk and discover configured + Steam subscribed mods (inspectLocalOnly=false).
  ModProfileManager rebootMgr(storageDir);
  EXPECT_TRUE(rebootMgr.hasBootModSelection());
  EXPECT_TRUE(rebootMgr.bootEnabledWorkshopIds().contains("111222333"));
  EXPECT_FALSE(rebootMgr.bootEnabledWorkshopIds().contains("999888777"));

  auto allMods = rebootMgr.discoverMods({configuredModsDir}, {steamSubDir}, {}, false);
  StringSet disabledPaths = rebootMgr.computeBootDisabledPaths(allMods);

  // Unwanted Steam subscription AND explicitly disabled duplicate Steam path must be disabled on boot;
  // wanted_mod and local_ui stay enabled!
  EXPECT_TRUE(disabledPaths.contains(File::relativeTo(steamSubDir, "999888777")));
  EXPECT_TRUE(disabledPaths.contains(File::relativeTo(steamSubDir, "111222333")));
  EXPECT_FALSE(disabledPaths.contains(File::relativeTo(configuredModsDir, "local_ui")));
  EXPECT_FALSE(disabledPaths.contains(File::relativeTo(configuredModsDir, "wanted_mod")));
}
