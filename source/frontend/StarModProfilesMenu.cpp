#include "StarModProfilesMenu.hpp"
#include "StarAssets.hpp"
#include "StarButtonWidget.hpp"
#include "StarConfiguration.hpp"
#include "StarGuiContext.hpp"
#include "StarGuiReader.hpp"
#include "StarLabelWidget.hpp"
#include "StarListWidget.hpp"
#include "StarLocalization.hpp"
#include "StarLogging.hpp"
#include "StarLua.hpp"
#include "StarRoot.hpp"
#include "StarSteamWorkshopClient.hpp"
#include "StarTextBoxWidget.hpp"
#include "StarTime.hpp"
#include "StarUuid.hpp"

namespace Star {

ModProfilesMenu::ModProfilesMenu(ModProfileManagerPtr profileManager, ApplyProfileCallback onProfileApplied)
    : m_profileManager(std::move(profileManager)),
      m_onProfileApplied(std::move(onProfileApplied)) {
  auto assets = Root::singleton().assets();

  GuiReader reader;
  reader.registerCallback("close", [this](Widget*) { dismiss(); });
  reader.registerCallback("profileNameInput", [](Widget*) {});
  reader.registerCallback("collectionInput", [](Widget*) {});
  reader.registerCallback("saveCurrent", [this](Widget*) { saveCurrentProfile(); });
  reader.registerCallback("renameProfile", [this](Widget*) { renameSelectedProfile(); });
  reader.registerCallback("loadProfile", [this](Widget*) { loadSelectedProfile(); });
  reader.registerCallback("duplicateProfile", [this](Widget*) { duplicateSelectedProfile(); });
  reader.registerCallback("deleteProfile", [this](Widget*) { deleteSelectedProfile(); });
  reader.registerCallback("syncCollection", [this](Widget*) { syncSteamCollection(); });
  reader.registerCallback("toggleIsolateSaves", [this](Widget*) { toggleSaveIsolation(); });
  reader.construct(assets->json("/interface/modsmenu/modprofiles.config:paneLayout"), this);

  m_profileList = fetchChild<ListWidget>("profiles.list");
  m_profileNameInput = fetchChild<TextBoxWidget>("profileNameInput");
  m_collectionInput = fetchChild<TextBoxWidget>("collectionInput");
  m_isolateSavesCheckbox = fetchChild<ButtonWidget>("isolateSavesCheckbox");
  m_renameProfileButton = findChild<ButtonWidget>("renameProfileButton");
  m_loadProfileButton = fetchChild<ButtonWidget>("loadProfileButton");
  m_duplicateProfileButton = findChild<ButtonWidget>("duplicateProfileButton");
  m_deleteProfileButton = fetchChild<ButtonWidget>("deleteProfileButton");
  m_profileInfoLabel = fetchChild<LabelWidget>("profileInfoLabel");
  m_statusLabel = fetchChild<LabelWidget>("statusLabel");

  // Apply localized display strings from /interface/xsb/localization.config with safe fallbacks.
  setTitleString(
      Localization::getString(assets, "modProfilesMenu.windowTitle", "Saves & Modpacks"),
      Localization::getString(assets, "modProfilesMenu.windowSubtitle", "^#b9b5b2;Switch mod lists, sync Steam collections, and swap saves"));
  if (auto lbl = findChild<LabelWidget>("selectprofilelabel"))
    lbl->setText(Localization::getString(assets, "modProfilesMenu.profilesHeader", "Modpacks / Profiles"));
  if (auto lbl = findChild<LabelWidget>("detailsHeader"))
    lbl->setText(Localization::getString(assets, "modProfilesMenu.detailsHeader", "Profile Details & Sync"));
  if (auto lbl = findChild<LabelWidget>("profileNameLabel"))
    lbl->setText(Localization::getString(assets, "modProfilesMenu.profileNameLabel", "PROFILE NAME"));
  if (auto lbl = findChild<LabelWidget>("collectionLabel"))
    lbl->setText(Localization::getString(assets, "modProfilesMenu.collectionLabel", "STEAM COLLECTION ID OR URL"));
  if (auto lbl = findChild<LabelWidget>("isolateSavesLabel"))
    lbl->setText(Localization::getString(assets, "modProfilesMenu.isolateSavesLabel", "Isolate saves per mod combo"));
  if (m_profileNameInput)
    m_profileNameInput->setHint(Localization::getString(assets, "modProfilesMenu.profileNameHint", "Enter modpack name..."));
  if (m_collectionInput)
    m_collectionInput->setHint(Localization::getString(assets, "modProfilesMenu.collectionHint", "Collection ID or URL..."));
  if (auto btn = findChild<ButtonWidget>("syncCollectionButton"))
    btn->setText(Localization::getString(assets, "modProfilesMenu.syncCollectionButton", "Sync Steam"));
  if (auto btn = findChild<ButtonWidget>("saveCurrentButton"))
    btn->setText(Localization::getString(assets, "modProfilesMenu.saveCurrentButton", "Save List"));
  if (m_renameProfileButton)
    m_renameProfileButton->setText(Localization::getString(assets, "modProfilesMenu.renameProfileButton", "Rename"));
  if (m_loadProfileButton)
    m_loadProfileButton->setText(Localization::getString(assets, "modProfilesMenu.loadProfileButton", "Load & Swap"));
  if (m_duplicateProfileButton)
    m_duplicateProfileButton->setText(Localization::getString(assets, "modProfilesMenu.duplicateProfileButton", "Duplicate"));
  if (m_deleteProfileButton)
    m_deleteProfileButton->setText(Localization::getString(assets, "modProfilesMenu.deleteProfileButton", "Delete"));

  m_isolateSavesCheckbox->setChecked(m_profileManager->saveIsolationEnabled());
  refreshProfileList();
}

void ModProfilesMenu::show() {
  Pane::show();
  m_isolateSavesCheckbox->setChecked(m_profileManager->saveIsolationEnabled());
  refreshProfileList();
}

void ModProfilesMenu::update(float dt) {
  Pane::update(dt);
  size_t selected = m_profileList->selectedItem();
  if (selected != m_lastSelectedIndex) {
    m_lastSelectedIndex = selected;
    updateSelectedDetails();
  }
}

void ModProfilesMenu::refreshProfileList(Maybe<String> const& selectProfileId) {
  auto assets = Root::singleton().assets();
  String steamSuffix = Localization::getString(assets, "modProfilesMenu.steamBadgeSuffix", " [Steam]");

  m_profileList->clear();
  m_profiles = m_profileManager->profiles();
  String activeId = m_profileManager->activeProfileId();

  size_t activeIdx = NPos;
  size_t requestedIdx = NPos;
  for (size_t i = 0; i < m_profiles.size(); ++i) {
    auto const& p = m_profiles[i];
    auto item = m_profileList->addItem();
    String label = p.name;
    if (p.id == activeId) {
      label = Localization::format(assets, "modProfilesMenu.activeRowFormat", "^green;*^reset; <name>", {{"name", p.name}});
      activeIdx = i;
    }
    if (selectProfileId && p.id == *selectProfileId)
      requestedIdx = i;
    if (p.steamCollectionId)
      label += steamSuffix;
    item->fetchChild<LabelWidget>("name")->setText(label);
  }

  m_lastSelectedIndex = NPos;
  size_t selectIdx = requestedIdx != NPos ? requestedIdx : activeIdx;
  if (selectIdx != NPos)
    m_profileList->setSelected(selectIdx);
  updateSelectedDetails();
}

void ModProfilesMenu::updateSelectedDetails() {
  auto& root = Root::singleton();
  auto assets = root.assets();

  size_t selected = m_profileList->selectedItem();
  bool hasSelection = (selected != NPos && selected < m_profiles.size());
  m_loadProfileButton->setEnabled(hasSelection);
  if (m_renameProfileButton)
    m_renameProfileButton->setEnabled(hasSelection);
  if (m_duplicateProfileButton)
    m_duplicateProfileButton->setEnabled(hasSelection);
  m_deleteProfileButton->setEnabled(hasSelection);

  if (!hasSelection) {
    auto allMods = m_profileManager->discoverMods(
        root.configuredAssetDirectories(), root.modDirectories(), root.disabledAssetSources());
    auto nonLocalIds = ModProfileManager::extractActiveNonLocalModIds(allMods);
    auto dirs = m_profileManager->resolveActiveSaveDirectories(nonLocalIds);
    size_t enabledCount = 0;
    for (auto const& m : allMods) {
      if (!m.isCore && m.enabled)
        ++enabledCount;
    }
    String slotInfo = dirs.usesLegacyRoot
        ? Localization::getString(assets, "modProfilesMenu.slotDefault", "storage/ (default)")
        : Localization::format(assets, "modProfilesMenu.slotProfile", "profiles/<slot>", {{"slot", dirs.combinationKey}});
    m_profileInfoLabel->setText(Localization::format(
        assets,
        "modProfilesMenu.noSelectionInfo",
        "Active: <enabledCount> mods (<nonLocalCount> non-local)\nSave: <slot>\nEnter a name & click Save List.",
        {{"enabledCount", toString(enabledCount)}, {"nonLocalCount", toString(nonLocalIds.size())}, {"slot", slotInfo}}));
    return;
  }

  auto const& profile = m_profiles[selected];
  m_profileNameInput->setText(profile.name, false);
  m_collectionInput->setText(profile.steamCollectionId.value(""), false);

  // Resolve what save folder this profile maps to (excluding local-only mods).
  StringSet localOnlySet = StringSet::from(profile.localOnlyModIds);
  StringList nonLocalIds;
  for (auto const& id : profile.enabledModIds) {
    if (!localOnlySet.contains(id) && !m_profileManager->localOnlyOverride(id).value(false))
      nonLocalIds.append(id);
  }
  SaveDirectories dirs = m_profileManager->resolveProfileSaveDirectories(profile);

  String colInfo = profile.steamCollectionId
      ? Localization::format(assets, "modProfilesMenu.collectionInfoLine", "\nCollection: #<id>", {{"id", *profile.steamCollectionId}})
      : String();
  String slotInfo = dirs.usesLegacyRoot
      ? Localization::getString(assets, "modProfilesMenu.slotLegacy", "storage/ (legacy)")
      : Localization::format(assets, "modProfilesMenu.slotProfile", "profiles/<slot>", {{"slot", dirs.combinationKey}});
  m_profileInfoLabel->setText(Localization::format(
      assets,
      "modProfilesMenu.selectedProfileInfo",
      "Mods: <totalCount> (<nonLocalCount> non-local)<collectionLine>\nSave slot: <slot>",
      {{"totalCount", toString(profile.enabledModIds.size())},
          {"nonLocalCount", toString(nonLocalIds.size())},
          {"collectionLine", colInfo},
          {"slot", slotInfo}}));
}

void ModProfilesMenu::saveCurrentProfile() {
  auto& root = Root::singleton();
  auto assets = root.assets();

  String name = m_profileNameInput->getText().trim();
  if (name.empty()) {
    setStatus(Localization::getString(assets, "modProfilesMenu.enterNameFirst", "^orange;Enter a profile name first."));
    return;
  }

  auto allMods = m_profileManager->discoverMods(
      root.configuredAssetDirectories(), root.modDirectories(), root.disabledAssetSources());

  ModProfile profile;
  if (auto existing = m_profileManager->profileByName(name)) {
    profile.id = existing->id;
    profile.customSaveSlot = existing->customSaveSlot;
  } else {
    profile.id = Uuid().hex();
  }

  profile.name = name;
  profile.lastUsedEpoch = static_cast<int64_t>(Time::timeSinceEpoch());

  String colRaw = m_collectionInput->getText().trim();
  if (auto colId = SteamWorkshopClient::parseWorkshopId(colRaw))
    profile.steamCollectionId = *colId;

  profile.enabledModIds = ModProfileManager::extractEnabledModIds(allMods);
  profile.localOnlyModIds = ModProfileManager::extractLocalOnlyModIds(allMods);

  m_profileManager->upsertProfile(profile);
  m_profileManager->setActiveProfileId(profile.id);
  m_profileManager->setBootModSelection(profile.enabledModIds, root.disabledAssetSources());
  m_profileManager->save();

  refreshProfileList(profile.id);
  setStatus(Localization::format(
      assets,
      "modProfilesMenu.savedStatus",
      "Saved '<name>' (<count> mods)",
      {{"name", profile.name}, {"count", toString(profile.enabledModIds.size())}}));
}

void ModProfilesMenu::renameSelectedProfile() {
  size_t selected = m_profileList->selectedItem();
  if (selected == NPos || selected >= m_profiles.size())
    return;

  auto assets = Root::singleton().assets();
  String newName = m_profileNameInput->getText().trim();
  if (newName.empty()) {
    setStatus(Localization::getString(assets, "modProfilesMenu.enterNameFirst", "^orange;Enter a profile name first."));
    return;
  }

  try {
    auto renamed = m_profileManager->renameProfile(m_profiles[selected].id, newName);
    refreshProfileList(renamed.id);
    setStatus(Localization::format(
        assets, "modProfilesMenu.renamedStatus", "Renamed to '<name>'", {{"name", renamed.name}}));
  } catch (std::exception const& e) {
    setStatus(strf("^orange;{}", e.what()));
  }
}

void ModProfilesMenu::loadSelectedProfile() {
  size_t selected = m_profileList->selectedItem();
  if (selected == NPos || selected >= m_profiles.size())
    return;

  ModProfile profile = m_profiles[selected];
  auto& root = Root::singleton();
  try {
    auto allMods = m_profileManager->discoverMods(
        root.configuredAssetDirectories(), root.modDirectories(), root.disabledAssetSources());

    // Keep user's currently active local-only mods enabled alongside the profile's mods.
    StringSet targetEnabled = StringSet::from(profile.enabledModIds);
    for (auto const& mod : allMods) {
      if (mod.enabled && mod.isLocalOnly)
        targetEnabled.add(mod.id);
    }

    StringSet disabledPaths = ModProfileManager::computeDisabledPathsForModIds(allMods, targetEnabled);
    auto reloadResult = root.setDisabledAssetSources(disabledPaths);

    // Re-discover with updated enabled state and swap saves for all non-local mods.
    auto updatedMods = m_profileManager->discoverMods(
        root.configuredAssetDirectories(), root.modDirectories(), root.disabledAssetSources());
    StringList nonLocalIds = ModProfileManager::extractActiveNonLocalModIds(updatedMods);
    SaveDirectories saveDirs = m_profileManager->resolveSaveDirectories(nonLocalIds, profile.customSaveSlot);

    m_profileManager->recordCombinationLabel(saveDirs.combinationKey, profile.name, nonLocalIds);
    m_profileManager->setActiveProfileId(profile.id);
    m_profileManager->setBootModSelection(ModProfileManager::extractEnabledModIds(updatedMods), root.disabledAssetSources());
    m_profileManager->save();

    if (m_onProfileApplied)
      m_onProfileApplied(profile, saveDirs);

    refreshProfileList();
    setStatus(Localization::format(
        root.assets(),
        "modProfilesMenu.loadedStatus",
        "Loaded '<name>' in <ms>ms (<slot>)",
        {{"name", profile.name},
            {"ms", strf("{:.0f}", reloadResult.totalElapsedMs)},
            {"slot", saveDirs.combinationKey}}));
  } catch (std::exception const& e) {
    Logger::error("[xSB] ModProfilesMenu: Failed to load profile '{}', reloading with only base and xStarbound assets: {}",
        profile.name, e.what());
    GameObjectRegistry::cleanUpRegistry();
    root.reload(true);
    root.fullyLoad();
    setStatus(Localization::getString(root.assets(), "modsMenu.reloadError", "^red;Reload error (check log); mods not loaded"));
  }
}

void ModProfilesMenu::duplicateSelectedProfile() {
  size_t selected = m_profileList->selectedItem();
  if (selected == NPos || selected >= m_profiles.size())
    return;

  auto assets = Root::singleton().assets();
  String sourceId = m_profiles[selected].id;
  String requestedName = m_profileNameInput->getText().trim();
  try {
    auto res = m_profileManager->duplicateProfile(sourceId, requestedName);
    refreshProfileList(res.profile.id);
    if (res.copiedBytes >= 1024 * 1024) {
      double mb = static_cast<double>(res.copiedBytes) / (1024.0 * 1024.0);
      setStatus(Localization::format(
          assets,
          "modProfilesMenu.duplicatedStatusMb",
          "Duplicated '<name>' (<files> files, <mb> MB)",
          {{"name", res.profile.name}, {"files", toString(res.copiedFiles)}, {"mb", strf("{:.1f}", mb)}}));
    } else {
      setStatus(Localization::format(
          assets,
          "modProfilesMenu.duplicatedStatusFiles",
          "Duplicated '<name>' (<files> files)",
          {{"name", res.profile.name}, {"files", toString(res.copiedFiles)}}));
    }
  } catch (std::exception const& e) {
    Logger::warn("ModProfilesMenu: Failed to duplicate save profile: {}", e.what());
    setStatus(strf("^orange;{}", e.what()));
  }
}

void ModProfilesMenu::deleteSelectedProfile() {
  size_t selected = m_profileList->selectedItem();
  if (selected == NPos || selected >= m_profiles.size())
    return;

  auto assets = Root::singleton().assets();
  String name = m_profiles[selected].name;
  m_profileManager->deleteProfile(m_profiles[selected].id);
  m_profileManager->save();
  refreshProfileList();
  setStatus(Localization::format(
      assets, "modProfilesMenu.deletedStatus", "Deleted profile '<name>' (saves kept)", {{"name", name}}));
}

void ModProfilesMenu::syncSteamCollection() {
  auto& root = Root::singleton();
  auto assets = root.assets();

  String rawInput = m_collectionInput->getText().trim();
  auto collectionId = SteamWorkshopClient::parseWorkshopId(rawInput);
  if (!collectionId) {
    setStatus(Localization::getString(assets, "modProfilesMenu.invalidCollection", "^orange;Invalid Steam Collection ID/URL"));
    return;
  }

  setStatus(Localization::getString(assets, "modProfilesMenu.fetchingCollection", "Fetching Steam collection..."));
  auto fetchRes = SteamWorkshopClient::fetchCollectionItems(*collectionId);
  if (fetchRes.isLeft()) {
    Logger::warn("ModProfilesMenu: Steam collection sync failed: {}", fetchRes.left());
    setStatus(Localization::format(
        assets, "modProfilesMenu.syncFailed", "^red;Sync failed: <error>", {{"error", fetchRes.left()}}));
    return;
  }

  StringList const& childWorkshopIds = fetchRes.right();
  if (childWorkshopIds.empty()) {
    setStatus(Localization::getString(assets, "modProfilesMenu.collectionEmpty", "^orange;Collection returned 0 mods"));
    return;
  }

  auto ugcService = GuiContext::singleton().applicationController()->userGeneratedContentService();
  StringList searchRoots = root.configuredAssetDirectories();
  searchRoots.appendAll(root.modDirectories());
  auto steamWorkshopDirectory = root.configuration()->get("steamWorkshopDirectory");
  if (steamWorkshopDirectory.isType(Json::Type::String)) {
    auto customWs = steamWorkshopDirectory.toString();
    if (!customWs.empty())
      searchRoots.append(customWs);
  }

  StringList extraDirsToMount = root.modDirectories();
  size_t missingCount = 0;
  for (auto const& wid : childWorkshopIds) {
    auto foundDir = SteamWorkshopClient::findLocalWorkshopDirectory(
        wid, searchRoots, ugcService ? [&](String const& id) { return ugcService->contentDownloadDirectory(id); } : std::function<Maybe<String>(String const&)>{});
    if (foundDir) {
      if (!extraDirsToMount.contains(*foundDir) && !root.configuredAssetDirectories().contains(*foundDir))
        extraDirsToMount.append(*foundDir);
    } else {
      ++missingCount;
      if (ugcService) {
        ugcService->subscribeContent(wid);
        ugcService->requestContentDownload(wid, true);
      }
    }
  }

  String profileName = m_profileNameInput->getText().trim();
  if (profileName.empty()) {
    profileName = Localization::format(
        assets, "modProfilesMenu.defaultCollectionProfileName", "Steam Collection <id>", {{"id", *collectionId}});
  }

  ModProfile profile;
  if (auto existing = m_profileManager->profileByName(profileName)) {
    profile.id = existing->id;
    profile.customSaveSlot = existing->customSaveSlot;
  } else {
    profile.id = Uuid().hex();
  }

  profile.name = profileName;
  profile.steamCollectionId = *collectionId;
  profile.lastUsedEpoch = static_cast<int64_t>(Time::timeSinceEpoch());
  for (auto const& wid : childWorkshopIds)
    profile.enabledModIds.append(strf("steam:{}", wid));

  m_profileManager->upsertProfile(profile);
  m_profileManager->setActiveProfileId(profile.id);
  m_profileManager->save();

  // Apply mounted workshop mods granularly and swap saves.
  try {
    auto allMods = m_profileManager->discoverMods(
        root.configuredAssetDirectories(), extraDirsToMount, root.disabledAssetSources());
    StringSet targetEnabled = StringSet::from(profile.enabledModIds);
    for (auto const& mod : allMods) {
      if (mod.enabled && mod.isLocalOnly)
        targetEnabled.add(mod.id);
    }
    StringSet disabledPaths = ModProfileManager::computeDisabledPathsForModIds(allMods, targetEnabled);
    root.reloadModsGranular(extraDirsToMount, disabledPaths);

    SaveDirectories saveDirs = m_profileManager->resolveSaveDirectories(profile.enabledModIds, profile.customSaveSlot);
    m_profileManager->recordCombinationLabel(saveDirs.combinationKey, profile.name, profile.enabledModIds);
    m_profileManager->setBootModSelection(targetEnabled.values(), root.disabledAssetSources());
    m_profileManager->save();

    if (m_onProfileApplied)
      m_onProfileApplied(profile, saveDirs);

    refreshProfileList();
    auto refreshedAssets = root.assets();
    if (missingCount > 0) {
      setStatus(Localization::format(
          refreshedAssets,
          "modProfilesMenu.syncedMissingStatus",
          "Synced <count> mods (<missing> downloading/missing)",
          {{"count", toString(childWorkshopIds.size())}, {"missing", toString(missingCount)}}));
    } else {
      setStatus(Localization::format(
          refreshedAssets,
          "modProfilesMenu.syncedStatus",
          "Synced <count> mods -> <slot>",
          {{"count", toString(childWorkshopIds.size())}, {"slot", saveDirs.combinationKey}}));
    }
  } catch (std::exception const& e) {
    Logger::error("[xSB] ModProfilesMenu: Failed to reload Steam collection '{}', reloading with only base and xStarbound assets: {}",
        *collectionId, e.what());
    GameObjectRegistry::cleanUpRegistry();
    root.reload(true);
    root.fullyLoad();
    setStatus(Localization::getString(root.assets(), "modsMenu.reloadError", "^red;Reload error (check log); mods not loaded"));
  }
}

void ModProfilesMenu::toggleSaveIsolation() {
  bool isolated = m_isolateSavesCheckbox->isChecked();
  m_profileManager->setSaveIsolationEnabled(isolated);
  m_profileManager->save();

  auto& root = Root::singleton();
  auto allMods = m_profileManager->discoverMods(
      root.configuredAssetDirectories(), root.modDirectories(), root.disabledAssetSources());
  auto nonLocalIds = ModProfileManager::extractActiveNonLocalModIds(allMods);
  auto dirs = m_profileManager->resolveActiveSaveDirectories(nonLocalIds);
  if (m_onProfileApplied)
    m_onProfileApplied(ModProfile{}, dirs);

  updateSelectedDetails();
  auto assets = root.assets();
  setStatus(isolated
          ? Localization::getString(assets, "modProfilesMenu.isolationOnStatus", "Per-mod-combo save isolation ON")
          : Localization::getString(assets, "modProfilesMenu.isolationOffStatus", "Using shared legacy saves"));
}

void ModProfilesMenu::setStatus(String const& text) {
  if (m_statusLabel)
    m_statusLabel->setText(text);
}

} // namespace Star
