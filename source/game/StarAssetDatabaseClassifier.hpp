#ifndef STAR_ASSET_DATABASE_CLASSIFIER_HPP
#define STAR_ASSET_DATABASE_CLASSIFIER_HPP

#include "StarAssetDelta.hpp"

#include <cstdint>

namespace Star {

// Bitmask identifying which Root databases/caches must be invalidated for a given AssetDelta.
// Keeps database dependency classification decoupled from Root's locking logic.
enum class RootDatabaseFlag : uint64_t {
  None = 0,
  ObjectDatabase = 1ULL << 0,
  PlantDatabase = 1ULL << 1,
  ProjectileDatabase = 1ULL << 2,
  MonsterDatabase = 1ULL << 3,
  NpcDatabase = 1ULL << 4,
  StagehandDatabase = 1ULL << 5,
  VehicleDatabase = 1ULL << 6,
  PlayerFactory = 1ULL << 7,
  EntityFactory = 1ULL << 8,
  NameGenerator = 1ULL << 9,
  ItemDatabase = 1ULL << 10,
  MaterialDatabase = 1ULL << 11,
  TerrainDatabase = 1ULL << 12,
  BiomeDatabase = 1ULL << 13,
  LiquidsDatabase = 1ULL << 14,
  StatusEffectDatabase = 1ULL << 15,
  DamageDatabase = 1ULL << 16,
  ParticleDatabase = 1ULL << 17,
  EffectSourceDatabase = 1ULL << 18,
  FunctionDatabase = 1ULL << 19,
  TreasureDatabase = 1ULL << 20,
  DungeonDefinitions = 1ULL << 21,
  TilesetDatabase = 1ULL << 22,
  StatisticsDatabase = 1ULL << 23,
  EmoteProcessor = 1ULL << 24,
  SpeciesDatabase = 1ULL << 25,
  ImageMetadataDatabase = 1ULL << 26,
  VersioningDatabase = 1ULL << 27,
  QuestTemplateDatabase = 1ULL << 28,
  AiDatabase = 1ULL << 29,
  TechDatabase = 1ULL << 30,
  CodexDatabase = 1ULL << 31,
  BehaviorDatabase = 1ULL << 32,
  TenantDatabase = 1ULL << 33,
  DanceDatabase = 1ULL << 34,
  SpawnTypeDatabase = 1ULL << 35,
  RadioMessageDatabase = 1ULL << 36,
  CollectionDatabase = 1ULL << 37,
  ReloadListeners = 1ULL << 38,
  All = (1ULL << 39) - 1
};

using RootDatabaseMask = uint64_t;

inline constexpr RootDatabaseMask dbBit(RootDatabaseFlag flag) {
  return static_cast<RootDatabaseMask>(flag);
}

inline constexpr bool hasDbFlag(RootDatabaseMask mask, RootDatabaseFlag flag) {
  return (mask & dbBit(flag)) != 0;
}

class AssetDatabaseClassifier {
public:
  // Classifies an AssetDelta into the exact set of Root databases and listeners
  // that depend on the changed asset paths, including transitive database dependencies.
  static RootDatabaseMask classify(AssetDelta const& delta);

  // Classifies a single asset path into its direct Root database dependencies.
  static RootDatabaseMask classifyPath(String const& assetPath);

  // Expands direct flags to include transitive downstream database dependents
  // (e.g. ObjectDatabase -> ItemDatabase + EntityFactory).
  static RootDatabaseMask expandTransitiveDependencies(RootDatabaseMask directMask);

  // Counts how many Root database bits (excluding ReloadListeners) are set.
  static size_t countDirtyDatabases(RootDatabaseMask mask);

  // Formats human-readable names of dirty databases for logging/diagnostics.
  static StringList describeMask(RootDatabaseMask mask);
};

} // namespace Star

#endif
