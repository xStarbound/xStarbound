#include "StarModProfilesMenu.hpp"
#include "StarAssets.hpp"
#include "StarButtonWidget.hpp"
#include "StarConfiguration.hpp"
#include "StarGuiContext.hpp"
#include "StarGuiReader.hpp"
#include "StarLabelWidget.hpp"
#include "StarListWidget.hpp"
#include "StarLogging.hpp"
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
      label = strf("^green;*^reset; {}", p.name);
      activeIdx = i;
    }
    if (selectProfileId && p.id == *selectProfileId)
      requestedIdx = i;
    if (p.steamCollectionId)
      label += " [Steam]";
    item->fetchChild<LabelWidget>("name")->setText(label);
  }

  m_lastSelectedIndex = NPos;
  size_t selectIdx = requestedIdx != NPos ? requestedIdx : activeIdx;
  if (selectIdx != NPos)
    m_profileList->setSelected(selectIdx);
  updateSelectedDetails();
}

void ModProfilesMenu::updateSelectedDetails() {
  size_t selected = m_profileList->selectedItem();
  bool hasSelection = (selected != NPos && selected < m_profiles.size());
  m_loadProfileButton->setEnabled(hasSelection);
  if (m_renameProfileButton)
    m_renameProfileButton->setEnabled(hasSelection);
  if (m_duplicateProfileButton)
    m_duplicateProfileButton->setEnabled(hasSelection);
  m_deleteProfileButton->setEnabled(hasSelection);

  if (!hasSelection) {
    auto& root = Root::singleton();
    auto allMods = m_profileManager->discoverMods(
        root.configuredAssetDirectories(), root.modDirectories(), root.disabledAssetSources());
    auto nonLocalIds = ModProfileManager::extractActiveNonLocalModIds(allMods);
    auto dirs = m_profileManager->resolveActiveSaveDirectories(nonLocalIds);
    size_t enabledCount = 0;
    for (auto const& m : allMods) {
      if (!m.isCore && m.enabled)
        ++enabledCount;
    }
    String slotInfo = dirs.usesLegacyRoot ? "storage/ (default)" : strf("profiles/{}", dirs.combinationKey);
    m_profileInfoLabel->setText(strf("Active: {} mods ({} non-local)\nSave: {}\nEnter a name & click Save List.",
        enabledCount, nonLocalIds.size(), slotInfo));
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

  String colInfo = profile.steamCollectionId ? strf("\nCollection: #{}", *profile.steamCollectionId) : "";
  String slotInfo = dirs.usesLegacyRoot ? "storage/ (legacy)" : strf("profiles/{}", dirs.combinationKey);
  m_profileInfoLabel->setText(strf("Mods: {} ({} non-local){}\nSave slot: {}",
      profile.enabledModIds.size(), nonLocalIds.size(), colInfo, slotInfo));
}

void ModProfilesMenu::saveCurrentProfile() {
  String name = m_profileNameInput->getText().trim();
  if (name.empty()) {
    setStatus("^orange;Enter a profile name first.");
    return;
  }

  auto& root = Root::singleton();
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
  setStatus(strf("Saved '{}' ({} mods)", profile.name, profile.enabledModIds.size()));
}

void ModProfilesMenu::renameSelectedProfile() {
  size_t selected = m_profileList->selectedItem();
  if (selected == NPos || selected >= m_profiles.size())
    return;

  String newName = m_profileNameInput->getText().trim();
  if (newName.empty()) {
    setStatus("^orange;Enter a profile name first.");
    return;
  }

  try {
    auto renamed = m_profileManager->renameProfile(m_profiles[selected].id, newName);
    refreshProfileList(renamed.id);
    setStatus(strf("Renamed to '{}'", renamed.name));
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
  setStatus(strf("Loaded '{}' in {:.0f}ms ({})", profile.name, reloadResult.totalElapsedMs, saveDirs.combinationKey));
}

void ModProfilesMenu::duplicateSelectedProfile() {
  size_t selected = m_profileList->selectedItem();
  if (selected == NPos || selected >= m_profiles.size())
    return;

  String sourceId = m_profiles[selected].id;
  String requestedName = m_profileNameInput->getText().trim();
  try {
    auto res = m_profileManager->duplicateProfile(sourceId, requestedName);
    refreshProfileList(res.profile.id);
    if (res.copiedBytes >= 1024 * 1024) {
      double mb = static_cast<double>(res.copiedBytes) / (1024.0 * 1024.0);
      setStatus(strf("Duplicated '{}' ({} files, {:.1f} MB)", res.profile.name, res.copiedFiles, mb));
    } else {
      setStatus(strf("Duplicated '{}' ({} files)", res.profile.name, res.copiedFiles));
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

  String name = m_profiles[selected].name;
  m_profileManager->deleteProfile(m_profiles[selected].id);
  m_profileManager->save();
  refreshProfileList();
  setStatus(strf("Deleted profile '{}' (saves kept)", name));
}

void ModProfilesMenu::syncSteamCollection() {
  String rawInput = m_collectionInput->getText().trim();
  auto collectionId = SteamWorkshopClient::parseWorkshopId(rawInput);
  if (!collectionId) {
    setStatus("^orange;Invalid Steam Collection ID/URL");
    return;
  }

  setStatus("Fetching Steam collection...");
  auto fetchRes = SteamWorkshopClient::fetchCollectionItems(*collectionId);
  if (fetchRes.isLeft()) {
    Logger::warn("ModProfilesMenu: Steam collection sync failed: {}", fetchRes.left());
    setStatus(strf("^red;Sync failed: {}", fetchRes.left()));
    return;
  }

  StringList const& childWorkshopIds = fetchRes.right();
  if (childWorkshopIds.empty()) {
    setStatus("^orange;Collection returned 0 mods");
    return;
  }

  auto& root = Root::singleton();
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
  if (profileName.empty())
    profileName = strf("Steam Collection {}", *collectionId);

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
  if (missingCount > 0)
    setStatus(strf("Synced {} mods ({} downloading/missing)", childWorkshopIds.size(), missingCount));
  else
    setStatus(strf("Synced {} mods -> {}", childWorkshopIds.size(), saveDirs.combinationKey));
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
  setStatus(isolated ? "Per-mod-combo save isolation ON" : "Using shared legacy saves");
}

void ModProfilesMenu::setStatus(String const& text) {
  if (m_statusLabel)
    m_statusLabel->setText(text);
}

} // namespace Star
