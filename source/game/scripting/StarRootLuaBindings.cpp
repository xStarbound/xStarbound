#include "StarRootLuaBindings.hpp"
#include "StarAssetPath.hpp"
#include "StarAssets.hpp"
#include "StarBehaviorDatabase.hpp"
#include "StarBiomeDatabase.hpp"
#include "StarByteArray.hpp"
#include "StarCollectionDatabase.hpp"
#include "StarDamageDatabase.hpp"
#include "StarDirectives.hpp"
#include "StarDungeonGenerator.hpp"
#include "StarEncode.hpp"
#include "StarFile.hpp"
#include "StarImage.hpp"
#include "StarImageLuaBindings.hpp"
#include "StarImageMetadataDatabase.hpp"
#include "StarItemDatabase.hpp"
#include "StarJsonExtra.hpp"
#include "StarLiquidsDatabase.hpp"
#include "StarLogging.hpp"
#include "StarLuaGameConverters.hpp"
#include "StarMaterialDatabase.hpp"
#include "StarModStorage.hpp"
#include "StarMonster.hpp"
#include "StarNameGenerator.hpp"
#include "StarNpc.hpp"
#include "StarNpcDatabase.hpp"
#include "StarPlantDatabase.hpp"
#include "StarProjectileDatabase.hpp"
#include "StarRoot.hpp"
#include "StarSpeciesDatabase.hpp"
#include "StarStatusEffectDatabase.hpp"
#include "StarStoredFunctions.hpp"
#include "StarTechDatabase.hpp"
#include "StarTenantDatabase.hpp"
#include "StarTreasure.hpp"
#include "StarVersioningDatabase.hpp"

namespace Star {

// @LumiKalt: The id a mod's storage is kept under: the name in the metadata of its asset
// source, or the source's file name without one.  Sources that share a name
// must not share storage, so the first of them in load order keeps the plain
// name and the others get their file name added.  Kept for the session, so an
// id does not change when sources are reloaded.
static String modStorageId(Assets const& assets, String const& sourcePath) {
  static Mutex mutex;
  static StringMap<String> ids;
  MutexLocker locker(mutex);
  if (auto id = ids.maybe(sourcePath))
    return *id;

  auto nameOf = [&](String const& path) -> String {
    if (auto name = assets.assetSourceMetadata(path).maybe("name"))
      if (name->isType(Json::Type::String) && !name->toString().empty())
        return name->toString();
    return File::baseName(path);
  };

  String name = nameOf(sourcePath);
  String id = name;
  for (auto const& other : assets.assetSources()) {
    if (other == sourcePath)
      break;
    if (nameOf(other) == name) {
      id = strf("{} ({})", name, File::baseName(sourcePath));
      break;
    }
  }
  ids.set(sourcePath, id);
  return id;
}

LuaCallbacks LuaBindings::makeRootCallbacks() {
  LuaCallbacks callbacks;

  auto root = Root::singletonPtr();

  callbacks.registerCallbackWithSignature<StringList, String>("assetsByExtension", bind(RootCallbacks::assetsByExtension, root, _1));
  callbacks.registerCallbackWithSignature<Maybe<String>, String>("assetSource", bind(RootCallbacks::assetSource, root, _1));
  callbacks.registerCallbackWithSignature<Maybe<String>, String>("assetOrigin", bind(RootCallbacks::assetSource, root, _1));
  callbacks.registerCallbackWithSignature<Maybe<List<String>>, String>("assetPatchSources", bind(RootCallbacks::assetPatchSources, root, _1));
  callbacks.registerCallbackWithSignature<List<String>>("assetSources", bind(RootCallbacks::assetSources, root));
  // Supports both xStarbound's assetSourcePaths(sourcePath: string) and OpenStarbound's assetSourcePaths(withMetadata?: bool).
  callbacks.registerCallback("assetSourcePaths", [root](LuaEngine& engine, LuaValue const& arg) -> LuaValue {
    if (auto sourcePath = arg.ptr<LuaString>()) {
      auto res = RootCallbacks::assetSourcePaths(root, sourcePath->toString());
      return res ? engine.luaFrom(*res) : LuaNil;
    }
    bool withMetadata = false;
    if (auto b = arg.ptr<LuaBoolean>())
      withMetadata = *b;
    auto assets = root->assets();
    auto assetSources = assets->assetSources();
    auto table = engine.createTable(assetSources.size(), 0);
    if (withMetadata) {
      for (auto const& assetSource : assetSources)
        table.set(assetSource, assets->assetSourceMetadata(assetSource));
    } else {
      size_t i = 0;
      for (auto const& assetSource : assetSources)
        table.set(++i, assetSource);
    }
    return table;
  });
  callbacks.registerCallback("assetsScan", [root](Maybe<String> const& a, Maybe<String> const& b) -> StringList {
    return b ? root->assets()->scan(a.value(), *b) : root->assets()->scan(a.value());
  });
  callbacks.registerCallbackWithSignature<Json, String>("assetSourceMetadata", bind(RootCallbacks::assetSourceMetadata, root, _1));
  callbacks.registerCallbackWithSignature<String, String>("assetData", bind(RootCallbacks::assetData, root, _1));
  callbacks.registerCallbackWithSignature<Json, String>("assetJson", bind(RootCallbacks::assetJson, root, _1));
  callbacks.registerCallbackWithSignature<Json, String, Json>("makeCurrentVersionedJson", bind(RootCallbacks::makeCurrentVersionedJson, root, _1, _2));
  callbacks.registerCallbackWithSignature<Json, Json, String>("loadVersionedJson", bind(RootCallbacks::loadVersionedJson, root, _1, _2));
  callbacks.registerCallbackWithSignature<double, String, double>("evalFunction", bind(RootCallbacks::evalFunction, root, _1, _2));
  callbacks.registerCallbackWithSignature<double, String, double, double>("evalFunction2", bind(RootCallbacks::evalFunction2, root, _1, _2, _3));
  callbacks.registerCallbackWithSignature<Vec2U, String>("imageSize", bind(RootCallbacks::imageSize, root, _1));
  callbacks.registerCallbackWithSignature<List<Vec2I>, String, Vec2F, float, bool>("imageSpaces", bind(RootCallbacks::imageSpaces, root, _1, _2, _3, _4));
  callbacks.registerCallbackWithSignature<bool, String, String, Maybe<bool>>("saveAssetPathToImage", bind(RootCallbacks::saveAssetPathToImage, root, _1, _2, _3));
  callbacks.registerCallbackWithSignature<RectU, String>("nonEmptyRegion", bind(RootCallbacks::nonEmptyRegion, root, _1));
  callbacks.registerCallbackWithSignature<Json, String>("npcConfig", bind(RootCallbacks::npcConfig, root, _1));
  callbacks.registerCallbackWithSignature<float, String>("projectileGravityMultiplier", bind(RootCallbacks::projectileGravityMultiplier, root, _1));
  callbacks.registerCallbackWithSignature<Json, String>("projectileConfig", bind(RootCallbacks::projectileConfig, root, _1));
  callbacks.registerCallbackWithSignature<Json, String>("recipesForItem", bind(RootCallbacks::recipesForItem, root, _1));
  callbacks.registerCallbackWithSignature<String, String>("itemType", bind(RootCallbacks::itemType, root, _1));
  callbacks.registerCallbackWithSignature<Json, String>("itemTags", bind(RootCallbacks::itemTags, root, _1));
  callbacks.registerCallbackWithSignature<bool, String, String>("itemHasTag", bind(RootCallbacks::itemHasTag, root, _1, _2));
  callbacks.registerCallbackWithSignature<Json, Json, Maybe<float>, Maybe<uint64_t>>("itemConfig", bind(RootCallbacks::itemConfig, root, _1, _2, _3));
  callbacks.registerCallbackWithSignature<Json, Json, Maybe<float>, Maybe<uint64_t>>("createItem", bind(RootCallbacks::createItem, root, _1, _2, _3));
  callbacks.registerCallbackWithSignature<Json, String>("tenantConfig", bind(RootCallbacks::tenantConfig, root, _1));
  callbacks.registerCallbackWithSignature<Json, StringMap<unsigned>>("getMatchingTenants", bind(RootCallbacks::getMatchingTenants, root, _1));
  callbacks.registerCallbackWithSignature<Json, LiquidId>("liquidStatusEffects", bind(RootCallbacks::liquidStatusEffects, root, _1));
  callbacks.registerCallbackWithSignature<String, String, Maybe<uint64_t>>("generateName", bind(RootCallbacks::generateName, root, _1, _2));
  callbacks.registerCallbackWithSignature<Json, String>("questConfig", bind(RootCallbacks::questConfig, root, _1));
  callbacks.registerCallbackWithSignature<JsonArray, String, String, String, float, Maybe<uint64_t>, Maybe<JsonObject>>("npcPortrait", bind(RootCallbacks::npcPortrait, root, _1, _2, _3, _4, _5, _6));
  callbacks.registerCallbackWithSignature<Json, String, String, float, Maybe<uint64_t>, Maybe<JsonObject>>("npcVariant", bind(RootCallbacks::npcVariant, root, _1, _2, _3, _4, _5));
  callbacks.registerCallbackWithSignature<JsonArray, String, Maybe<JsonObject>>("monsterPortrait", bind(RootCallbacks::monsterPortrait, root, _1, _2));
  callbacks.registerCallbackWithSignature<bool, String>("isTreasurePool", bind(RootCallbacks::isTreasurePool, root, _1));
  callbacks.registerCallbackWithSignature<JsonArray, String, float, Maybe<uint64_t>>("createTreasure", bind(RootCallbacks::createTreasure, root, _1, _2, _3));

  callbacks.registerCallbackWithSignature<Maybe<String>, String, Maybe<String>>("materialMiningSound", bind(RootCallbacks::materialMiningSound, root, _1, _2));
  callbacks.registerCallbackWithSignature<Maybe<String>, String, Maybe<String>>("materialFootstepSound", bind(RootCallbacks::materialFootstepSound, root, _1, _2));

  callbacks.registerCallback("assetsDigest", [root]() -> String {
    return hexEncode(root->assets()->digest());
  });

  // FezzedOne: Forgot this one. Whoops.
  callbacks.registerCallback("assetExists", [root](String const& assetPath) -> bool {
    return root->assets()->assetExists(assetPath);
  });

  callbacks.registerCallback("assetFrames", [root](String const& assetPath) -> Json {
    if (auto frames = root->assets()->imageFrames(assetPath))
      return JsonObject{
          {"aliases", jsonFromMap(frames->aliases)},
          {"frames", jsonFromMapV(frames->frames, jsonFromRectU)},
          {"file", frames->framesFile}};
    return Json();
  });

  callbacks.registerCallback("assetPatches", [root](String const& assetPath) -> Json {
    if (auto assetDescriptor = root->assets()->assetDescriptor(assetPath)) {
      JsonArray returnValue{};
      auto& patchSources = assetDescriptor->patchSources;
      returnValue.reserve(patchSources.size());
      for (auto& sourcePair : patchSources) {
        auto sourcePath = root->assets()->assetSourcePath(sourcePair.second);
        returnValue.emplaceAppend(JsonArray{sourcePath ? *sourcePath : Json(), sourcePair.first});
      }
      return returnValue;
    }
    return Json();
  });

  // WereTech: Added support for material and mod IDs to `root.materialConfig` and `root.modConfig`, respectively.
  callbacks.registerCallback("materialConfig", [root](LuaEngine& engine, LuaValue materialNameOrId) -> Json {
    MaterialId materialId;
    if (auto id = engine.luaMaybeTo<MaterialId>(materialNameOrId))
      materialId = *id;
    else if (auto materialName = engine.luaMaybeTo<String>(materialNameOrId))
      materialId = root->materialDatabase()->materialId(*materialName);
    else
      return {};

    if (auto path = root->materialDatabase()->materialPath(materialId))
      return JsonObject{{"path", *path}, {"config", root->materialDatabase()->materialConfig(materialId).get()}};
    return {};
  });

  callbacks.registerCallback("modConfig", [root](LuaEngine& engine, LuaValue modNameOrId) -> Json {
    ModId modId;
    if (auto id = engine.luaMaybeTo<ModId>(modNameOrId))
      modId = *id;
    else if (auto modName = engine.luaMaybeTo<String>(modNameOrId))
      modId = root->materialDatabase()->modId(*modName);
    else
      return {};

    if (auto path = root->materialDatabase()->modPath(modId))
      return JsonObject{{"path", *path}, {"config", root->materialDatabase()->modConfig(modId).get()}};
    return {};
  });

  callbacks.registerCallback("liquidConfig", [root](LuaEngine& engine, LuaValue nameOrId) -> Json {
    LiquidId liquidId;
    if (auto id = engine.luaMaybeTo<uint8_t>(nameOrId))
      liquidId = *id;
    else if (auto name = engine.luaMaybeTo<String>(nameOrId))
      liquidId = root->liquidsDatabase()->liquidId(*name);
    else
      return {};

    if (auto path = root->liquidsDatabase()->liquidPath(liquidId))
      return JsonObject{{"path", *path}, {"config", root->liquidsDatabase()->liquidConfig(liquidId).get()}};
    return {};
  });

  callbacks.registerCallback("image", [root](String const& imagePath) -> Maybe<Image> {
    if (auto image = root->assets()->image(imagePath))
      return *image;
    return {};
  });

  callbacks.registerCallback("assetImage", [root](String const& imagePath) -> Maybe<Image> {
    if (auto image = root->assets()->image(imagePath))
      return *image;
    return {};
  });

  callbacks.registerCallback("newImage", [root](Vec2U const& imageSize) -> Image {
    return Image(imageSize);
  });

  callbacks.registerCallback("bytes", [root](String const& bytesPath) -> Maybe<ByteArray> {
    if (auto bytes = root->assets()->bytes(bytesPath))
      return *bytes;
    return {};
  });

  callbacks.registerCallback("newBytes", [root]() -> ByteArray {
    return ByteArray();
  });

  callbacks.registerCallback("exportImage", [root](Image const& image, String const& saveName) {
    if (!File::isDirectory(root->toStoragePath("sprites"))) {
      Logger::info("root.exportImage: Creating sprite export directory.");
      File::makeDirectory(root->toStoragePath("sprites"));
    }
    if (File::baseName(saveName) == "") {
      Logger::error("root.exportImage: Must specify a valid filename.");
      return false;
    }
    try {
      String outputPath = root->toStoragePath("sprites/" + File::baseName(saveName) + ".png");
      image.writePng(File::open(outputPath, IOMode::Write));
      Logger::info("root.exportImage: Saved output image to '{}'.", outputPath);
      return true;
    } catch (std::exception const& e) {
      Logger::error("root.exportImage: Error saving asset path to image: {}", e.what());
    }
    return false;
  });

  callbacks.registerCallback("liquidName", [root](LiquidId liquidId) -> String {
    return root->liquidsDatabase()->liquidName(liquidId);
  });

  callbacks.registerCallback("liquidId", [root](String liquidName) -> LiquidId {
    return root->liquidsDatabase()->liquidId(liquidName);
  });

  callbacks.registerCallback("monsterSkillParameter", [root](String const& skillName, String const& configParameterName) {
    return root->monsterDatabase()->skillConfigParameter(skillName, configParameterName);
  });

  callbacks.registerCallback("monsterParameters", [root](String const& monsterType, Maybe<uint64_t> seed) {
    return root->monsterDatabase()->monsterVariant(monsterType, seed.value(0)).parameters;
  });

  callbacks.registerCallback("monsterMovementSettings", [root](String const& monsterType, Maybe<uint64_t> seed) {
    return root->monsterDatabase()->monsterVariant(monsterType, seed.value(0)).movementSettings;
  });

  callbacks.registerCallback("createBiome", [root](String const& biomeName, uint64_t seed, float verticalMidPoint, float threatLevel) {
    try {
      if (auto biome = root->biomeDatabase()->createBiome(biomeName, seed, verticalMidPoint, threatLevel))
        return biome->toJson();
      else
        return Json();
    } catch (BiomeException const&) {
      return Json();
    }
  });

  // FezzedOne: xStarbound implementation of OpenStarbound callback.
  callbacks.registerCallback("itemFile", [root](String const& itemId) -> Maybe<String> {
    return root->itemDatabase()->itemFile(itemId);
  });

  // From OpenStarbound. FezzedOne: Added type checking and support for specifying required recipe categories,
  // allowing this callback to be used in scripted crafting interfaces.
  callbacks.registerCallback("allRecipes", [root](Json const& categories) -> JsonArray {
    auto constructStringSet = [](Json const& v) -> StringSet {
      StringSet result;
      for (Json const& entry : v.iterateArray()) {
        if (entry.isType(Json::Type::String))
          result.add(entry.toString());
      }
      return result;
    };

    if (categories.isType(Json::Type::Array)) {
      auto recipes = root->itemDatabase()->allRecipes(constructStringSet(categories));
      JsonArray result;
      result.reserve(recipes.size());
      for (auto& recipe : recipes)
        result.append(recipe.toJson());
      return result;
    } else {
      auto recipes = root->itemDatabase()->allRecipes();
      JsonArray result;
      result.reserve(recipes.size());
      for (auto& recipe : recipes)
        result.append(recipe.toJson());
      return result;
    }
  });

  callbacks.registerCallback("materialHealth", [root](String const& materialName) {
    auto materialId = root->materialDatabase()->materialId(materialName);
    return root->materialDatabase()->materialDamageParameters(materialId).totalHealth();
  });

  callbacks.registerCallback("techType", [root](String const& techName) {
    return TechTypeNames.getRight(root->techDatabase()->tech(techName).type);
  });

  callbacks.registerCallback("hasTech", [root](String const& tech) {
    return root->techDatabase()->contains(tech);
  });

  callbacks.registerCallback("techConfig", [root](String const& tech) {
    return root->techDatabase()->tech(tech).parameters;
  });

  callbacks.registerCallbackWithSignature<Maybe<String>, String>("treeStemDirectory", [root](String const& stemName) {
    return root->plantDatabase()->treeStemDirectory(stemName);
  });

  callbacks.registerCallbackWithSignature<Maybe<String>, String>("treeFoliageDirectory", [root](String const& foliageName) {
    return root->plantDatabase()->treeFoliageDirectory(foliageName);
  });

  callbacks.registerCallback("treeFoliageConfig", [root](String const& typeName) -> Json {
    return root->plantDatabase()->treeFoliageConfig(typeName);
  });
  callbacks.registerCallback("treeStemConfig", [root](String const& typeName) -> Json {
    return root->plantDatabase()->treeStemConfig(typeName);
  });
  callbacks.registerCallback("speciesConfig", [root](String const& species) -> Json {
    return root->speciesDatabase()->species(species)->config();
  });
  callbacks.registerCallback("biomeConfig", [root](String const& typeName) -> Json {
    return root->biomeDatabase()->biomeConfig(typeName);
  });
  callbacks.registerCallback("elementalType", [root](String const& damageKindName) -> String {
    return root->damageDatabase()->damageKind(damageKindName).elementalType;
  });

  callbacks.registerCallback("collection", [root](String const& collectionName) {
    return root->collectionDatabase()->collection(collectionName);
  });

  callbacks.registerCallback("collectables", [root](String const& collectionName) {
    return root->collectionDatabase()->collectables(collectionName);
  });

  callbacks.registerCallback("elementalResistance", [root](String const& damageKindName) -> String {
    DamageKind const& damageKind = root->damageDatabase()->damageKind(damageKindName);
    return root->damageDatabase()->elementalType(damageKind.elementalType).resistanceStat;
  });

  callbacks.registerCallback("dungeonMetadata", [root](String const& name) {
    return root->dungeonDefinitions()->getMetadata(name);
  });

  callbacks.registerCallback("systemObjectTypeConfig", [](String const& name) -> Json {
    return SystemWorld::systemObjectTypeConfig(name);
  });

  callbacks.registerCallback("itemDescriptorsMatch", [](Json const& descriptor1, Json const& descriptor2, Maybe<bool> exactMatch) -> bool {
    return ItemDescriptor(descriptor1).matches(ItemDescriptor(descriptor2), exactMatch.value(false));
  });

  // Downstreamed from WasabiRaptor/OpenStarbound.
  callbacks.registerCallback("effectConfig", [root](String const& effect) -> Json {
    auto const& effects = root->statusEffectDatabase();
    if (effects->isUniqueEffect(effect))
      return effects->uniqueEffectConfig(effect).toJson();
    else
      return Json();
  });

  // Also downstreamed from WasabiRaptor/OpenStarbound.
  callbacks.registerCallback("monsterConfig", [root](String const& typeName) -> Json {
    return root->monsterDatabase()->monsterConfig(typeName);
  });

  callbacks.registerCallback("getConfiguration", [root](String const& key) -> Json {
    if (key == "") return Json();
    if (key == "title") {
      Logger::warn("[xSB] root.getConfiguration: Attempted to get the \"title\" key, which isn't permitted.");
      return Json();
    } else {
      return root->configuration()->get(key);
    }
  });

  callbacks.registerCallback("getConfigurationPath", [root](String const& path) -> Json {
    if (path == "") return Json();
    if (path.splitAny("[].").get(0) == "title") {
      Logger::warn("[xSB] root.getConfigurationPath: Attempted to get something in the \"title\" key, which isn't permitted.");
      return Json();
    } else {
      return root->configuration()->getPath(path);
    }
  });

  callbacks.registerCallback("setConfiguration", [root](String const& key, Json const& value) -> Json {
    if (key == "") return Json();
    if (key == "safeScripts") {
      Logger::warn("[xSB] root.setConfiguration: Attempted to set the \"safeScripts\" key, which isn't permitted.");
      return Json();
    } else if (key == "steamWorkshopDirectory") {
      Logger::warn("[xSB] assets.setConfiguration: Attempted to set the \"steamWorkshopDirectory\" key, which isn't permitted.");
      return Json();
    } else if (key == "trustedModServers") {
      Logger::warn("[xSB] assets.setConfiguration: Attempted to set the \"trustedModServers\" key, which isn't permitted.");
      return Json();
    } else {
      root->configuration()->set(key, value);
      return value;
    }
  });

  callbacks.registerCallback("setConfigurationPath", [root](String const& path, Json const& value) -> Json {
    if (path == "") return Json();
    if (path.splitAny("[].").get(0) == "safeScripts") {
      Logger::warn("[xSB] root.setConfigurationPath: Attempted to set something in the \"safeScripts\" key, which isn't permitted.");
      return Json();
    } else if (path.splitAny("[].").get(0) == "steamWorkshopDirectory") {
      Logger::warn("[xSB] assets.setConfigurationPath: Attempted to set something in the \"steamWorkshopDirectory\" key, which isn't permitted.");
      return Json();
    } else if (path.splitAny("[].").get(0) == "trustedModServers") {
      Logger::warn("[xSB] assets.setConfigurationPath: Attempted to set something in the \"trustedModServers\" key, which isn't permitted.");
      return Json();
    } else {
      root->configuration()->setPath(path, value);
      return value;
    }
  });

  // @LumiKalt: Mod-specific storage.
  // Without a mod name the storage is the one of the asset source of the script
  // that made the call, which scripts cannot fake.
  // The chunk name is the asset path they were loaded from.
  // With one it is the storage of the loaded source with that metadata name.
  auto storageMod = [root](LuaEngine& engine, Maybe<String> const& modName) -> String {
    auto assets = root->assets();
    if (modName) {
      for (auto const& sourcePath : assets->assetSources()) {
        if (auto name = assets->assetSourceMetadata(sourcePath).maybe("name")) {
          if (name->isType(Json::Type::String) && name->toString() == *modName)
            return *modName;
        }
      }
      throw StarException(strf("Mod storage: no loaded mod is named '{}'", *modName));
    }

    auto const& info = engine.debugInfo(1, "S");
    String chunk = info.source ? info.source : "";
    if (chunk.beginsWith("@") || chunk.beginsWith("="))
      chunk = chunk.substr(1);
    auto descriptor = assets->assetDescriptor(chunk);
    if (!descriptor)
      throw StarException("Mod storage is only available to scripts loaded from assets");
    auto sourcePath = assets->assetSourcePath(descriptor->source);
    if (!sourcePath)
      throw StarException("Mod storage could not find the mod of this script");
    return modStorageId(*assets, *sourcePath);
  };

  callbacks.registerCallback("getModStorage", [root, storageMod](LuaEngine& engine, String const& key, Maybe<String> const& mod) -> Json {
    return root->modStorage()->get(storageMod(engine, mod), key);
  });
  callbacks.registerCallback("setModStorage", [root, storageMod](LuaEngine& engine, String const& key, Json const& value, Maybe<String> const& mod) {
    root->modStorage()->set(storageMod(engine, mod), key, value);
  });
  callbacks.registerCallback("modStorageKeys", [root, storageMod](LuaEngine& engine, Maybe<String> const& mod) -> JsonArray {
    return root->modStorage()->keys(storageMod(engine, mod));
  });
  callbacks.registerCallback("clearModStorage", [root, storageMod](LuaEngine& engine, Maybe<String> const& mod) {
    root->modStorage()->clear(storageMod(engine, mod));
  });
  callbacks.registerCallback("flushModStorage", [root]() {
    root->modStorage()->flush();
  });

  return callbacks;
}

StringList LuaBindings::RootCallbacks::assetsByExtension(Root* root, String const& extension) {
  StringList assetList{};
  for (auto& asset : root->assets()->scanExtension(extension))
    assetList.append(asset);
  return assetList;
}

String LuaBindings::RootCallbacks::assetData(Root* root, String const& path) {
  auto bytes = root->assets()->bytes(path);
  return String(bytes->ptr(), bytes->size());
}

Json LuaBindings::RootCallbacks::assetJson(Root* root, String const& path) {
  return root->assets()->json(path);
}

Maybe<String> LuaBindings::RootCallbacks::assetSource(Root* root, String const& path) {
  if (root->assets()->assetDescriptor(path))
    return root->assets()->assetSource(path);
  return {};
}

Maybe<List<String>> LuaBindings::RootCallbacks::assetPatchSources(Root* root, String const& path) {
  if (root->assets()->assetDescriptor(path))
    return root->assets()->assetPatchSources(path);
  return {};
}

List<String> LuaBindings::RootCallbacks::assetSources(Root* root) {
  return root->assets()->assetSources();
}

Json LuaBindings::RootCallbacks::assetSourceMetadata(Root* root, String const& sourceName) {
  try {
    Json result = root->assets()->assetSourceMetadata(sourceName);
    return result;
  } catch (MapException const& e) {
    return Json();
  }
  return Json();
}

Maybe<List<String>> LuaBindings::RootCallbacks::assetSourcePaths(Root* root, String const& sourceName) {
  try {
    return root->assets()->assetSourcePaths(sourceName);
  } catch (MapException const& e) {
    return {};
  }
  return {};
}

Json LuaBindings::RootCallbacks::makeCurrentVersionedJson(Root* root, String const& identifier, Json const& content) {
  return root->versioningDatabase()->makeCurrentVersionedJson(identifier, content).toJson();
}

Json LuaBindings::RootCallbacks::loadVersionedJson(Root* root, Json const& versionedJson, String const& identifier) {
  return root->versioningDatabase()->loadVersionedJson(VersionedJson::fromJson(versionedJson), identifier);
}

double LuaBindings::RootCallbacks::evalFunction(Root* root, String const& arg1, double arg2) {
  return root->functionDatabase()->function(arg1)->evaluate(arg2);
}

double LuaBindings::RootCallbacks::evalFunction2(Root* root, String const& arg1, double arg2, double arg3) {
  return root->functionDatabase()->function2(arg1)->evaluate(arg2, arg3);
}

Vec2U LuaBindings::RootCallbacks::imageSize(Root* root, String const& arg1) {
  return root->imageMetadataDatabase()->imageSize(arg1);
}

List<Vec2I> LuaBindings::RootCallbacks::imageSpaces(
    Root* root, String const& arg1, Vec2F const& arg2, float arg3, bool arg4) {
  return root->imageMetadataDatabase()->imageSpaces(arg1, arg2, arg3, arg4);
}

// FezzedOne: Saves an image asset with directives to `output.png` in the `$storage/` directory.
bool LuaBindings::RootCallbacks::saveAssetPathToImage(Root* root, String const& arg1, String const& arg2, Maybe<bool> arg3) {
  bool byFrame = false;
  if (arg3)
    byFrame = *arg3;
  auto assets = root->assets();
  if (!File::isDirectory(root->toStoragePath("sprites"))) {
    Logger::info("root.saveAssetPathToImage: Creating sprite export directory.");
    File::makeDirectory(root->toStoragePath("sprites"));
  }
  if (File::baseName(arg2) == "") {
    Logger::error("root.saveAssetPathToImage: Must specify a valid filename.");
    return false;
  }
  try {
    String outputPath = root->toStoragePath("sprites/" + File::baseName(arg2) + ".png");
    AssetPath path = AssetPath::split(arg1);
    if (path.subPath || !byFrame) {
      ImageConstPtr image = assets->image(path);
      if (image) {
        // auto processedImage = std::make_shared<Image>(std::move(path.directives.applyNewImage(*image)));
        image->writePng(File::open(outputPath, IOMode::Write));
        Logger::info("root.saveAssetPathToImage: Saved output image to '{}'.", outputPath);
        return true;
      } else {
        Logger::error("root.saveAssetPathToImage: Base image asset not found.");
      }
    } else {
      auto framesSpec = assets->imageFrames(path.basePath);
      if (framesSpec) {
        ImageConstPtr baseImage = assets->image(AssetPath{path.basePath, {}, DirectivesGroup()});
        if (baseImage) {
          Vec2U size = baseImage->size();
          ImagePtr newImage = std::make_shared<Image>(size);
          for (auto frame : framesSpec->frames) {
            String frameName = frame.first;
            RectU frameRect = frame.second;
            // FezzedOne: For images, the Y axis is zero at the top, increasing as you go down. So flip the Y coordinate for frames.
            Vec2U framePos = Vec2U(frameRect.xMin(), size[1] - frameRect.yMax());
            ImageConstPtr frameImage = assets->image(AssetPath{path.basePath, frameName, path.directives});
            newImage->copyInto(framePos, *frameImage);
          }
          newImage->writePng(File::open(outputPath, IOMode::Write));
          Logger::info("root.saveAssetPathToImage: Saved output image with by-frame directives to '{}'.", outputPath);
          return true;
        } else {
          Logger::error("root.saveAssetPathToImage: Base image asset not found.");
        }
      } else {
        ImageConstPtr image = assets->image(path);
        if (image) {
          // auto processedImage = std::make_shared<Image>(std::move(path.directives.applyNewImage(*image)));
          image->writePng(File::open(outputPath, IOMode::Write));
          Logger::info("root.saveAssetPathToImage: Saved output image to '{}'.", outputPath);
          return true;
        } else {
          Logger::error("root.saveAssetPathToImage: Base image asset not found.");
        }
      }
    }
  } catch (std::exception const& e) {
    Logger::error("root.saveAssetPathToImage: Error saving asset path to image: {}", e.what());
  }
  return false;
}

RectU LuaBindings::RootCallbacks::nonEmptyRegion(Root* root, String const& arg1) {
  return root->imageMetadataDatabase()->nonEmptyRegion(arg1);
}

Json LuaBindings::RootCallbacks::npcConfig(Root* root, String const& arg1) {
  return root->npcDatabase()->buildConfig(arg1);
}

float LuaBindings::RootCallbacks::projectileGravityMultiplier(Root* root, String const& arg1) {
  auto projectileDatabase = root->projectileDatabase();
  return projectileDatabase->gravityMultiplier(arg1);
}

Json LuaBindings::RootCallbacks::projectileConfig(Root* root, String const& arg1) {
  auto projectileDatabase = root->projectileDatabase();
  return projectileDatabase->projectileConfig(arg1);
}

Json LuaBindings::RootCallbacks::recipesForItem(Root* root, String const& arg1) {
  auto recipes = root->itemDatabase()->recipesForOutputItem(arg1);
  JsonArray result;
  for (auto recipe : recipes)
    result.append(recipe.toJson());
  return result;
}

String LuaBindings::RootCallbacks::itemType(Root* root, String const& itemName) {
  return ItemTypeNames.getRight(root->itemDatabase()->itemType(itemName));
}

Json LuaBindings::RootCallbacks::itemTags(Root* root, String const& itemName) {
  return jsonFromStringSet(root->itemDatabase()->itemTags(itemName));
}

bool LuaBindings::RootCallbacks::itemHasTag(Root* root, String const& itemName, String const& itemTag) {
  return root->itemDatabase()->itemTags(itemName).contains(itemTag);
}

Json LuaBindings::RootCallbacks::itemConfig(Root* root, Json const& descJson, Maybe<float> const& level, Maybe<uint64_t> const& seed) {
  ItemDescriptor descriptor(descJson);
  if (!root->itemDatabase()->hasItem(descriptor.name()))
    return {};
  auto config = root->itemDatabase()->itemConfig(descriptor.name(), descriptor.parameters(), level, seed);
  return JsonObject{{"directory", config.directory}, {"file", config.fileName}, {"config", config.config}, {"parameters", config.parameters}};
}

Json LuaBindings::RootCallbacks::createItem(Root* root, Json const& descriptor, Maybe<float> const& level, Maybe<uint64_t> const& seed) {
  // FezzedOne: Fixed null pointer dereference here.
  if (auto item = root->itemDatabase()->item(ItemDescriptor(descriptor), level, seed))
    return item->descriptor().toJson();
  else
    return Json();
}

Json LuaBindings::RootCallbacks::tenantConfig(Root* root, String const& tenantName) {
  return root->tenantDatabase()->getTenant(tenantName)->config;
}

JsonArray LuaBindings::RootCallbacks::getMatchingTenants(Root* root, StringMap<unsigned> const& colonyTags) {
  return root->tenantDatabase()
      ->getMatchingTenants(colonyTags)
      .transformed([](TenantPtr const& tenant) { return tenant->config; });
}

Json LuaBindings::RootCallbacks::liquidStatusEffects(Root* root, LiquidId arg1) {
  if (auto liquidSettings = root->liquidsDatabase()->liquidSettings(arg1))
    return liquidSettings->statusEffects;
  return Json();
}

String LuaBindings::RootCallbacks::generateName(Root* root, String const& rulesAsset, Maybe<uint64_t> seed) {
  return root->nameGenerator()->generateName(rulesAsset, seed.value(Random::randu64()));
}

Json LuaBindings::RootCallbacks::questConfig(Root* root, String const& templateId) {
  // Downstreamed OpenStarbound bugfix from @emmyposs. Seriously, why was this pointer not checked?!
  if (auto questTemplate = root->questTemplateDatabase()->questTemplate(templateId))
    return questTemplate->config;
  return Json();
}

JsonArray LuaBindings::RootCallbacks::npcPortrait(Root* root,
    String const& portraitMode,
    String const& species,
    String const& typeName,
    float level,
    Maybe<uint64_t> seed,
    Maybe<JsonObject> const& parameters) {
  auto npcDatabase = root->npcDatabase();
  auto npcVariant = npcDatabase->generateNpcVariant(species, typeName, level, seed.value(Random::randu64()), parameters.value(JsonObject{}));

  auto drawables = npcDatabase->npcPortrait(npcVariant, PortraitModeNames.getLeft(portraitMode));
  return drawables.transformed(mem_fn(&Drawable::toJson));
}

Json LuaBindings::RootCallbacks::npcVariant(Root* root, String const& species, String const& typeName, float level, Maybe<uint64_t> seed, Maybe<JsonObject> const& parameters) {
  auto npcDatabase = root->npcDatabase();
  auto npcVariant = npcDatabase->generateNpcVariant(
      species, typeName, level, seed.value(Random::randu64()), parameters.value(JsonObject{}));
  return npcDatabase->writeNpcVariantToJson(npcVariant);
}

JsonArray LuaBindings::RootCallbacks::monsterPortrait(Root* root, String const& typeName, Maybe<JsonObject> const& parameters) {
  auto monsterDatabase = root->monsterDatabase();
  auto seed = 0; // use a static seed to utilize caching
  auto monsterVariant = monsterDatabase->monsterVariant(typeName, seed, parameters.value(JsonObject{}));
  auto drawables = monsterDatabase->monsterPortrait(monsterVariant);
  return drawables.transformed(mem_fn(&Drawable::toJson));
}

bool LuaBindings::RootCallbacks::isTreasurePool(Root* root, String const& pool) {
  return root->treasureDatabase()->isTreasurePool(pool);
}

JsonArray LuaBindings::RootCallbacks::createTreasure(
    Root* root, String const& pool, float level, Maybe<uint64_t> seed) {
  auto treasure = root->treasureDatabase()->createTreasure(pool, level, seed.value(Random::randu64()));
  return treasure.transformed([](ItemPtr const& item) {
    // FezzedOne: Fixed null pointer dereference here.
    if (item)
      return item->descriptor().toJson();
    else
      return Json();
  });
}

Maybe<String> LuaBindings::RootCallbacks::materialMiningSound(
    Root* root, String const& materialName, Maybe<String> const& modName) {
  auto materialDatabase = root->materialDatabase();
  auto materialId = materialDatabase->materialId(materialName);
  auto modId = modName.apply(bind(&MaterialDatabase::modId, materialDatabase, _1)).value(NoModId);
  auto sound = materialDatabase->miningSound(materialId, modId);
  if (sound.empty())
    return {};
  return sound;
}

Maybe<String> LuaBindings::RootCallbacks::materialFootstepSound(
    Root* root, String const& materialName, Maybe<String> const& modName) {
  auto materialDatabase = root->materialDatabase();
  auto materialId = materialDatabase->materialId(materialName);
  auto modId = modName.apply(bind(&MaterialDatabase::modId, materialDatabase, _1)).value(NoModId);
  auto sound = materialDatabase->footstepSound(materialId, modId);
  if (sound.empty())
    return {};
  return sound;
}

} // namespace Star
