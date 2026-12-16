#include "StarAssetDatabaseClassifier.hpp"
#include "StarAssets.hpp"
#include "StarDirectoryAssetSource.hpp"
#include "StarFile.hpp"
#include "StarLocalization.hpp"
#include "StarModDirectoryWatcher.hpp"
#include "StarPackedAssetSource.hpp"
#include "StarRoot.hpp"

#include "gtest/gtest.h"

using namespace Star;

namespace {

class TempDirGuard {
public:
  TempDirGuard() {
    path = File::temporaryFileName();
    File::makeDirectoryRecursive(path);
  }
  ~TempDirGuard() {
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

Assets::Settings makeTestAssetSettings() {
  Assets::Settings s;
  s.assetTimeToLive = 60.0f;
  s.audioDecompressLimit = 4.0f;
  s.workerPoolSize = 1;
  s.luaGcPause = 100.0f;
  s.luaGcStepMultiplier = 100.0f;
  return s;
}

} // namespace

TEST(GranularModHotloadTest, DynamicAddRemoveRestoresLayersAndPreservesCache) {
  TempDirGuard tmp;

  // Base source with three JSON files.
  String baseDir = tmp.sub("base");
  tmp.writeFile("base/_metadata", R"({"name": "base", "priority": -9999})");
  tmp.writeFile("base/shared.json", R"({"owner": "base", "val": 1})");
  tmp.writeFile("base/base_item.json", R"({"name": "sword", "damage": 10})");
  tmp.writeFile("base/untouched.json", R"({"stayWarm": true})");

  // Mod A: adds new file, overrides shared.json, patches base_item.json.
  String modADir = tmp.sub("mod_a");
  tmp.writeFile("mod_a/_metadata", R"({"name": "mod_a", "friendlyName": "Mod A", "priority": 0})");
  tmp.writeFile("mod_a/mod_a.json", R"({"from": "mod_a"})");
  tmp.writeFile("mod_a/shared.json", R"({"owner": "mod_a", "val": 2})");
  tmp.writeFile("mod_a/base_item.json.patch", R"([{"op": "replace", "path": "/damage", "value": 25}])");

  // Mod B: overrides shared.json again and adds mod_b.json.
  String modBDir = tmp.sub("mod_b");
  tmp.writeFile("mod_b/_metadata", R"({"name": "mod_b", "friendlyName": "Mod B", "priority": 1})");
  tmp.writeFile("mod_b/mod_b.json", R"({"from": "mod_b"})");
  tmp.writeFile("mod_b/shared.json", R"({"owner": "mod_b", "val": 3})");

  Assets assets(makeTestAssetSettings(), {baseDir});
  ByteArray baseDigest = assets.digest();

  // Warm cache entries before any dynamic changes.
  EXPECT_EQ(assets.json("/shared.json").getString("owner"), "base");
  EXPECT_EQ(assets.json("/base_item.json").getInt("damage"), 10);
  EXPECT_TRUE(assets.json("/untouched.json").getBool("stayWarm"));
  EXPECT_FALSE(assets.assetExists("/mod_a.json"));

  // 1. Dynamically add Mod A (in-place fast path).
  AssetDelta addA = assets.addAssetSource(modADir);
  EXPECT_EQ(addA.addedSources, StringList{modADir});
  EXPECT_TRUE(addA.removedSources.empty());
  EXPECT_FALSE(addA.rebuiltFileIndex);
  EXPECT_GE(addA.preservedCacheEntries, 1u); // /untouched.json remained warm in cache
  EXPECT_TRUE(assets.assetExists("/mod_a.json"));
  EXPECT_EQ(assets.json("/shared.json").getString("owner"), "mod_a");
  EXPECT_EQ(assets.json("/base_item.json").getInt("damage"), 25);
  EXPECT_TRUE(assets.json("/untouched.json").getBool("stayWarm"));
  EXPECT_NE(assets.digest(), baseDigest);

  // 2. Dynamically add Mod B on top of Mod A.
  AssetDelta addB = assets.addAssetSource(modBDir);
  EXPECT_FALSE(addB.rebuiltFileIndex);
  EXPECT_EQ(assets.json("/shared.json").getString("owner"), "mod_b");
  EXPECT_TRUE(assets.assetExists("/mod_b.json"));

  // 3. Dynamically remove Mod B -> /shared.json must restore Mod A's shadowed layer!
  AssetDelta remB = assets.removeAssetSource(modBDir);
  EXPECT_EQ(remB.removedSources, StringList{modBDir});
  EXPECT_FALSE(remB.rebuiltFileIndex);
  EXPECT_FALSE(assets.assetExists("/mod_b.json"));
  EXPECT_EQ(assets.json("/shared.json").getString("owner"), "mod_a");
  EXPECT_EQ(assets.json("/base_item.json").getInt("damage"), 25);

  // 4. Dynamically remove Mod A -> /shared.json and /base_item.json must restore base!
  AssetDelta remA = assets.removeAssetSource(modADir);
  EXPECT_FALSE(assets.assetExists("/mod_a.json"));
  EXPECT_EQ(assets.json("/shared.json").getString("owner"), "base");
  EXPECT_EQ(assets.json("/base_item.json").getInt("damage"), 10);
  EXPECT_EQ(assets.digest(), baseDigest);
}

TEST(GranularModHotloadTest, PackedModAndSingleSourceHotReload) {
  TempDirGuard tmp;

  String baseDir = tmp.sub("base");
  tmp.writeFile("base/_metadata", R"({"name": "base"})");
  tmp.writeFile("base/keep.json", R"({"k": 1})");

  String devModDir = tmp.sub("dev_mod");
  tmp.writeFile("dev_mod/_metadata", R"({"name": "dev_mod"})");
  tmp.writeFile("dev_mod/config.json", R"({"version": 1})");

  // Build a real .pak mod using PackedAssetSource::build.
  String pakSrcDir = tmp.sub("pak_src");
  tmp.writeFile("pak_src/_metadata", R"({"name": "pak_mod", "version": "1.0"})");
  tmp.writeFile("pak_src/from_pak.json", R"({"packed": true})");
  String pakFile = tmp.sub("pak_mod.pak");
  DirectoryAssetSource dirSrc(pakSrcDir);
  PackedAssetSource::build(dirSrc, pakFile, {}, {});

  // Fast metadata-only reader works on both directories and .pak files.
  EXPECT_EQ(Root::readAssetSourceMetadata(devModDir).get("name").toString(), "dev_mod");
  EXPECT_EQ(Root::readAssetSourceMetadata(pakFile).get("name").toString(), "pak_mod");

  Assets assets(makeTestAssetSettings(), {baseDir, devModDir});
  EXPECT_EQ(assets.json("/keep.json").getInt("k"), 1);
  EXPECT_EQ(assets.json("/config.json").getInt("version"), 1);

  // Dynamically load the .pak mod.
  assets.addAssetSource(pakFile);
  EXPECT_TRUE(assets.assetExists("/from_pak.json"));
  EXPECT_TRUE(assets.json("/from_pak.json").getBool("packed"));

  // Modify dev_mod on disk and hot-reload ONLY dev_mod.
  tmp.writeFile("dev_mod/config.json", R"({"version": 2})");
  AssetDelta reloadDelta = assets.reloadAssetSource(devModDir);
  EXPECT_TRUE(reloadDelta.affectedPaths.contains("/config.json"));
  EXPECT_EQ(assets.json("/config.json").getInt("version"), 2);
  EXPECT_TRUE(assets.json("/from_pak.json").getBool("packed"));

  // Unload the .pak mod cleanly.
  assets.removeAssetSource(pakFile);
  EXPECT_FALSE(assets.assetExists("/from_pak.json"));
}

TEST(GranularModHotloadTest, DeletedAndReplacedPakAndDirectoryFilesWithHandleRelease) {
  TempDirGuard tmp;

  String modsRoot = tmp.sub("mods_root");
  File::makeDirectoryRecursive(modsRoot);

  String baseDir = tmp.sub("base");
  tmp.writeFile("base/_metadata", R"({"name": "base", "priority": -9999})");
  tmp.writeFile("base/shared.json", R"({"owner": "base", "n": 1})");
  tmp.writeFile("base/patched.json", R"({"n": 10})");

  // Unpacked directory mod overriding shared.json, patching patched.json, and adding editable.json.
  String unpackedDir = File::relativeTo(modsRoot, "unpacked_mod");
  tmp.writeFile("mods_root/unpacked_mod/_metadata", R"({"name": "unpacked_mod"})");
  tmp.writeFile("mods_root/unpacked_mod/shared.json", R"({"owner": "unpacked", "n": 2})");
  tmp.writeFile("mods_root/unpacked_mod/patched.json.patch", R"([{"op": "replace", "path": "/n", "value": 99}])");
  tmp.writeFile("mods_root/unpacked_mod/editable.json", R"({"rev": 1})");

  // Two .pak mods: one will be replaced in-place, one will be deleted from disk.
  String pakSrc1 = tmp.sub("pak_src_1");
  tmp.writeFile("pak_src_1/_metadata", R"({"name": "pak_one"})");
  tmp.writeFile("pak_src_1/pak_one.json", R"({"v": 1})");
  String pak1 = File::relativeTo(modsRoot, "pak_one.pak");
  {
    DirectoryAssetSource ds1(pakSrc1);
    PackedAssetSource::build(ds1, pak1, {}, {});
  }

  String pakSrc2 = tmp.sub("pak_src_2");
  tmp.writeFile("pak_src_2/_metadata", R"({"name": "pak_two"})");
  tmp.writeFile("pak_src_2/pak_two.json", R"({"exists": true})");
  String pak2 = File::relativeTo(modsRoot, "pak_two.pak");
  {
    DirectoryAssetSource ds2(pakSrc2);
    PackedAssetSource::build(ds2, pak2, {}, {});
  }

  // Exercise the Windows-default releasable-handle mode explicitly!
  Assets::Settings settings = makeTestAssetSettings();
  settings.releaseAssetFileHandles = true;
  Assets assets(settings, {baseDir, unpackedDir, pak1, pak2});

  // Verify initial reads + openFile streaming work with releaseAssetFileHandles = true.
  EXPECT_EQ(assets.json("/shared.json").getString("owner"), "unpacked");
  EXPECT_EQ(assets.json("/patched.json").getInt("n"), 99);
  EXPECT_EQ(assets.json("/editable.json").getInt("rev"), 1);
  EXPECT_EQ(assets.json("/pak_one.json").getInt("v"), 1);
  EXPECT_TRUE(assets.json("/pak_two.json").getBool("exists"));
  {
    auto dev = assets.openFile("/pak_one.json");
    EXPECT_GT(dev->size(), 0);
    auto streamed = dev->readBytes(dev->size());
    EXPECT_FALSE(streamed.empty());
  }
  EXPECT_FALSE(assets.filesystemDirty());

  // Start ModDirectoryWatcher on modsRoot + active sources.
  ModDirectoryWatcher watcher;
  watcher.reset({modsRoot}, assets.assetSources());
  EXPECT_FALSE(watcher.poll());

  // 1. Manually delete an unpacked file and a .patch file from disk BEFORE reloading!
  //    Evict cache via hotReload so read() actually hits disk and exercises graceful fallback.
  File::remove(File::relativeTo(unpackedDir, "shared.json"));
  File::remove(File::relativeTo(unpackedDir, "patched.json.patch"));
  assets.hotReload();

  EXPECT_EQ(assets.json("/shared.json").getString("owner"), "base"); // fell back cleanly to lower layer!
  EXPECT_EQ(assets.json("/patched.json").getInt("n"), 10);           // ignored missing patch cleanly!
  EXPECT_TRUE(assets.filesystemDirty());
  EXPECT_TRUE(watcher.poll());

  // 2. Modify an unpacked file, delete pak_two.pak, and atomically replace pak_one.pak with v2!
  tmp.writeFile("mods_root/unpacked_mod/editable.json", R"({"rev": 2})");
  File::remove(pak2);

  String pakSrc1V2 = tmp.sub("pak_src_1_v2");
  tmp.writeFile("pak_src_1_v2/_metadata", R"({"name": "pak_one"})");
  tmp.writeFile("pak_src_1_v2/pak_one.json", R"({"v": 2, "updated": true})");
  String pak1Tmp = tmp.sub("pak_one_v2.pak");
  {
    DirectoryAssetSource ds1v2(pakSrc1V2);
    PackedAssetSource::build(ds1v2, pak1Tmp, {}, {});
  }
  File::rename(pak1Tmp, pak1);

  // 3. Apply filesystem-checked reload: deleted pak2 skipped, replaced pak1 refreshed, unpacked changes applied!
  AssetDelta delta = assets.applySourceDelta({baseDir, unpackedDir, pak1, pak2}, /*checkFilesystem=*/true);
  EXPECT_FALSE(delta.empty());
  EXPECT_FALSE(assets.filesystemDirty());
  EXPECT_FALSE(assets.assetExists("/pak_two.json"));
  EXPECT_EQ(assets.json("/pak_one.json").getInt("v"), 2);
  EXPECT_TRUE(assets.json("/pak_one.json").getBool("updated"));
  EXPECT_EQ(assets.json("/editable.json").getInt("rev"), 2);
  EXPECT_EQ(assets.json("/shared.json").getString("owner"), "base");
  EXPECT_EQ(assets.json("/patched.json").getInt("n"), 10);

  // Watcher clears cleanly on reset and detects subsequent new .pak drop-in.
  watcher.reset({modsRoot}, assets.assetSources());
  EXPECT_FALSE(watcher.poll());
  String pak3 = File::relativeTo(modsRoot, "pak_three.pak");
  {
    DirectoryAssetSource ds3(pakSrc1V2);
    PackedAssetSource::build(ds3, pak3, {}, {});
  }
  EXPECT_TRUE(watcher.poll());
}

TEST(AssetDatabaseClassifierTest, SelectiveDatabaseInvalidation) {
  // 1. Shader/UI-only mod must invalidate ZERO game databases (only ReloadListeners).
  AssetDelta shaderDelta;
  shaderDelta.affectedPaths.insert("/rendering/effects/custom.frag");
  shaderDelta.affectedPaths.insert("/client.config.patch");
  RootDatabaseMask shaderMask = AssetDatabaseClassifier::classify(shaderDelta);
  EXPECT_EQ(AssetDatabaseClassifier::countDirtyDatabases(shaderMask), 0u);
  EXPECT_TRUE(hasDbFlag(shaderMask, RootDatabaseFlag::ReloadListeners));

  // 2. Weapon/recipe mod invalidates ItemDatabase (+ SpeciesDatabase), leaving world/monster/material DBs untouched.
  AssetDelta itemDelta;
  itemDelta.affectedPaths.insert("/items/active/weapons/custom.activeitem");
  itemDelta.affectedPaths.insert("/recipes/custom.recipe");
  RootDatabaseMask itemMask = AssetDatabaseClassifier::classify(itemDelta);
  EXPECT_TRUE(hasDbFlag(itemMask, RootDatabaseFlag::ItemDatabase));
  EXPECT_TRUE(hasDbFlag(itemMask, RootDatabaseFlag::SpeciesDatabase));
  EXPECT_FALSE(hasDbFlag(itemMask, RootDatabaseFlag::MaterialDatabase));
  EXPECT_FALSE(hasDbFlag(itemMask, RootDatabaseFlag::MonsterDatabase));
  EXPECT_FALSE(hasDbFlag(itemMask, RootDatabaseFlag::DungeonDefinitions));
  EXPECT_FALSE(hasDbFlag(itemMask, RootDatabaseFlag::BiomeDatabase));

  // 3. Patching a .material file must transitively flag Liquids, Object, Biome, Dungeon, Item, EntityFactory.
  AssetDelta matPatchDelta;
  matPatchDelta.affectedPaths.insert("/tiles/materials/dirt.material.patch");
  RootDatabaseMask matMask = AssetDatabaseClassifier::classify(matPatchDelta);
  EXPECT_TRUE(hasDbFlag(matMask, RootDatabaseFlag::MaterialDatabase));
  EXPECT_TRUE(hasDbFlag(matMask, RootDatabaseFlag::LiquidsDatabase));
  EXPECT_TRUE(hasDbFlag(matMask, RootDatabaseFlag::ObjectDatabase));
  EXPECT_TRUE(hasDbFlag(matMask, RootDatabaseFlag::ItemDatabase));
  EXPECT_TRUE(hasDbFlag(matMask, RootDatabaseFlag::EntityFactory));
  EXPECT_FALSE(hasDbFlag(matMask, RootDatabaseFlag::TechDatabase));
}

TEST(GranularModHotloadTest, SmuggledPreprocessorBindingsDoNotUseAfterFree) {
  TempDirGuard tmp;

  String baseDir = tmp.sub("base");
  tmp.writeFile("base/_metadata", R"({"name": "base", "priority": -9999})");
  tmp.writeFile("base/target.json", R"({"val": 1})");
  tmp.writeFile("base/target.json.patch.lua", R"(
function patch(data, path)
  local emptyS = sb.__xsb_test_smuggled_empty
  if emptyS then
    emptyS.add("/should_not_exist_empty.json", '{"bad":true}')
    data.emptyPatchResult = emptyS.patch("/target.json", "/nonexistent.patch")
    local loaded = emptyS.loadedSources()
    data.emptyLoadedCount = #loaded
    data.baseMetaName = emptyS.sourceMetadata(loaded[1]).name
  end
  local activeS = sb.__xsb_test_smuggled_active
  if activeS and sb.__xsb_test_invoke_active then
    activeS.add("/should_not_exist_unloaded.json", '{"bad":true}')
    data.unloadedMeta = activeS.sourceMetadata(sb.__xsb_test_active_source_path)
  end
  data.smuggleChecked = true
  return data
end
)");

  // Mod 1: onLoad does NOT add any assets (so its MemoryAssetSource expires immediately after onLoad),
  // but smuggles assets.add / patch / loadedSources / sourceMetadata into the shared `sb` table.
  String modEmptyDir = tmp.sub("mod_empty_onload");
  tmp.writeFile("mod_empty_onload/_metadata",
      R"({"name": "mod_empty_onload", "scripts": {"onLoad": ["/smuggle_empty.lua"]}})");
  tmp.writeFile("mod_empty_onload/smuggle_empty.lua", R"(
sb.__xsb_test_smuggled_empty = {
  add = assets.add,
  patch = assets.patch,
  loadedSources = assets.loadedSources,
  sourceMetadata = assets.sourceMetadata
}
)");

  // Mod 2: onLoad adds a real memory asset and smuggles its bindings too.
  String modActiveDir = tmp.sub("mod_active_onload");
  tmp.writeFile("mod_active_onload/_metadata",
      R"({"name": "mod_active_onload", "scripts": {"onLoad": ["/smuggle_active.lua"]}})");
  tmp.writeFile("mod_active_onload/smuggle_active.lua", R"(
assets.add("/generated_by_onload.json", '{"ok":true}')
local loaded = assets.loadedSources()
sb.__xsb_test_active_source_path = loaded[#loaded]
sb.__xsb_test_smuggled_active = {
  add = assets.add,
  patch = assets.patch,
  loadedSources = assets.loadedSources,
  sourceMetadata = assets.sourceMetadata
}
)");

  // Mod 3: flips the flag so target.json.patch.lua exercises modActive's smuggled callbacks after unload.
  String modTriggerDir = tmp.sub("mod_trigger");
  tmp.writeFile("mod_trigger/_metadata",
      R"({"name": "mod_trigger", "scripts": {"onLoad": ["/trigger.lua"]}})");
  tmp.writeFile("mod_trigger/trigger.lua", R"(
sb.__xsb_test_invoke_active = true
)");

  Assets assets(makeTestAssetSettings(), {baseDir, modEmptyDir, modActiveDir});

  EXPECT_TRUE(assets.assetExists("/generated_by_onload.json"));
  EXPECT_TRUE(assets.json("/generated_by_onload.json").getBool("ok"));

  // Invoke target.json.patch.lua AFTER Assets::Assets() has returned (all onLoad stack frames are gone).
  Json patched = assets.json("/target.json");
  EXPECT_TRUE(patched.getBool("smuggleChecked"));
  EXPECT_FALSE(patched.getBool("emptyPatchResult"));
  EXPECT_GE(patched.getInt("emptyLoadedCount"), 2);
  EXPECT_EQ(patched.getString("baseMetaName"), "base");
  EXPECT_FALSE(assets.assetExists("/should_not_exist_empty.json"));

  // Now unload mod_active_onload (destroying its MemoryAssetSource) and add mod_trigger so patch.lua invokes
  // mod_active_onload's smuggled add() and sourceMetadata() after unload!
  assets.applySourceDelta({baseDir, modEmptyDir, modTriggerDir});
  EXPECT_FALSE(assets.assetExists("/generated_by_onload.json"));

  Json patchedAfterUnload = assets.json("/target.json");
  EXPECT_TRUE(patchedAfterUnload.getBool("smuggleChecked"));
  EXPECT_TRUE(patchedAfterUnload.get("unloadedMeta", Json()).isNull());
  EXPECT_FALSE(assets.assetExists("/should_not_exist_unloaded.json"));
}

TEST(GranularModHotloadTest, LocalizationConfigLookupAndSafeFallbacks) {
  TempDirGuard tmp;

  // 1. Missing localization.config -> returns fallback cleanly without throwing.
  String emptyBase = tmp.sub("base_empty");
  tmp.writeFile("base_empty/_metadata", R"({"name": "base"})");
  auto assetsEmpty = make_shared<Assets>(makeTestAssetSettings(), StringList{emptyBase});
  EXPECT_EQ(Localization::getString(assetsEmpty, "modsNotLoadedWarning", "fallback-warning"), "fallback-warning");
  EXPECT_EQ(Localization::format(assetsEmpty, "modsMenu.saveStatusNamed", "Save: <name> (<slot>)",
                {{"name", "Hero"}, {"slot", "slot_a"}}),
      "Save: Hero (slot_a)");

  // 2. Valid localized config with reordered tags + non-string value fallback.
  String locBase = tmp.sub("base_loc");
  tmp.writeFile("base_loc/_metadata", R"({"name": "base"})");
  tmp.writeFile("base_loc/interface/xsb/localization.config", R"({
    "modsNotLoadedWarning" : "Mods non charges",
    "modsMenu" : {
      "saveStatusNamed" : "(<slot>) Sauvegarde : <name>",
      "badTypeKey" : 42
    }
  })");
  auto assetsLoc = make_shared<Assets>(makeTestAssetSettings(), StringList{locBase});
  EXPECT_EQ(Localization::getString(assetsLoc, "modsNotLoadedWarning", "fallback"), "Mods non charges");
  EXPECT_EQ(Localization::format(assetsLoc, "modsMenu.saveStatusNamed", "Save: <name> (<slot>)",
                {{"name", "Hero"}, {"slot", "slot_a"}}),
      "(slot_a) Sauvegarde : Hero");
  EXPECT_EQ(Localization::getString(assetsLoc, "modsMenu.badTypeKey", "safe-fallback"), "safe-fallback");
  EXPECT_EQ(Localization::getString(assetsLoc, "modsMenu.missingKey", "missing-fallback"), "missing-fallback");

  // 3. Malformed JSON in localization.config -> logs error and falls back cleanly without throwing!
  String brokenBase = tmp.sub("base_broken");
  tmp.writeFile("base_broken/_metadata", R"({"name": "base"})");
  tmp.writeFile("base_broken/interface/xsb/localization.config", R"({ broken json !!!)");
  auto assetsBroken = make_shared<Assets>(makeTestAssetSettings(), StringList{brokenBase});
  EXPECT_EQ(Localization::getString(assetsBroken, "modsNotLoadedWarning", "broken-fallback"), "broken-fallback");

  // 4. loadedOnlyBase flag updates cleanly via setLoadedOnlyBase().
  EXPECT_FALSE(assetsLoc->settings().loadedOnlyBase);
  assetsLoc->setLoadedOnlyBase(true);
  EXPECT_TRUE(assetsLoc->settings().loadedOnlyBase);
  assetsLoc->setLoadedOnlyBase(false);
  EXPECT_FALSE(assetsLoc->settings().loadedOnlyBase);
}
