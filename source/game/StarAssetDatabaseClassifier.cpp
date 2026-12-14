#include "StarAssetDatabaseClassifier.hpp"
#include "StarAssetPath.hpp"

namespace Star {

namespace {

bool isItemExtension(String const& ext) {
  static CaseInsensitiveStringSet const ItemExtensions = {
      "item", "liqitem", "matitem", "miningtool", "flashlight", "wiretool",
      "beamaxe", "tillingtool", "paintingbeamaxe", "harvestingtool",
      "inspectiontool", "head", "chest", "legs", "back", "currency",
      "consumable", "blueprint", "codex", "instrument", "thrownitem",
      "unlock", "activeitem", "augment", "recipe"};
  return ItemExtensions.contains(ext);
}

String stripPatchSuffix(String const& path) {
  String lower = path.toLower();
  if (lower.endsWith(".patch.lua"))
    return path.substr(0, path.size() - 10);
  if (lower.endsWith(".patch.pluto"))
    return path.substr(0, path.size() - 12);
  if (lower.endsWith(".patch"))
    return path.substr(0, path.size() - 6);
  if (lower.size() > 7) {
    char last = lower.utf8().back();
    if (last >= '0' && last <= '9' && lower.substr(0, lower.size() - 1).endsWith(".patch"))
      return path.substr(0, path.size() - 7);
  }
  return path;
}

} // namespace

RootDatabaseMask AssetDatabaseClassifier::classifyPath(String const& rawPath) {
  String path = stripPatchSuffix(rawPath);
  String lowerPath = path.toLower();
  String ext = AssetPath::extension(lowerPath);

  RootDatabaseMask mask = dbBit(RootDatabaseFlag::None);

  // Extension-based database mappings matching each Root database constructor.
  if (ext == "object")
    mask |= dbBit(RootDatabaseFlag::ObjectDatabase);
  if (isItemExtension(ext))
    mask |= dbBit(RootDatabaseFlag::ItemDatabase);
  if (ext == "codex")
    mask |= dbBit(RootDatabaseFlag::CodexDatabase);
  if (ext == "material" || ext == "matmod")
    mask |= dbBit(RootDatabaseFlag::MaterialDatabase);
  if (ext == "liquid")
    mask |= dbBit(RootDatabaseFlag::LiquidsDatabase);
  if (ext == "modularstem" || ext == "modularfoliage" || ext == "grass" || ext == "bush")
    mask |= dbBit(RootDatabaseFlag::PlantDatabase);
  if (ext == "projectile")
    mask |= dbBit(RootDatabaseFlag::ProjectileDatabase);
  if (ext == "monstertype" || ext == "monsterpart" || ext == "monsterskill" || ext == "monstercolors")
    mask |= dbBit(RootDatabaseFlag::MonsterDatabase);
  if (ext == "npctype")
    mask |= dbBit(RootDatabaseFlag::NpcDatabase);
  if (ext == "stagehand")
    mask |= dbBit(RootDatabaseFlag::StagehandDatabase);
  if (ext == "vehicle")
    mask |= dbBit(RootDatabaseFlag::VehicleDatabase);
  if (ext == "namesource")
    mask |= dbBit(RootDatabaseFlag::NameGenerator);
  if (ext == "terrain" || ext == "karstcaves" || ext == "wormcaves" || ext == "ridgeblocks")
    mask |= dbBit(RootDatabaseFlag::TerrainDatabase);
  if (ext == "biome" || ext == "weather")
    mask |= dbBit(RootDatabaseFlag::BiomeDatabase);
  if (ext == "statuseffect")
    mask |= dbBit(RootDatabaseFlag::StatusEffectDatabase);
  if (ext == "damage")
    mask |= dbBit(RootDatabaseFlag::DamageDatabase);
  if (ext == "particle")
    mask |= dbBit(RootDatabaseFlag::ParticleDatabase);
  if (ext == "effectsource")
    mask |= dbBit(RootDatabaseFlag::EffectSourceDatabase);
  if (ext == "functions" || ext == "2functions" || ext == "configfunctions")
    mask |= dbBit(RootDatabaseFlag::FunctionDatabase);
  if (ext == "treasurepools" || ext == "treasurechests")
    mask |= dbBit(RootDatabaseFlag::TreasureDatabase);
  if (ext == "dungeon")
    mask |= dbBit(RootDatabaseFlag::DungeonDefinitions);
  if (ext == "event" || ext == "achievement")
    mask |= dbBit(RootDatabaseFlag::StatisticsDatabase);
  if (ext == "species")
    mask |= dbBit(RootDatabaseFlag::SpeciesDatabase) | dbBit(RootDatabaseFlag::ReloadListeners);
  if (ext == "questtemplate")
    mask |= dbBit(RootDatabaseFlag::QuestTemplateDatabase);
  if (ext == "aimission")
    mask |= dbBit(RootDatabaseFlag::AiDatabase);
  if (ext == "tech")
    mask |= dbBit(RootDatabaseFlag::TechDatabase);
  if (ext == "behavior" || ext == "nodes")
    mask |= dbBit(RootDatabaseFlag::BehaviorDatabase);
  if (ext == "tenant")
    mask |= dbBit(RootDatabaseFlag::TenantDatabase);
  if (ext == "dance")
    mask |= dbBit(RootDatabaseFlag::DanceDatabase);
  if (ext == "spawntypes")
    mask |= dbBit(RootDatabaseFlag::SpawnTypeDatabase);
  if (ext == "radiomessages")
    mask |= dbBit(RootDatabaseFlag::RadioMessageDatabase);
  if (ext == "collection")
    mask |= dbBit(RootDatabaseFlag::CollectionDatabase);
  if (ext == "png" || ext == "frames")
    mask |= dbBit(RootDatabaseFlag::ImageMetadataDatabase) | dbBit(RootDatabaseFlag::ReloadListeners);
  if (ext == "lua" || ext == "pluto" || ext == "binds" || ext == "ttf" || ext == "otf"
      || ext == "frag" || ext == "vert" || ext == "glsl" || ext == "abc"
      || ext == "ogg" || ext == "wav" || ext == "cursor" || ext == "cinematic"
      || ext == "config")
    mask |= dbBit(RootDatabaseFlag::ReloadListeners);

  // Path-based config mappings for databases that read specific config files or directories.
  if (lowerPath == "/player.config")
    mask |= dbBit(RootDatabaseFlag::PlayerFactory) | dbBit(RootDatabaseFlag::ReloadListeners);
  else if (lowerPath == "/metamaterials.config")
    mask |= dbBit(RootDatabaseFlag::MaterialDatabase);
  else if (lowerPath == "/liquids.config")
    mask |= dbBit(RootDatabaseFlag::LiquidsDatabase);
  else if (lowerPath == "/rendering/optical_materials.config")
    mask |= dbBit(RootDatabaseFlag::MaterialDatabase) | dbBit(RootDatabaseFlag::LiquidsDatabase);
  else if (lowerPath == "/damage/elementaltypes.config")
    mask |= dbBit(RootDatabaseFlag::DamageDatabase);
  else if (lowerPath == "/emotes.config")
    mask |= dbBit(RootDatabaseFlag::EmoteProcessor);
  else if (lowerPath == "/codex.config")
    mask |= dbBit(RootDatabaseFlag::CodexDatabase);
  else if (lowerPath == "/ai/ai.config")
    mask |= dbBit(RootDatabaseFlag::AiDatabase);
  else if (lowerPath == "/names/profanityfilter.config")
    mask |= dbBit(RootDatabaseFlag::NameGenerator);
  else if (lowerPath == "/versioning.config" || lowerPath.beginsWith("/versioning/"))
    mask |= dbBit(RootDatabaseFlag::VersioningDatabase);
  else if (lowerPath.beginsWith("/tilesets/"))
    mask |= dbBit(RootDatabaseFlag::TilesetDatabase);
  else if (lowerPath == "/items/defaultparameters.config" || lowerPath == "/items/buildscripts/"
      || lowerPath.beginsWith("/items/buildscripts/") || lowerPath == "/defaultblueprints.config")
    mask |= dbBit(RootDatabaseFlag::ItemDatabase);
  else if (lowerPath == "/client.config" || lowerPath == "/interface.config"
      || lowerPath == "/celestial.config" || lowerPath == "/terrestrial_worlds.config"
      || lowerPath == "/sky.config" || lowerPath == "/lighting.config"
      || lowerPath.beginsWith("/rendering/") || lowerPath.beginsWith("/interface/")
      || lowerPath.beginsWith("/humanoid/") || lowerPath.beginsWith("/parallax/")
      || lowerPath.beginsWith("/cursors/") || lowerPath.beginsWith("/cinematics/"))
    mask |= dbBit(RootDatabaseFlag::ReloadListeners);

  // Domain-prefixed .config files inside mod folders (e.g. /items/..., /objects/..., /npcs/...).
  if (ext == "config") {
    if (lowerPath.beginsWith("/items/"))
      mask |= dbBit(RootDatabaseFlag::ItemDatabase);
    else if (lowerPath.beginsWith("/objects/"))
      mask |= dbBit(RootDatabaseFlag::ObjectDatabase);
    else if (lowerPath.beginsWith("/monsters/"))
      mask |= dbBit(RootDatabaseFlag::MonsterDatabase);
    else if (lowerPath.beginsWith("/npcs/"))
      mask |= dbBit(RootDatabaseFlag::NpcDatabase);
    else if (lowerPath.beginsWith("/dungeons/"))
      mask |= dbBit(RootDatabaseFlag::DungeonDefinitions);
    else if (lowerPath.beginsWith("/biomes/"))
      mask |= dbBit(RootDatabaseFlag::BiomeDatabase);
    else if (lowerPath.beginsWith("/species/"))
      mask |= dbBit(RootDatabaseFlag::SpeciesDatabase);
    else if (lowerPath.beginsWith("/quests/"))
      mask |= dbBit(RootDatabaseFlag::QuestTemplateDatabase);
    else if (lowerPath.beginsWith("/treasure/"))
      mask |= dbBit(RootDatabaseFlag::TreasureDatabase);
    else if (lowerPath.beginsWith("/tech/"))
      mask |= dbBit(RootDatabaseFlag::TechDatabase);
    else if (lowerPath.beginsWith("/stats/"))
      mask |= dbBit(RootDatabaseFlag::StatusEffectDatabase);
    else if (lowerPath.beginsWith("/projectiles/"))
      mask |= dbBit(RootDatabaseFlag::ProjectileDatabase);
    else if (lowerPath.beginsWith("/vehicles/"))
      mask |= dbBit(RootDatabaseFlag::VehicleDatabase);
    else if (lowerPath.beginsWith("/plants/"))
      mask |= dbBit(RootDatabaseFlag::PlantDatabase);
    else if (lowerPath.beginsWith("/tenants/"))
      mask |= dbBit(RootDatabaseFlag::TenantDatabase);
    else if (lowerPath.beginsWith("/stagehands/"))
      mask |= dbBit(RootDatabaseFlag::StagehandDatabase);
  }

  return mask;
}

RootDatabaseMask AssetDatabaseClassifier::expandTransitiveDependencies(RootDatabaseMask mask) {
  // Propagate dependencies bottom-up matching StarRoot::reload() lock ordering.
  if (hasDbFlag(mask, RootDatabaseFlag::ParticleDatabase))
    mask |= dbBit(RootDatabaseFlag::MaterialDatabase);

  if (hasDbFlag(mask, RootDatabaseFlag::FunctionDatabase)) {
    mask |= dbBit(RootDatabaseFlag::DamageDatabase)
        | dbBit(RootDatabaseFlag::EffectSourceDatabase)
        | dbBit(RootDatabaseFlag::StatusEffectDatabase)
        | dbBit(RootDatabaseFlag::TreasureDatabase)
        | dbBit(RootDatabaseFlag::BiomeDatabase);
  }

  if (hasDbFlag(mask, RootDatabaseFlag::MaterialDatabase)) {
    mask |= dbBit(RootDatabaseFlag::LiquidsDatabase)
        | dbBit(RootDatabaseFlag::ObjectDatabase)
        | dbBit(RootDatabaseFlag::BiomeDatabase)
        | dbBit(RootDatabaseFlag::DungeonDefinitions);
  }

  if (hasDbFlag(mask, RootDatabaseFlag::LiquidsDatabase)) {
    mask |= dbBit(RootDatabaseFlag::BiomeDatabase)
        | dbBit(RootDatabaseFlag::DungeonDefinitions);
  }

  if (hasDbFlag(mask, RootDatabaseFlag::ObjectDatabase) || hasDbFlag(mask, RootDatabaseFlag::CodexDatabase))
    mask |= dbBit(RootDatabaseFlag::ItemDatabase);

  if (hasDbFlag(mask, RootDatabaseFlag::ItemDatabase))
    mask |= dbBit(RootDatabaseFlag::SpeciesDatabase) | dbBit(RootDatabaseFlag::ReloadListeners);

  if (hasDbFlag(mask, RootDatabaseFlag::SpeciesDatabase))
    mask |= dbBit(RootDatabaseFlag::ReloadListeners);

  if (hasDbFlag(mask, RootDatabaseFlag::PlayerFactory)
      || hasDbFlag(mask, RootDatabaseFlag::MonsterDatabase)
      || hasDbFlag(mask, RootDatabaseFlag::ObjectDatabase)
      || hasDbFlag(mask, RootDatabaseFlag::ProjectileDatabase)
      || hasDbFlag(mask, RootDatabaseFlag::NpcDatabase)
      || hasDbFlag(mask, RootDatabaseFlag::VehicleDatabase)
      || hasDbFlag(mask, RootDatabaseFlag::VersioningDatabase)) {
    mask |= dbBit(RootDatabaseFlag::EntityFactory);
  }

  return mask;
}

RootDatabaseMask AssetDatabaseClassifier::classify(AssetDelta const& delta) {
  RootDatabaseMask mask = dbBit(RootDatabaseFlag::None);
  for (auto const& path : delta.affectedPaths)
    mask |= classifyPath(path);

  if (!delta.affectedFramesDirs.empty())
    mask |= dbBit(RootDatabaseFlag::ImageMetadataDatabase) | dbBit(RootDatabaseFlag::ReloadListeners);

  return expandTransitiveDependencies(mask);
}

size_t AssetDatabaseClassifier::countDirtyDatabases(RootDatabaseMask mask) {
  RootDatabaseMask dbOnly = mask & ~dbBit(RootDatabaseFlag::ReloadListeners);
  size_t count = 0;
  while (dbOnly) {
    count += (dbOnly & 1ULL);
    dbOnly >>= 1;
  }
  return count;
}

StringList AssetDatabaseClassifier::describeMask(RootDatabaseMask mask) {
  static const pair<RootDatabaseFlag, char const*> FlagNames[] = {
      {RootDatabaseFlag::EntityFactory, "EntityFactory"},
      {RootDatabaseFlag::SpeciesDatabase, "SpeciesDatabase"},
      {RootDatabaseFlag::ItemDatabase, "ItemDatabase"},
      {RootDatabaseFlag::ObjectDatabase, "ObjectDatabase"},
      {RootDatabaseFlag::PlayerFactory, "PlayerFactory"},
      {RootDatabaseFlag::NpcDatabase, "NpcDatabase"},
      {RootDatabaseFlag::StagehandDatabase, "StagehandDatabase"},
      {RootDatabaseFlag::VehicleDatabase, "VehicleDatabase"},
      {RootDatabaseFlag::MonsterDatabase, "MonsterDatabase"},
      {RootDatabaseFlag::PlantDatabase, "PlantDatabase"},
      {RootDatabaseFlag::ProjectileDatabase, "ProjectileDatabase"},
      {RootDatabaseFlag::BiomeDatabase, "BiomeDatabase"},
      {RootDatabaseFlag::DungeonDefinitions, "DungeonDefinitions"},
      {RootDatabaseFlag::TilesetDatabase, "TilesetDatabase"},
      {RootDatabaseFlag::StatisticsDatabase, "StatisticsDatabase"},
      {RootDatabaseFlag::LiquidsDatabase, "LiquidsDatabase"},
      {RootDatabaseFlag::MaterialDatabase, "MaterialDatabase"},
      {RootDatabaseFlag::DamageDatabase, "DamageDatabase"},
      {RootDatabaseFlag::EffectSourceDatabase, "EffectSourceDatabase"},
      {RootDatabaseFlag::StatusEffectDatabase, "StatusEffectDatabase"},
      {RootDatabaseFlag::TreasureDatabase, "TreasureDatabase"},
      {RootDatabaseFlag::CodexDatabase, "CodexDatabase"},
      {RootDatabaseFlag::BehaviorDatabase, "BehaviorDatabase"},
      {RootDatabaseFlag::TechDatabase, "TechDatabase"},
      {RootDatabaseFlag::AiDatabase, "AiDatabase"},
      {RootDatabaseFlag::QuestTemplateDatabase, "QuestTemplateDatabase"},
      {RootDatabaseFlag::EmoteProcessor, "EmoteProcessor"},
      {RootDatabaseFlag::TerrainDatabase, "TerrainDatabase"},
      {RootDatabaseFlag::ParticleDatabase, "ParticleDatabase"},
      {RootDatabaseFlag::VersioningDatabase, "VersioningDatabase"},
      {RootDatabaseFlag::FunctionDatabase, "FunctionDatabase"},
      {RootDatabaseFlag::ImageMetadataDatabase, "ImageMetadataDatabase"},
      {RootDatabaseFlag::TenantDatabase, "TenantDatabase"},
      {RootDatabaseFlag::NameGenerator, "NameGenerator"},
      {RootDatabaseFlag::DanceDatabase, "DanceDatabase"},
      {RootDatabaseFlag::SpawnTypeDatabase, "SpawnTypeDatabase"},
      {RootDatabaseFlag::RadioMessageDatabase, "RadioMessageDatabase"},
      {RootDatabaseFlag::CollectionDatabase, "CollectionDatabase"},
  };

  StringList names;
  for (auto const& entry : FlagNames) {
    if (hasDbFlag(mask, entry.first))
      names.append(entry.second);
  }
  return names;
}

} // namespace Star
