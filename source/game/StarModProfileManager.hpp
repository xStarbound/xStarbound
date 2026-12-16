#ifndef STAR_MOD_PROFILE_MANAGER_HPP
#define STAR_MOD_PROFILE_MANAGER_HPP

#include "StarJson.hpp"
#include "StarMaybe.hpp"
#include "StarSet.hpp"
#include "StarString.hpp"

#include <cstdint>

namespace Star {

STAR_CLASS(ModProfileManager);

// Metadata & state of a discovered mod source (enabled or disabled).
struct ModEntry {
  String id;             // Canonical ID: "steam:<workshopId>" or "mod:<name>" or "path:<stem>"
  String sourcePath;     // Filesystem path to directory or .pak
  String name;
  String friendlyName;
  String author;
  String version;
  String description;
  String link;
  String icon;
  Maybe<String> workshopId;
  bool isCore = false;
  bool enabled = true;
  bool isLocalOnly = false;
  bool localOnlyAutoDetected = false;
};

// A named modpack / profile that can optionally sync with a Steam Workshop collection.
struct ModProfile {
  String id;
  String name;
  StringList enabledModIds;
  StringList localOnlyModIds;
  Maybe<String> steamCollectionId;
  Maybe<String> customSaveSlot;
  int64_t lastUsedEpoch = 0;

  Json toJson() const;
  static ModProfile fromJson(Json const& json);
};

// Resolved player and universe save directories for a given non-local mod combination.
struct SaveDirectories {
  String combinationKey;
  String playerDirectory;
  String universeDirectory;
  bool usesLegacyRoot = false;
};

// Result of duplicating a saved profile together with its player/universe save files.
struct DuplicateProfileResult {
  ModProfile profile;
  SaveDirectories saveDirectories;
  size_t copiedFiles = 0;
  uint64_t copiedBytes = 0;
};

// Manages mod discovery, local-only vs gameplay mod classification, named modpacks/profiles,
// Steam collection bindings, and deterministic per-mod-combination save directory resolution.
class ModProfileManager {
public:
  explicit ModProfileManager(String const& storageRootDir);

  String const& storageRoot() const;
  String profilesFilePath() const;

  // Persists / reloads modprofiles.json under storageRoot().
  void load();
  void save() const;

  // Discovers all asset sources across configured + extra mod directories without recursively
  // scanning untouched directories when possible.
  // Set inspectLocalOnly=false during early boot before Root::assets() is initialized.
  List<ModEntry> discoverMods(
      StringList const& assetDirectories,
      StringList const& extraModDirectories,
      StringSet const& disabledSourcePaths,
      bool inspectLocalOnly = true) const;

  // Canonical ID helper: prefers "steam:<workshopId>" so local mirrors and Steam UGC match identically.
  static String canonicalModId(String const& sourcePath, JsonObject const& metadata, Maybe<String> const& workshopId);

  // Returns true if a mod declares itself client-side/local-only in metadata or only touches client-only assets.
  static bool isModLocalOnlyByMetadataOrAssets(
      String const& sourcePath,
      JsonObject const& metadata,
      Maybe<StringList> const& preloadedAssetPaths = {});

  // Computes a deterministic key from sorted, deduplicated non-local mod IDs ("vanilla" or "combo_<16hex>").
  static String computeModCombinationKey(StringList const& nonLocalModIds);

  // On first launch with existing legacy saves (<storage>/player, <storage>/universe), binds the
  // user's initial non-local mod combination to the legacy root so existing saves stay untouched and accessible.
  void bindInitialLegacyCombination(StringList const& initialNonLocalModIds);

  // Resolves player & universe save directories for the given set of active non-local mod IDs.
  SaveDirectories resolveSaveDirectories(
      StringList const& nonLocalModIds,
      Maybe<String> const& customSaveSlot = {}) const;

  // Resolves save directories for the currently active profile (honoring any customSaveSlot)
  // or falls back to resolving from activeNonLocalModIds when no profile is active.
  SaveDirectories resolveActiveSaveDirectories(StringList const& activeNonLocalModIds) const;

  // Resolves save directories for a specific saved profile.
  SaveDirectories resolveProfileSaveDirectories(ModProfile const& profile) const;

  // Extracts active non-local canonical mod IDs from a list of discovered ModEntries.
  static StringList extractActiveNonLocalModIds(List<ModEntry> const& mods);

  // Extracts all active (enabled, non-core) canonical mod IDs from a list of discovered ModEntries.
  static StringList extractEnabledModIds(List<ModEntry> const& mods);

  // Extracts all non-core local-only canonical mod IDs from a list of discovered ModEntries.
  static StringList extractLocalOnlyModIds(List<ModEntry> const& mods);

  // Computes the set of source paths that should be disabled to match a desired set of enabled canonical mod IDs.
  static StringSet computeDisabledPathsForModIds(List<ModEntry> const& allMods, StringSet const& enabledModIds);

  // Persisted boot mod list (so booting loads the user's chosen mod list / active profile
  // instead of auto-enabling arbitrary Steam Workshop subscriptions).
  bool hasBootModSelection() const;
  StringSet bootEnabledModIds() const;
  StringSet bootEnabledWorkshopIds() const;
  StringSet bootDisabledSourcePaths() const;
  void setBootModSelection(StringList enabledModIds, StringSet disabledSourcePaths = {});
  void clearBootModSelection();
  StringSet computeBootDisabledPaths(List<ModEntry> const& allMods) const;

  // Profile management.
  List<ModProfile> profiles() const;
  Maybe<ModProfile> profileById(String const& id) const;
  Maybe<ModProfile> profileByName(String const& name) const;
  String activeProfileId() const;
  void setActiveProfileId(String const& id);
  void upsertProfile(ModProfile profile);
  bool deleteProfile(String const& id);

  // Renames an existing profile in-place while preserving its ID, mod list, and customSaveSlot.
  ModProfile renameProfile(String const& id, String const& newName);

  // Duplicates a saved profile together with its player/universe save files into a new independent slot.
  DuplicateProfileResult duplicateProfile(String const& sourceProfileId, Maybe<String> const& requestedName = {});

  // Updates the active save/profile's mod list in-place so enabling/disabling mods keeps the
  // current save directory instead of isolating into a new empty mod-combination save slot.
  pair<ModProfile, SaveDirectories> updateActiveSaveModList(
      StringList const& enabledModIds,
      StringList const& localOnlyModIds,
      StringList const& nonLocalModIds,
      SaveDirectories const& currentSaveDirs);

  // Per-mod user overrides for local-only (client-side) classification.
  void setLocalOnlyOverride(String const& modId, bool localOnly);
  Maybe<bool> localOnlyOverride(String const& modId) const;

  bool saveIsolationEnabled() const;
  void setSaveIsolationEnabled(bool enabled);

  Maybe<String> legacyCombinationKey() const;

  // Records human-readable metadata for a seen mod combination so users can inspect save slots.
  void recordCombinationLabel(String const& combinationKey, String const& label, StringList const& nonLocalModIds);

private:
  String m_storageRoot;
  bool m_saveIsolationEnabled = true;
  Maybe<String> m_legacyCombinationKey;
  String m_activeProfileId;
  Maybe<StringList> m_bootEnabledModIds;
  StringSet m_bootDisabledSourcePaths;
  List<ModProfile> m_profiles;
  StringMap<bool> m_localOnlyOverrides;
  JsonObject m_combinationMetadata;
};

} // namespace Star

#endif
