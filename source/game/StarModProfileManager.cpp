#include "StarModProfileManager.hpp"
#include "StarAssets.hpp"
#include "StarDirectoryAssetSource.hpp"
#include "StarEncode.hpp"
#include "StarFile.hpp"
#include "StarJsonExtra.hpp"
#include "StarLocalization.hpp"
#include "StarLogging.hpp"
#include "StarPackedAssetSource.hpp"
#include "StarRoot.hpp"
#include "StarSha256.hpp"
#include "StarSteamWorkshopClient.hpp"
#include "StarTime.hpp"
#include "StarUuid.hpp"

#include <vector>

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

StringList deduplicateModIds(StringList const& ids) {
  StringList out;
  StringSet seen;
  for (auto const& id : ids) {
    if (!id.empty() && !seen.contains(id)) {
      seen.add(id);
      out.append(id);
    }
  }
  return out;
}

String normalizePathForCompare(String const& path) {
  String cur = path;
  StringList tail;
  while (!cur.empty() && !File::exists(cur)) {
    String base = File::baseName(cur);
    String parent = File::dirName(cur);
    if (parent == cur || base.empty())
      break;
    tail.append(base);
    cur = parent;
  }
  String resolved = File::exists(cur) ? File::fullPath(cur) : cur;
  for (size_t i = tail.size(); i > 0; --i)
    resolved = File::relativeTo(resolved, tail[i - 1]);
  resolved = resolved.replace("\\", "/").trimEnd("/");
#ifdef STAR_SYSTEM_WINDOWS
  resolved = resolved.toLower();
#endif
  return resolved;
}

bool pathsOverlap(String const& a, String const& b) {
  String normA = normalizePathForCompare(a);
  String normB = normalizePathForCompare(b);
  if (normA == normB)
    return true;
  if (normA.beginsWith(normB + "/") || normB.beginsWith(normA + "/"))
    return true;
  return false;
}

void copyFileBuffered(String const& srcPath, String const& dstPath, uint64_t& copiedBytes) {
  auto src = File::open(srcPath, IOMode::Read);
  auto dst = File::open(dstPath, IOMode::Write | IOMode::Truncate);
  std::vector<char> buffer(256 * 1024);
  while (!src->atEnd()) {
    size_t readLen = src->read(buffer.data(), buffer.size());
    if (readLen == 0)
      break;
    dst->writeFull(buffer.data(), readLen);
    copiedBytes += readLen;
  }
}

void copyDirectoryRecursive(String const& srcDir, String const& dstDir, size_t& copiedFiles, uint64_t& copiedBytes) {
  File::makeDirectoryRecursive(dstDir);
  if (!File::isDirectory(srcDir))
    return;

  for (auto const& entry : File::dirList(srcDir, true)) {
    if (entry.first == "universe.lock" || entry.first.endsWith(".lock"))
      continue;
    String srcChild = File::relativeTo(srcDir, entry.first);
    String dstChild = File::relativeTo(dstDir, entry.first);
    if (entry.second) {
      copyDirectoryRecursive(srcChild, dstChild, copiedFiles, copiedBytes);
    } else if (File::isFile(srcChild)) {
      copyFileBuffered(srcChild, dstChild, copiedBytes);
      ++copiedFiles;
    }
  }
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
  bool explicitLegacySlot = false;
  bool explicitProfileDir = false;

  if (customSaveSlot && !customSaveSlot->empty()) {
    if (*customSaveSlot == "@legacy") {
      explicitLegacySlot = true;
      dirs.combinationKey = "default";
    } else if (customSaveSlot->beginsWith("@dir:")) {
      explicitProfileDir = true;
      dirs.combinationKey = sanitizeSlotName(customSaveSlot->substr(5));
    } else {
      explicitProfileDir = true;
      dirs.combinationKey = strf("slot_{}", sanitizeSlotName(*customSaveSlot));
    }
  } else {
    dirs.combinationKey = computeModCombinationKey(nonLocalModIds);
  }

  if (explicitLegacySlot || !m_saveIsolationEnabled
      || (!explicitProfileDir && m_legacyCombinationKey && dirs.combinationKey == *m_legacyCombinationKey)) {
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

SaveDirectories ModProfileManager::resolveActiveSaveDirectories(StringList const& activeNonLocalModIds) const {
  Maybe<String> activeCustomSlot;
  if (auto activeProfile = profileById(m_activeProfileId)) {
    if (activeProfile->customSaveSlot && !activeProfile->customSaveSlot->empty())
      activeCustomSlot = activeProfile->customSaveSlot;
  }
  return resolveSaveDirectories(activeNonLocalModIds, activeCustomSlot);
}

SaveDirectories ModProfileManager::resolveProfileSaveDirectories(ModProfile const& profile) const {
  StringSet localOnlySet = StringSet::from(profile.localOnlyModIds);
  StringList nonLocalIds;
  for (auto const& id : profile.enabledModIds) {
    if (!localOnlySet.contains(id) && !localOnlyOverride(id).value(false))
      nonLocalIds.append(id);
  }
  return resolveSaveDirectories(nonLocalIds, profile.customSaveSlot);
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

StringList ModProfileManager::extractLocalOnlyModIds(List<ModEntry> const& mods) {
  StringList ids;
  StringSet seen;
  for (auto const& mod : mods) {
    if (!mod.isCore && mod.isLocalOnly && !seen.contains(mod.id)) {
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

ModProfile ModProfileManager::renameProfile(String const& id, String const& newName) {
  String trimmed = newName.trim();
  if (trimmed.empty())
    throw StarException(Localization::getString("modProfilesMenu.enterNameFirst", "Enter a profile name first.").utf8());

  ModProfile* target = nullptr;
  for (auto& p : m_profiles) {
    if (p.id == id) {
      target = &p;
    } else if (p.name.equalsIgnoreCase(trimmed)) {
      throw StarException(Localization::format(
          "modProfilesMenu.errorProfileAlreadyExists", "Profile '<name>' already exists", {{"name", trimmed}}).utf8());
    }
  }
  if (!target)
    throw StarException(Localization::getString("modProfilesMenu.errorProfileNotFound", "Selected profile not found").utf8());

  target->name = trimmed;
  target->lastUsedEpoch = static_cast<int64_t>(Time::timeSinceEpoch());

  StringSet localOnlySet = StringSet::from(target->localOnlyModIds);
  StringList nonLocalIds;
  for (auto const& modId : target->enabledModIds) {
    if (!localOnlySet.contains(modId) && !localOnlyOverride(modId).value(false))
      nonLocalIds.append(modId);
  }
  SaveDirectories dirs = resolveSaveDirectories(nonLocalIds, target->customSaveSlot);
  recordCombinationLabel(dirs.combinationKey, target->name, nonLocalIds);
  save();

  return *target;
}

DuplicateProfileResult ModProfileManager::duplicateProfile(String const& sourceProfileId, Maybe<String> const& requestedName) {
  auto sourceProfile = profileById(sourceProfileId);
  if (!sourceProfile)
    throw StarException(Localization::getString("modProfilesMenu.errorSourceNotFound", "Source profile not found").utf8());

  if (!m_saveIsolationEnabled) {
    throw StarException(Localization::getString(
        "modProfilesMenu.errorEnableIsolationToDuplicate",
        "Enable 'Isolate saves per mod combo' first to duplicate saves").utf8());
  }

  StringSet localOnlySet = StringSet::from(sourceProfile->localOnlyModIds);
  StringList srcNonLocalIds;
  for (auto const& id : sourceProfile->enabledModIds) {
    if (!localOnlySet.contains(id) && !localOnlyOverride(id).value(false))
      srcNonLocalIds.append(id);
  }
  SaveDirectories srcDirs = resolveSaveDirectories(srcNonLocalIds, sourceProfile->customSaveSlot);

  // Pick a unique display name (honor requestedName if distinct and unused; otherwise append "(Copy)" / "(Copy N)").
  String newName;
  String trimmedReq = requestedName ? requestedName->trim() : String();
  if (!trimmedReq.empty() && !trimmedReq.equalsIgnoreCase(sourceProfile->name) && !profileByName(trimmedReq)) {
    newName = trimmedReq;
  } else {
    String baseName = (!trimmedReq.empty() && !trimmedReq.equalsIgnoreCase(sourceProfile->name)) ? trimmedReq : sourceProfile->name;
    String candidate = Localization::format("modProfilesMenu.copyNameFormat", "<name> (Copy)", {{"name", baseName}});
    if (!profileByName(candidate)) {
      newName = candidate;
    } else {
      for (int n = 2; n < 1000; ++n) {
        candidate = Localization::format(
            "modProfilesMenu.copyNameNumberedFormat", "<name> (Copy <n>)", {{"name", baseName}, {"n", toString(n)}});
        if (!profileByName(candidate)) {
          newName = candidate;
          break;
        }
      }
      if (newName.empty())
        newName = strf("{} ({})", baseName, Uuid().hex().substr(0, 6));
    }
  }

  // Pick a unique customSaveSlot that does not collide with any profile or existing directory on disk.
  String profilesRoot = File::relativeTo(m_storageRoot, "profiles");
  auto slotInUse = [&](String const& candidateSlot) -> bool {
    String key = strf("slot_{}", sanitizeSlotName(candidateSlot));
    if (File::exists(File::relativeTo(profilesRoot, key)))
      return true;
    for (auto const& p : m_profiles) {
      if (resolveProfileSaveDirectories(p).combinationKey == key)
        return true;
    }
    return false;
  };

  String baseSlot = sanitizeSlotName(newName);
  String chosenSlot;
  if (!slotInUse(baseSlot)) {
    chosenSlot = baseSlot;
  } else {
    String prefix = baseSlot.size() > 40 ? baseSlot.substr(0, 40) : baseSlot;
    for (int n = 2; n < 1000; ++n) {
      String candidate = strf("{}_{}", prefix, n);
      if (!slotInUse(candidate)) {
        chosenSlot = candidate;
        break;
      }
    }
    if (chosenSlot.empty())
      chosenSlot = strf("copy_{}", Uuid().hex().substr(0, 12));
  }

  SaveDirectories dstDirs = resolveSaveDirectories(srcNonLocalIds, chosenSlot);
  if (pathsOverlap(srcDirs.playerDirectory, dstDirs.playerDirectory)
      || pathsOverlap(srcDirs.universeDirectory, dstDirs.universeDirectory)) {
    throw StarException(Localization::getString(
        "modProfilesMenu.errorOverlappingSaveDir",
        "Refusing to duplicate save into an overlapping directory").utf8());
  }

  String dstProfileRoot = File::relativeTo(profilesRoot, dstDirs.combinationKey);
  size_t copiedFiles = 0;
  uint64_t copiedBytes = 0;
  try {
    copyDirectoryRecursive(srcDirs.playerDirectory, dstDirs.playerDirectory, copiedFiles, copiedBytes);
    copyDirectoryRecursive(srcDirs.universeDirectory, dstDirs.universeDirectory, copiedFiles, copiedBytes);
  } catch (...) {
    try {
      if (File::isDirectory(dstProfileRoot))
        File::removeDirectoryRecursive(dstProfileRoot);
    } catch (...) {
    }
    throw;
  }

  ModProfile copy;
  copy.id = Uuid().hex();
  copy.name = newName;
  copy.enabledModIds = deduplicateModIds(sourceProfile->enabledModIds);
  copy.localOnlyModIds = deduplicateModIds(sourceProfile->localOnlyModIds);
  copy.steamCollectionId = sourceProfile->steamCollectionId;
  copy.customSaveSlot = chosenSlot;
  copy.lastUsedEpoch = static_cast<int64_t>(Time::timeSinceEpoch());

  upsertProfile(copy);
  recordCombinationLabel(dstDirs.combinationKey, copy.name, srcNonLocalIds);
  save();

  Logger::info("ModProfileManager: Duplicated profile '{}' -> '{}' ({} files, {} bytes) into '{}'",
      sourceProfile->name, copy.name, copiedFiles, copiedBytes, dstDirs.combinationKey);

  return DuplicateProfileResult{std::move(copy), std::move(dstDirs), copiedFiles, copiedBytes};
}

pair<ModProfile, SaveDirectories> ModProfileManager::updateActiveSaveModList(
    StringList const& enabledModIds,
    StringList const& localOnlyModIds,
    StringList const& nonLocalModIds,
    SaveDirectories const& currentSaveDirs) {
  StringList dedupedEnabled = deduplicateModIds(enabledModIds);
  StringList dedupedLocalOnly = deduplicateModIds(localOnlyModIds);
  int64_t now = static_cast<int64_t>(Time::timeSinceEpoch());

  ModProfile profile;
  if (auto existing = profileById(m_activeProfileId)) {
    profile = *existing;
    profile.enabledModIds = std::move(dedupedEnabled);
    profile.localOnlyModIds = std::move(dedupedLocalOnly);
    profile.lastUsedEpoch = now;
    if (!profile.customSaveSlot || profile.customSaveSlot->empty()) {
      profile.customSaveSlot = currentSaveDirs.usesLegacyRoot
          ? String("@legacy")
          : strf("@dir:{}", currentSaveDirs.combinationKey);
    }
  } else {
    String baseName = currentSaveDirs.usesLegacyRoot
        ? Localization::getString("modProfilesMenu.defaultSaveProfileName", "Default Save")
        : String();
    if (baseName.empty()) {
      if (auto meta = m_combinationMetadata.ptr(currentSaveDirs.combinationKey)) {
        if (auto lbl = meta->optString("label"); lbl && !lbl->trim().empty())
          baseName = lbl->trim();
      }
    }
    if (baseName.empty()) {
      baseName = Localization::format(
          "modProfilesMenu.fallbackSaveProfileName", "Save (<slot>)", {{"slot", currentSaveDirs.combinationKey}});
    }

    String uniqueName = baseName;
    if (profileByName(uniqueName)) {
      for (int n = 2; n < 1000; ++n) {
        String candidate = strf("{} {}", baseName, n);
        if (!profileByName(candidate)) {
          uniqueName = candidate;
          break;
        }
      }
    }

    profile.id = Uuid().hex();
    profile.name = uniqueName;
    profile.enabledModIds = std::move(dedupedEnabled);
    profile.localOnlyModIds = std::move(dedupedLocalOnly);
    profile.customSaveSlot = currentSaveDirs.usesLegacyRoot
        ? String("@legacy")
        : strf("@dir:{}", currentSaveDirs.combinationKey);
    profile.lastUsedEpoch = now;
  }

  upsertProfile(profile);
  setActiveProfileId(profile.id);
  SaveDirectories targetDirs = resolveSaveDirectories(nonLocalModIds, profile.customSaveSlot);
  recordCombinationLabel(targetDirs.combinationKey, profile.name, nonLocalModIds);
  return {std::move(profile), std::move(targetDirs)};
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
