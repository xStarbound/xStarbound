#include "StarModProfileManager.hpp"
#include "StarAssets.hpp"
#include "StarDirectoryAssetSource.hpp"
#include "StarEncode.hpp"
#include "StarFile.hpp"
#include "StarJsonExtra.hpp"
#include "StarLogging.hpp"
#include "StarPackedAssetSource.hpp"
#include "StarRoot.hpp"
#include "StarSha256.hpp"
#include "StarSteamWorkshopClient.hpp"
#include "StarTime.hpp"

namespace Star {

namespace {

bool isCoreSourceName(String const& name) {
  return name == "base" || name == "xSBassets";
}

bool isClientOnlyAssetPath(String const& assetPath) {
  String lower = assetPath.toLower();
  if (lower == "/_metadata" || lower == "/.metadata")
    return true;
  if (lower.beginsWith("/rendering/")
      || lower.beginsWith("/interface/")
      || lower.beginsWith("/sfx/")
      || lower.beginsWith("/music/")
      || lower.beginsWith("/fonts/")
      || lower.beginsWith("/font/")
      || lower.beginsWith("/cursors/")
      || lower.beginsWith("/binds/")
      || lower.beginsWith("/cinematics/"))
    return true;
  if (lower == "/client.config" || lower.beginsWith("/client.config.patch")
      || lower == "/interface.config" || lower.beginsWith("/interface.config.patch"))
    return true;
  return false;
}

String bestDisplayName(JsonObject const& metadata, String const& sourcePath) {
  if (auto ptr = metadata.ptr("friendlyName"))
    return ptr->isType(Json::Type::String) ? ptr->toString() : ptr->repr();
  if (auto ptr = metadata.ptr("name"))
    return ptr->isType(Json::Type::String) ? ptr->toString() : ptr->repr();
  String baseName = File::baseName(sourcePath);
  if (baseName.contains("."))
    baseName.rextract(".");
  return baseName;
}

String sanitizeSlotName(String const& raw) {
  std::string out;
  for (char c : raw.utf8()) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')
      out.push_back(c);
    else if (c == ' ')
      out.push_back('_');
  }
  if (out.empty())
    return "custom";
  if (out.size() > 48)
    out.resize(48);
  return String(out);
}

} // namespace

Json ModProfile::toJson() const {
  JsonObject obj;
  obj["id"] = id;
  obj["name"] = name;
  obj["enabledModIds"] = jsonFromStringList(enabledModIds);
  obj["localOnlyModIds"] = jsonFromStringList(localOnlyModIds);
  if (steamCollectionId && !steamCollectionId->empty())
    obj["steamCollectionId"] = *steamCollectionId;
  if (customSaveSlot && !customSaveSlot->empty())
    obj["customSaveSlot"] = *customSaveSlot;
  obj["lastUsedEpoch"] = lastUsedEpoch;
  return obj;
}

ModProfile ModProfile::fromJson(Json const& json) {
  ModProfile p;
  p.id = json.getString("id", "");
  p.name = json.getString("name", "Unnamed Profile");
  if (auto arr = json.optArray("enabledModIds")) {
    for (auto const& v : *arr)
      if (v.isType(Json::Type::String))
        p.enabledModIds.append(v.toString());
  }
  if (auto arr = json.optArray("localOnlyModIds")) {
    for (auto const& v : *arr)
      if (v.isType(Json::Type::String))
        p.localOnlyModIds.append(v.toString());
  }
  if (auto col = json.optString("steamCollectionId")) {
    if (!col->empty())
      p.steamCollectionId = *col;
  }
  if (auto slot = json.optString("customSaveSlot")) {
    if (!slot->empty())
      p.customSaveSlot = *slot;
  }
  p.lastUsedEpoch = json.getInt("lastUsedEpoch", 0);
  return p;
}

ModProfileManager::ModProfileManager(String const& storageRootDir)
  : m_storageRoot(storageRootDir) {
  load();
}

String const& ModProfileManager::storageRoot() const {
  return m_storageRoot;
}

String ModProfileManager::profilesFilePath() const {
  return File::relativeTo(m_storageRoot, "modprofiles.json");
}

void ModProfileManager::load() {
  m_profiles.clear();
  m_localOnlyOverrides.clear();
  m_combinationMetadata.clear();
  m_legacyCombinationKey.reset();
  m_activeProfileId.clear();
  m_bootEnabledModIds.reset();
  m_bootDisabledSourcePaths.clear();
  m_saveIsolationEnabled = true;

  String path = profilesFilePath();
  if (!File::isFile(path))
    return;

  try {
    Json root = Json::parseJson(File::readFileString(path));
    m_saveIsolationEnabled = root.getBool("saveIsolationEnabled", true);
    m_activeProfileId = root.getString("activeProfileId", "");
    if (auto legacyKey = root.optString("legacyCombinationKey")) {
      if (!legacyKey->empty())
        m_legacyCombinationKey = *legacyKey;
    }
    if (auto bootIds = root.opt("bootEnabledModIds")) {
      if (bootIds->isType(Json::Type::Array))
        m_bootEnabledModIds = jsonToStringList(*bootIds);
    }
    if (auto bootDisabled = root.opt("bootDisabledSourcePaths")) {
      if (bootDisabled->isType(Json::Type::Array))
        m_bootDisabledSourcePaths = StringSet::from(jsonToStringList(*bootDisabled));
    }
    if (auto profilesArr = root.optArray("profiles")) {
      for (auto const& entry : *profilesArr) {
        auto profile = ModProfile::fromJson(entry);
        if (!profile.id.empty())
          m_profiles.append(std::move(profile));
      }
    }
    if (auto overrides = root.optObject("localOnlyOverrides")) {
      for (auto const& pair : *overrides)
        m_localOnlyOverrides[pair.first] = pair.second.toBool();
    }
    if (auto combos = root.optObject("combinationMetadata"))
      m_combinationMetadata = *combos;
  } catch (std::exception const& e) {
    Logger::warn("ModProfileManager: Failed to parse '{}': {}", path, e.what());
  }
}

void ModProfileManager::save() const {
  if (!File::isDirectory(m_storageRoot))
    File::makeDirectoryRecursive(m_storageRoot);

  JsonArray profilesArr;
  for (auto const& p : m_profiles)
    profilesArr.append(p.toJson());

  JsonObject overridesObj;
  for (auto const& pair : m_localOnlyOverrides)
    overridesObj[pair.first] = pair.second;

  JsonObject root;
  root["version"] = 1;
  root["saveIsolationEnabled"] = m_saveIsolationEnabled;
  root["activeProfileId"] = m_activeProfileId;
  if (m_legacyCombinationKey)
    root["legacyCombinationKey"] = *m_legacyCombinationKey;
  if (m_bootEnabledModIds)
    root["bootEnabledModIds"] = jsonFromStringList(*m_bootEnabledModIds);
  if (!m_bootDisabledSourcePaths.empty())
    root["bootDisabledSourcePaths"] = jsonFromStringList(m_bootDisabledSourcePaths.values().sorted());
  root["profiles"] = std::move(profilesArr);
  root["localOnlyOverrides"] = std::move(overridesObj);
  root["combinationMetadata"] = m_combinationMetadata;

  File::overwriteFileWithRename(Json(root).printJson(2, true), profilesFilePath());
}

String ModProfileManager::canonicalModId(String const& sourcePath, JsonObject const& metadata, Maybe<String> const& workshopId) {
  if (workshopId && !workshopId->empty())
    return strf("steam:{}", *workshopId);
  if (auto nameJson = metadata.ptr("name")) {
    String name = nameJson->isType(Json::Type::String) ? nameJson->toString() : nameJson->repr();
    if (!name.empty())
      return strf("mod:{}", name.toLower());
  }
  String stem = File::baseName(sourcePath);
  if (stem.contains("."))
    stem.rextract(".");
  return strf("path:{}", stem.toLower());
}

bool ModProfileManager::isModLocalOnlyByMetadataOrAssets(
    String const& sourcePath,
    JsonObject const& metadata,
    Maybe<StringList> const& preloadedAssetPaths) {
  // 1. Explicit metadata declarations take highest automatic precedence.
  for (char const* key : {"localOnly", "clientSide", "serverOptional"}) {
    if (auto v = metadata.ptr(key)) {
      if (v->isType(Json::Type::Bool))
        return v->toBool();
    }
  }

  // 2. Inspect asset paths: if every file belongs to strictly client-only directories
  //    (shaders, UI, audio, fonts, cursors, client.config), treat as local-only by default.
  try {
    StringList assetPaths;
    if (preloadedAssetPaths) {
      assetPaths = *preloadedAssetPaths;
    } else if (File::isDirectory(sourcePath)) {
      assetPaths = DirectoryAssetSource(sourcePath).assetPaths();
    } else if (sourcePath.endsWith(".pak") && File::isFile(sourcePath)) {
      assetPaths = PackedAssetSource(sourcePath).assetPaths();
    }

    if (assetPaths.empty())
      return false;

    for (auto const& p : assetPaths) {
      if (!isClientOnlyAssetPath(p))
        return false;
    }
    return true;
  } catch (StarException const&) {
    return false;
  }
}

List<ModEntry> ModProfileManager::discoverMods(
    StringList const& assetDirectories,
    StringList const& extraModDirectories,
    StringSet const& disabledSourcePaths,
    bool inspectLocalOnly) const {
  List<ModEntry> result;
  StringSet seenPaths;

  StringList allDirs = assetDirectories;
  allDirs.appendAll(extraModDirectories);

  for (auto const& directory : allDirs) {
    if (!File::isDirectory(directory))
      continue;

    for (auto const& entry : File::dirList(directory, true).sorted()) {
      if (entry.first.beginsWith(".") || entry.first.beginsWith("_"))
        continue;
      if (!entry.second && !entry.first.endsWith(".pak"))
        continue;

      String fullPath = File::relativeTo(directory, entry.first);
      if (seenPaths.contains(fullPath))
        continue;
      seenPaths.add(fullPath);

      JsonObject metadata;
      try {
        metadata = Root::readAssetSourceMetadata(fullPath);
      } catch (StarException const& e) {
        Logger::warn("ModProfileManager: Skipping unreadable asset source '{}': {}", fullPath, outputException(e, false));
        continue;
      }

      ModEntry mod;
      mod.sourcePath = fullPath;
      if (auto nameJson = metadata.ptr("name"))
        mod.name = nameJson->isType(Json::Type::String) ? nameJson->toString() : nameJson->repr();
      mod.friendlyName = bestDisplayName(metadata, fullPath);

      auto authorJson = metadata.value("author", "<n/a>");
      mod.author = authorJson.isType(Json::Type::String) ? authorJson.toString() : "<n/a>";

      auto versionJson = metadata.value("version", "<n/a>");
      mod.version = versionJson.isType(Json::Type::String)
          ? versionJson.toString()
          : ((versionJson.isType(Json::Type::Int) || versionJson.isType(Json::Type::Float)) ? versionJson.repr() : "<n/a>");

      auto descJson = metadata.value("description", "<n/a>");
      mod.description = descJson.isType(Json::Type::String) ? descJson.toString() : "<n/a>";

      auto linkJson = metadata.value("link", "");
      mod.link = linkJson.isType(Json::Type::String) ? linkJson.toString() : "";

      if (auto iconJson = metadata.ptr("icon")) {
        if (iconJson->isType(Json::Type::String))
          mod.icon = iconJson->toString();
      }

      mod.workshopId = SteamWorkshopClient::detectWorkshopId(fullPath, metadata);
      if (mod.link.empty() && mod.workshopId)
        mod.link = SteamWorkshopClient::workshopItemUrl(*mod.workshopId);

      mod.id = canonicalModId(fullPath, metadata, mod.workshopId);
      mod.isCore = isCoreSourceName(mod.name);
      mod.enabled = mod.isCore || !disabledSourcePaths.contains(fullPath);

      if (mod.isCore || !inspectLocalOnly) {
        mod.isLocalOnly = false;
        mod.localOnlyAutoDetected = false;
      } else if (auto overrideVal = m_localOnlyOverrides.ptr(mod.id)) {
        mod.isLocalOnly = *overrideVal;
        mod.localOnlyAutoDetected = false;
      } else {
        Maybe<StringList> preloadedPaths;
        if (auto rootPtr = Root::singletonPtr()) {
          if (auto assets = rootPtr->assets()) {
            try {
              if (assets->assetSources().contains(fullPath))
                preloadedPaths = assets->assetSourcePaths(fullPath);
            } catch (StarException const&) {
            }
          }
        }
        mod.localOnlyAutoDetected = isModLocalOnlyByMetadataOrAssets(fullPath, metadata, preloadedPaths);
        mod.isLocalOnly = mod.localOnlyAutoDetected;
      }

      result.append(std::move(mod));
    }
  }

  return result;
}

String ModProfileManager::computeModCombinationKey(StringList const& nonLocalModIds) {
  StringSet uniqueNormalized;
  for (auto const& id : nonLocalModIds) {
    String norm = id.trim().toLower();
    if (!norm.empty() && norm != "mod:base" && norm != "mod:xsbassets")
      uniqueNormalized.add(std::move(norm));
  }

  if (uniqueNormalized.empty())
    return "vanilla";

  StringList sorted = uniqueNormalized.values().sorted();
  Sha256Hasher hasher;
  for (auto const& id : sorted) {
    hasher.push(id);
    hasher.push("\n");
  }
  String hex = hexEncode(hasher.compute());
  return strf("combo_{}", hex.substr(0, 16));
}

void ModProfileManager::bindInitialLegacyCombination(StringList const& initialNonLocalModIds) {
  if (m_legacyCombinationKey)
    return;

  String legacyPlayerDir = File::relativeTo(m_storageRoot, "player");
  String legacyUniverseDir = File::relativeTo(m_storageRoot, "universe");
  if (File::isDirectory(legacyPlayerDir) || File::isDirectory(legacyUniverseDir)) {
    m_legacyCombinationKey = computeModCombinationKey(initialNonLocalModIds);
    recordCombinationLabel(*m_legacyCombinationKey, "Legacy / Initial Save", initialNonLocalModIds);
    Logger::info("ModProfileManager: Bound existing legacy saves to mod combination '{}'", *m_legacyCombinationKey);
    save();
  }
}

SaveDirectories ModProfileManager::resolveSaveDirectories(
    StringList const& nonLocalModIds,
    Maybe<String> const& customSaveSlot) const {
  SaveDirectories dirs;
  if (customSaveSlot && !customSaveSlot->empty())
    dirs.combinationKey = strf("slot_{}", sanitizeSlotName(*customSaveSlot));
  else
    dirs.combinationKey = computeModCombinationKey(nonLocalModIds);

  if (!m_saveIsolationEnabled || (m_legacyCombinationKey && dirs.combinationKey == *m_legacyCombinationKey)) {
    dirs.playerDirectory = File::relativeTo(m_storageRoot, "player");
    dirs.universeDirectory = File::relativeTo(m_storageRoot, "universe");
    dirs.usesLegacyRoot = true;
    return dirs;
  }

  String profileRoot = File::relativeTo(File::relativeTo(m_storageRoot, "profiles"), dirs.combinationKey);
  dirs.playerDirectory = File::relativeTo(profileRoot, "player");
  dirs.universeDirectory = File::relativeTo(profileRoot, "universe");
  dirs.usesLegacyRoot = false;
  return dirs;
}

StringList ModProfileManager::extractActiveNonLocalModIds(List<ModEntry> const& mods) {
  StringList ids;
  for (auto const& mod : mods) {
    if (mod.enabled && !mod.isCore && !mod.isLocalOnly)
      ids.append(mod.id);
  }
  return ids;
}

StringList ModProfileManager::extractEnabledModIds(List<ModEntry> const& mods) {
  StringList ids;
  StringSet seen;
  for (auto const& mod : mods) {
    if (mod.enabled && !mod.isCore && !seen.contains(mod.id)) {
      seen.add(mod.id);
      ids.append(mod.id);
    }
  }
  return ids;
}

StringSet ModProfileManager::computeDisabledPathsForModIds(List<ModEntry> const& allMods, StringSet const& enabledModIds) {
  StringSet disabled;
  for (auto const& mod : allMods) {
    if (mod.isCore)
      continue;
    if (!enabledModIds.contains(mod.id))
      disabled.add(mod.sourcePath);
  }
  return disabled;
}

bool ModProfileManager::hasBootModSelection() const {
  return m_bootEnabledModIds.isValid() || profileById(m_activeProfileId).isValid();
}

StringSet ModProfileManager::bootEnabledModIds() const {
  if (m_bootEnabledModIds)
    return StringSet::from(*m_bootEnabledModIds);
  if (auto activeProfile = profileById(m_activeProfileId))
    return StringSet::from(activeProfile->enabledModIds);
  return {};
}

StringSet ModProfileManager::bootEnabledWorkshopIds() const {
  StringSet workshopIds;
  for (auto const& modId : bootEnabledModIds()) {
    if (modId.beginsWith("steam:", String::CaseInsensitive)) {
      String wid = modId.substr(6).trim();
      if (!wid.empty())
        workshopIds.add(std::move(wid));
    }
  }
  return workshopIds;
}

StringSet ModProfileManager::bootDisabledSourcePaths() const {
  return m_bootDisabledSourcePaths;
}

void ModProfileManager::setBootModSelection(StringList enabledModIds, StringSet disabledSourcePaths) {
  StringList deduped;
  StringSet seen;
  for (auto const& id : enabledModIds) {
    if (!id.empty() && !seen.contains(id)) {
      seen.add(id);
      deduped.append(id);
    }
  }
  m_bootEnabledModIds = std::move(deduped);
  m_bootDisabledSourcePaths = std::move(disabledSourcePaths);
}

void ModProfileManager::clearBootModSelection() {
  m_bootEnabledModIds.reset();
  m_bootDisabledSourcePaths.clear();
}

StringSet ModProfileManager::computeBootDisabledPaths(List<ModEntry> const& allMods) const {
  if (!hasBootModSelection())
    return {};

  StringSet enabledIds = bootEnabledModIds();
  StringSet disabled;
  for (auto const& mod : allMods) {
    if (mod.isCore)
      continue;
    if (!enabledIds.contains(mod.id) || m_bootDisabledSourcePaths.contains(mod.sourcePath))
      disabled.add(mod.sourcePath);
  }
  return disabled;
}

List<ModProfile> ModProfileManager::profiles() const {
  return m_profiles;
}

Maybe<ModProfile> ModProfileManager::profileById(String const& id) const {
  for (auto const& p : m_profiles) {
    if (p.id == id)
      return p;
  }
  return {};
}

Maybe<ModProfile> ModProfileManager::profileByName(String const& name) const {
  for (auto const& p : m_profiles) {
    if (p.name.equalsIgnoreCase(name))
      return p;
  }
  return {};
}

String ModProfileManager::activeProfileId() const {
  return m_activeProfileId;
}

void ModProfileManager::setActiveProfileId(String const& id) {
  m_activeProfileId = id;
  for (auto& p : m_profiles) {
    if (p.id == id) {
      p.lastUsedEpoch = static_cast<int64_t>(Time::timeSinceEpoch());
      break;
    }
  }
}

void ModProfileManager::upsertProfile(ModProfile profile) {
  for (auto& existing : m_profiles) {
    if (existing.id == profile.id) {
      existing = std::move(profile);
      return;
    }
  }
  m_profiles.append(std::move(profile));
}

bool ModProfileManager::deleteProfile(String const& id) {
  for (size_t i = 0; i < m_profiles.size(); ++i) {
    if (m_profiles[i].id == id) {
      m_profiles.eraseAt(i);
      if (m_activeProfileId == id)
        m_activeProfileId.clear();
      return true;
    }
  }
  return false;
}

void ModProfileManager::setLocalOnlyOverride(String const& modId, bool localOnly) {
  m_localOnlyOverrides[modId] = localOnly;
}

Maybe<bool> ModProfileManager::localOnlyOverride(String const& modId) const {
  return m_localOnlyOverrides.maybe(modId);
}

bool ModProfileManager::saveIsolationEnabled() const {
  return m_saveIsolationEnabled;
}

void ModProfileManager::setSaveIsolationEnabled(bool enabled) {
  m_saveIsolationEnabled = enabled;
}

Maybe<String> ModProfileManager::legacyCombinationKey() const {
  return m_legacyCombinationKey;
}

void ModProfileManager::recordCombinationLabel(String const& combinationKey, String const& label, StringList const& nonLocalModIds) {
  JsonObject entry;
  entry["label"] = label;
  entry["nonLocalModIds"] = jsonFromStringList(nonLocalModIds);
  entry["updatedEpoch"] = static_cast<int64_t>(Time::timeSinceEpoch());
  m_combinationMetadata[combinationKey] = std::move(entry);
}

} // namespace Star
