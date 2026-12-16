#include "StarFile.hpp"
#include "StarImageMetadataDatabase.hpp"
#include "StarLogging.hpp"
#include "StarLua.hpp"
#include "StarPackedAssetSource.hpp"
#include "StarRoot.hpp"
#include "StarTime.hpp"

namespace Star {

JsonObject Root::readAssetSourceMetadata(String const& sourcePath) {
  if (File::isDirectory(sourcePath)) {
    for (char const* metaFile : {"_metadata", ".metadata"}) {
      String metaPath = File::relativeTo(sourcePath, metaFile);
      if (File::isFile(metaPath))
        return Json::parseJson(File::readFileString(metaPath)).toObject();
    }
    return {};
  }
  return PackedAssetSource(sourcePath, true).metadata();
}

StringSet Root::disabledAssetSources() {
  MutexLocker locker(m_modsMutex);
  return m_disabledAssetSources;
}

StringList Root::configuredAssetDirectories() const {
  return m_settings.assetDirectories;
}

StringList Root::modDirectories() {
  MutexLocker locker(m_modsMutex);
  return m_modDirectories;
}

void Root::resetDirtyDatabases(RootDatabaseMask dirtyMask, size_t& resetCount) {
  resetCount = 0;
  if ((dirtyMask & ~dbBit(RootDatabaseFlag::ReloadListeners)) == 0)
    return;

  // Lock ONLY dirty databases in the exact top-down dependency order from Root::reload()
  // to preserve deadlock freedom while keeping unaffected databases completely warm.
  MutexLocker entityFactoryLock(m_entityFactoryMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::EntityFactory));
  MutexLocker speciesDatabaseLock(m_speciesDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::SpeciesDatabase));
  MutexLocker itemDatabaseLock(m_itemDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::ItemDatabase));

  MutexLocker objectDatabaseLock(m_objectDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::ObjectDatabase));
  MutexLocker playerFactoryLock(m_playerFactoryMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::PlayerFactory));
  MutexLocker npcDatabaseLock(m_npcDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::NpcDatabase));
  MutexLocker stagehandDatabaseLock(m_stagehandDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::StagehandDatabase));
  MutexLocker vehicleDatabaseLock(m_vehicleDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::VehicleDatabase));
  MutexLocker monsterDatabaseLock(m_monsterDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::MonsterDatabase));
  MutexLocker plantDatabaseLock(m_plantDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::PlantDatabase));
  MutexLocker projectileDatabaseLock(m_projectileDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::ProjectileDatabase));

  MutexLocker biomeDatabaseLock(m_biomeDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::BiomeDatabase));
  MutexLocker dungeonDefinitionsLock(m_dungeonDefinitionsMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::DungeonDefinitions));
  MutexLocker tilesetDatabaseLock(m_tilesetDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::TilesetDatabase));
  MutexLocker statisticsDatabaseLock(m_statisticsDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::StatisticsDatabase));
  MutexLocker liquidsDatabaseLock(m_liquidsDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::LiquidsDatabase));
  MutexLocker materialDatabaseLock(m_materialDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::MaterialDatabase));

  MutexLocker damageDatabaseLock(m_damageDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::DamageDatabase));
  MutexLocker effectSourceDatabaseLock(m_effectSourceDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::EffectSourceDatabase));
  MutexLocker statusEffectDatabaseLock(m_statusEffectDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::StatusEffectDatabase));
  MutexLocker treasureDatabaseLock(m_treasureDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::TreasureDatabase));

  MutexLocker codexDatabaseLock(m_codexDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::CodexDatabase));
  MutexLocker behaviorDatabaseLock(m_behaviorDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::BehaviorDatabase));
  MutexLocker techDatabaseLock(m_techDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::TechDatabase));
  MutexLocker aiDatabaseLock(m_aiDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::AiDatabase));
  MutexLocker questTemplateDatabaseLock(m_questTemplateDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::QuestTemplateDatabase));
  MutexLocker emoteProcessorLock(m_emoteProcessorMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::EmoteProcessor));
  MutexLocker terrainDatabaseLock(m_terrainDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::TerrainDatabase));
  MutexLocker particleDatabaseLock(m_particleDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::ParticleDatabase));
  MutexLocker versioningDatabaseLock(m_versioningDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::VersioningDatabase));
  MutexLocker functionDatabaseLock(m_functionDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::FunctionDatabase));
  MutexLocker imageMetadataDatabaseLock(m_imageMetadataDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::ImageMetadataDatabase));
  MutexLocker tenantDatabaseLock(m_tenantDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::TenantDatabase));
  MutexLocker nameGeneratorLock(m_nameGeneratorMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::NameGenerator));
  MutexLocker danceDatabaseLock(m_danceDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::DanceDatabase));
  MutexLocker spawnTypeDatabaseLock(m_spawnTypeDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::SpawnTypeDatabase));
  MutexLocker radioMessageDatabaseLock(m_radioMessageDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::RadioMessageDatabase));
  MutexLocker collectionDatabaseLock(m_collectionDatabaseMutex, hasDbFlag(dirtyMask, RootDatabaseFlag::CollectionDatabase));

  auto resetIfDirty = [&](RootDatabaseFlag flag, auto& ptr) {
    if (hasDbFlag(dirtyMask, flag) && ptr) {
      ptr.reset();
      ++resetCount;
    }
  };

  resetIfDirty(RootDatabaseFlag::EntityFactory, m_entityFactory);
  resetIfDirty(RootDatabaseFlag::SpeciesDatabase, m_speciesDatabase);
  resetIfDirty(RootDatabaseFlag::ItemDatabase, m_itemDatabase);
  resetIfDirty(RootDatabaseFlag::ObjectDatabase, m_objectDatabase);
  resetIfDirty(RootDatabaseFlag::PlayerFactory, m_playerFactory);
  resetIfDirty(RootDatabaseFlag::NpcDatabase, m_npcDatabase);
  resetIfDirty(RootDatabaseFlag::StagehandDatabase, m_stagehandDatabase);
  resetIfDirty(RootDatabaseFlag::VehicleDatabase, m_vehicleDatabase);
  resetIfDirty(RootDatabaseFlag::MonsterDatabase, m_monsterDatabase);
  resetIfDirty(RootDatabaseFlag::PlantDatabase, m_plantDatabase);
  resetIfDirty(RootDatabaseFlag::ProjectileDatabase, m_projectileDatabase);
  resetIfDirty(RootDatabaseFlag::BiomeDatabase, m_biomeDatabase);
  resetIfDirty(RootDatabaseFlag::DungeonDefinitions, m_dungeonDefinitions);
  resetIfDirty(RootDatabaseFlag::TilesetDatabase, m_tilesetDatabase);
  resetIfDirty(RootDatabaseFlag::StatisticsDatabase, m_statisticsDatabase);
  resetIfDirty(RootDatabaseFlag::LiquidsDatabase, m_liquidsDatabase);
  resetIfDirty(RootDatabaseFlag::MaterialDatabase, m_materialDatabase);
  resetIfDirty(RootDatabaseFlag::DamageDatabase, m_damageDatabase);
  resetIfDirty(RootDatabaseFlag::EffectSourceDatabase, m_effectSourceDatabase);
  resetIfDirty(RootDatabaseFlag::StatusEffectDatabase, m_statusEffectDatabase);
  resetIfDirty(RootDatabaseFlag::TreasureDatabase, m_treasureDatabase);
  resetIfDirty(RootDatabaseFlag::CodexDatabase, m_codexDatabase);
  resetIfDirty(RootDatabaseFlag::BehaviorDatabase, m_behaviorDatabase);
  resetIfDirty(RootDatabaseFlag::TechDatabase, m_techDatabase);
  resetIfDirty(RootDatabaseFlag::AiDatabase, m_aiDatabase);
  resetIfDirty(RootDatabaseFlag::QuestTemplateDatabase, m_questTemplateDatabase);
  resetIfDirty(RootDatabaseFlag::EmoteProcessor, m_emoteProcessor);
  resetIfDirty(RootDatabaseFlag::TerrainDatabase, m_terrainDatabase);
  resetIfDirty(RootDatabaseFlag::ParticleDatabase, m_particleDatabase);
  resetIfDirty(RootDatabaseFlag::VersioningDatabase, m_versioningDatabase);
  resetIfDirty(RootDatabaseFlag::FunctionDatabase, m_functionDatabase);
  if (hasDbFlag(dirtyMask, RootDatabaseFlag::ImageMetadataDatabase) && m_imageMetadataDatabase) {
    m_imageMetadataDatabase->cleanup(true);
    m_imageMetadataDatabase.reset();
    ++resetCount;
  }
  resetIfDirty(RootDatabaseFlag::TenantDatabase, m_tenantDatabase);
  resetIfDirty(RootDatabaseFlag::NameGenerator, m_nameGenerator);
  resetIfDirty(RootDatabaseFlag::DanceDatabase, m_danceDatabase);
  resetIfDirty(RootDatabaseFlag::SpawnTypeDatabase, m_spawnTypeDatabase);
  resetIfDirty(RootDatabaseFlag::RadioMessageDatabase, m_radioMessageDatabase);
  resetIfDirty(RootDatabaseFlag::CollectionDatabase, m_collectionDatabase);
}

Root::GranularReloadResult Root::reloadModsGranular(
    StringList modDirectories, StringSet disabledAssetSources, bool checkFilesystem, bool disableAll) {
  auto startSeconds = Time::monotonicTime();
  GranularReloadResult result;

  StringList scanDirectories = m_settings.assetDirectories;
  {
    MutexLocker locker(m_modsMutex);
    if (!disableAll) {
      m_modDirectories = std::move(modDirectories);
      m_disabledAssetSources = std::move(disabledAssetSources);
      scanDirectories.appendAll(m_modDirectories);
    }
  }

  AssetsPtr currentAssets;
  {
    MutexLocker locker(m_assetsMutex);
    currentAssets = m_assets;
  }

  if (!currentAssets) {
    result.totalElapsedMs = (Time::monotonicTime() - startSeconds) * 1000.0;
    return result;
  }

  StringSet disabledCopy = this->disabledAssetSources();
  StringList resolvedSources = scanForAssetSources(scanDirectories, disabledCopy, disableAll);

  result.assetDelta = currentAssets->applySourceDelta(resolvedSources, checkFilesystem);
  currentAssets->setLoadedOnlyBase(disableAll);
  if (result.assetDelta.empty()) {
    result.totalElapsedMs = (Time::monotonicTime() - startSeconds) * 1000.0;
    return result;
  }

  result.dirtyDatabaseMask = AssetDatabaseClassifier::classify(result.assetDelta);
  GameObjectRegistry::cleanUpRegistry();
  resetDirtyDatabases(result.dirtyDatabaseMask, result.resetDatabaseCount);
  GameObjectRegistry::cleanUpRegistry();

  if (hasDbFlag(result.dirtyDatabaseMask, RootDatabaseFlag::ReloadListeners)) {
    m_reloadListeners.trigger();
    result.triggeredReloadListeners = true;
  }

  result.totalElapsedMs = (Time::monotonicTime() - startSeconds) * 1000.0;
  Logger::info("Root: Granular mod reload finished in {:.2f} ms (+{} / -{} mods, {} affected assets, {} databases invalidated [{}], listeners={})",
      result.totalElapsedMs,
      result.assetDelta.addedSources.size(),
      result.assetDelta.removedSources.size(),
      result.assetDelta.affectedPaths.size(),
      result.resetDatabaseCount,
      AssetDatabaseClassifier::describeMask(result.dirtyDatabaseMask).join(", "),
      result.triggeredReloadListeners ? "triggered" : "skipped");
  return result;
}

Root::GranularReloadResult Root::setDisabledAssetSources(StringSet disabledAssetSources) {
  return reloadModsGranular(modDirectories(), std::move(disabledAssetSources), true);
}

Root::GranularReloadResult Root::reloadOnlyBase() {
  return reloadModsGranular(modDirectories(), StringSet{}, true, true);
}

Root::GranularReloadResult Root::reloadModsFromFilesystem() {
  return reloadModsGranular(modDirectories(), disabledAssetSources(), true);
}

Root::GranularReloadResult Root::reloadSingleAssetSource(String const& sourcePath) {
  auto startSeconds = Time::monotonicTime();
  GranularReloadResult result;

  AssetsPtr currentAssets;
  {
    MutexLocker locker(m_assetsMutex);
    currentAssets = m_assets;
  }
  if (!currentAssets)
    return result;

  result.assetDelta = currentAssets->reloadAssetSource(sourcePath);
  if (result.assetDelta.empty())
    return result;

  result.dirtyDatabaseMask = AssetDatabaseClassifier::classify(result.assetDelta);
  GameObjectRegistry::cleanUpRegistry();
  resetDirtyDatabases(result.dirtyDatabaseMask, result.resetDatabaseCount);
  GameObjectRegistry::cleanUpRegistry();

  if (hasDbFlag(result.dirtyDatabaseMask, RootDatabaseFlag::ReloadListeners)) {
    m_reloadListeners.trigger();
    result.triggeredReloadListeners = true;
  }

  result.totalElapsedMs = (Time::monotonicTime() - startSeconds) * 1000.0;
  return result;
}

} // namespace Star
