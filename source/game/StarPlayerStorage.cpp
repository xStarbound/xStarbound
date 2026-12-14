#include "StarPlayerStorage.hpp"
#include "StarAssets.hpp"
#include "StarConfiguration.hpp"
#include "StarEntityFactory.hpp"
#include "StarFile.hpp"
#include "StarIterator.hpp"
#include "StarLogging.hpp"
#include "StarPlayer.hpp"
#include "StarRoot.hpp"
#include "StarText.hpp"
#include "StarTime.hpp"

namespace Star {

PlayerStorage::PlayerStorage(String const& storageDir) {
  m_storageDirectory = storageDir;
  m_backupDirectory = File::relativeTo(m_storageDirectory, File::convertDirSeparators("backup"));
  loadFromDisk();
}

String PlayerStorage::storageDirectory() const {
  RecursiveMutexLocker locker(m_mutex);
  return m_storageDirectory;
}

void PlayerStorage::switchStorageDirectory(String const& newStorageDir) {
  RecursiveMutexLocker locker(m_mutex);
  if (newStorageDir == m_storageDirectory)
    return;

  writeMetadata();
  m_savedPlayersCache.clear();
  m_playerFileNames.clear();
  m_metadata.clear();

  m_storageDirectory = newStorageDir;
  m_backupDirectory = File::relativeTo(m_storageDirectory, File::convertDirSeparators("backup"));
  Logger::info("PlayerStorage: Switching player save directory to '{}'", m_storageDirectory);
  loadFromDisk();
}

void PlayerStorage::reload() {
  RecursiveMutexLocker locker(m_mutex);
  writeMetadata();
  m_savedPlayersCache.clear();
  m_playerFileNames.clear();
  m_metadata.clear();
  loadFromDisk();
}

void PlayerStorage::loadFromDisk() {
  if (!File::isDirectory(m_storageDirectory)) {
    Logger::info("Creating player storage directory '{}'", m_storageDirectory);
    File::makeDirectoryRecursive(m_storageDirectory);
    return;
  }

  auto configuration = Root::singleton().configuration();
  if (configuration->get("clearPlayerFiles").toBool()) {
    Logger::info("Clearing all player files");
    for (auto file : File::dirList(m_storageDirectory)) {
      if (!file.second)
        File::remove(File::relativeTo(m_storageDirectory, file.first));
    }
  } else {
    EntityFactoryConstPtr entityFactory;

    for (auto file : File::dirList(m_storageDirectory)) {
      if (file.second)
        continue;

      String filename = File::relativeTo(m_storageDirectory, file.first);
      if (filename.endsWith(".player")) {
        try {
          if (!entityFactory)
            entityFactory = Root::singleton().entityFactory();
          auto json = VersionedJson::readFile(filename);
          Uuid uuid(json.content.getString("uuid"));
          auto& playerCacheData = m_savedPlayersCache[uuid];
          playerCacheData = entityFactory->loadVersionedJson(json, EntityType::Player);
          m_playerFileNames.insert(uuid, file.first.rsplit('.', 1).at(0));
        } catch (std::exception const& e) {
          Logger::error("Error loading player file, ignoring! {} : {}", filename, outputException(e, false));
        }
      }
    }

    // Remove all the player entries that are missing player data or fail to
    // load.
    auto it = makeSMutableMapIterator(m_savedPlayersCache);
    while (it.hasNext()) {
      auto& entry = it.next();
      if (entry.second.isNull()) {
        it.remove();
      } else {
        try {
          Logger::debug("Loading player with UUID {}...", entry.first.hex());
          auto entityFactory = Root::singleton().entityFactory();
          auto player = as<Player>(entityFactory->diskLoadEntity(EntityType::Player, entry.second));
          if (player->uuid() != entry.first)
            throw PlayerException(strf("UUID mismatch in loaded player with filename UUID '{}'", entry.first.hex()));
        } catch (StarException const& e) {
          Logger::error("Failed to validate player with UUID {} : {}", entry.first.hex(), outputException(e, true));
          it.remove();
        }
      }
    }
  }

  try {
    String filename = File::relativeTo(m_storageDirectory, "metadata");
    m_metadata = Json::parseJson(File::readFileString(filename)).toObject();

    if (auto order = m_metadata.value("order")) {
      for (auto const& uuid : order.iterateArray())
        m_savedPlayersCache.toBack(Uuid(uuid.toString()));
    }
  } catch (std::exception const& e) {
    Logger::warn("Error loading player storage metadata file, resetting: {}", outputException(e, false));
  }
}

PlayerStorage::~PlayerStorage() {
  writeMetadata();
}

size_t PlayerStorage::playerCount(FilterCallback filter, String const& searchStr) {
  RecursiveMutexLocker locker(m_mutex);
  List<Uuid> searchFilteredUuids = playerUuidListByName(searchStr, {});
  if (filter) {
    size_t filteredPlayerCount = 0;
    for (auto const& uuid : searchFilteredUuids) {
      if (filter(uuid)) filteredPlayerCount++;
    }
    return filteredPlayerCount;
  } else {
    return searchFilteredUuids.size();
  }
}

List<Uuid> PlayerStorage::playerUuids(FilterCallback filter, String const& searchStr) {
  RecursiveMutexLocker locker(m_mutex);
  List<Uuid> searchFilteredUuids = playerUuidListByName(searchStr, {});
  if (filter) {
    List<Uuid> filteredUuids;
    for (auto const& uuid : searchFilteredUuids) {
      if (filter(uuid)) filteredUuids.emplaceAppend(uuid);
    }
    return filteredUuids;
  } else {
    return searchFilteredUuids;
  }
}

Maybe<Uuid> PlayerStorage::playerUuidAt(size_t index, FilterCallback filter, String const& searchStr) {
  RecursiveMutexLocker locker(m_mutex);
  List<Uuid> searchFilteredUuids = playerUuidListByName(searchStr, {});
  if (filter) {
    List<Uuid> filteredUuids;
    for (auto const& uuid : searchFilteredUuids) {
      if (filter(uuid)) filteredUuids.emplaceAppend(uuid);
    }
    if (index < filteredUuids.size())
      return filteredUuids.at(index);
    else
      return {};
  } else {
    if (index < searchFilteredUuids.size())
      return searchFilteredUuids.at(index);
    else
      return {};
  }
}

Maybe<Uuid> PlayerStorage::playerUuidByName(String const& name, Maybe<Uuid> except) {
  String cleanMatch = Text::stripEscapeCodes(name).toLower();
  Maybe<Uuid> uuid;

  RecursiveMutexLocker locker(m_mutex);

  size_t longest = SIZE_MAX;
  for (auto& cache : m_savedPlayersCache) {
    if (except && *except == cache.first)
      continue;
    else if (auto name = cache.second.optQueryString("identity.name")) {
      auto cleanName = Text::stripEscapeCodes(*name).toLower();
      auto len = cleanName.size();
      if (len < longest && cleanName.utf8().rfind(cleanMatch.utf8()) == 0) {
        longest = len;
        uuid = cache.first;
      }
    }
  }

  return uuid;
}

List<Uuid> PlayerStorage::playerUuidListByName(String const& name, Maybe<Uuid> except) {
  String cleanMatch = Text::stripEscapeCodes(name).toLower();
  List<Uuid> list = {};

  RecursiveMutexLocker locker(m_mutex);

  if (name.empty()) return m_savedPlayersCache.keys();

  for (auto& cache : m_savedPlayersCache) {
    if (except && *except == cache.first)
      continue;
    else if (auto name = cache.second.optQueryString("identity.name")) {
      auto cleanName = Text::stripEscapeCodes(*name).toLower();
      if (cleanMatch == "" || cleanName.utf8().rfind(cleanMatch.utf8()) != NPos) {
        list.append(cache.first);
      }
    }
  }

  return list;
}

Json PlayerStorage::savePlayer(PlayerPtr const& player) {
  auto entityFactory = Root::singleton().entityFactory();
  auto versioningDatabase = Root::singleton().versioningDatabase();

  RecursiveMutexLocker locker(m_mutex);

  auto uuid = player->uuid();

  auto& playerCacheData = m_savedPlayersCache[uuid];
  if (!m_playerFileNames.hasLeftValue(uuid))
    m_playerFileNames.insert(uuid, uuid.hex());
  auto newPlayerData = player->diskStore();
  if (playerCacheData != newPlayerData) {
    playerCacheData = newPlayerData;
    VersionedJson versionedJson = entityFactory->storeVersionedJson(EntityType::Player, playerCacheData);
    VersionedJson::writeFile(versionedJson, File::relativeTo(m_storageDirectory, strf("{}.player", uuidFileName(uuid))));
  }
  return newPlayerData;
}

Maybe<Json> PlayerStorage::maybeGetPlayerData(Uuid const& uuid) {
  RecursiveMutexLocker locker(m_mutex);
  if (auto cache = m_savedPlayersCache.ptr(uuid))
    return *cache;
  else
    return {};
}

Json PlayerStorage::getPlayerData(Uuid const& uuid) {
  auto data = maybeGetPlayerData(uuid);
  if (!data)
    throw PlayerException(strf("No such stored player with UUID '{}'", uuid.hex()));
  else
    return *data;
}

PlayerPtr PlayerStorage::loadPlayer(Uuid const& uuid) {
  auto playerCacheData = getPlayerData(uuid);
  auto entityFactory = Root::singleton().entityFactory();
  try {
    auto player = convert<Player>(entityFactory->diskLoadEntity(EntityType::Player, playerCacheData));
    if (player->uuid() != uuid)
      throw PlayerException(strf("UUID mismatch in loaded player with filename UUID '{}'", uuid.hex()));
    return player;
  } catch (std::exception const& e) {
    Logger::error("Error loading player file, ignoring! {}", outputException(e, false));
    RecursiveMutexLocker locker(m_mutex);
    m_savedPlayersCache.remove(uuid);
    return {};
  }
}

void PlayerStorage::deletePlayer(Uuid const& uuid) {
  RecursiveMutexLocker locker(m_mutex);
  if (!m_savedPlayersCache.contains(uuid))
    throw PlayerException(strf("No such stored player with UUID '{}'", uuid.hex()));

  m_savedPlayersCache.remove(uuid);

  auto uuidHex = uuid.hex();
  auto storagePrefix = File::relativeTo(m_storageDirectory, uuidHex);
  auto backupPrefix = File::relativeTo(m_backupDirectory, uuidHex);

  auto removeIfExists = [](String const& prefix, String const& suffix) {
    if (File::exists(prefix + suffix)) {
      File::remove(prefix + suffix);
    }
  };

  removeIfExists(storagePrefix, ".player");
  removeIfExists(storagePrefix, ".shipworld");

  auto configuration = Root::singleton().configuration();
  unsigned playerBackupFileCount = configuration->get("playerBackupFileCount").toUInt();

  for (unsigned i = 1; i <= playerBackupFileCount; ++i) {
    removeIfExists(backupPrefix, strf(".player.bak{}", i));
    removeIfExists(backupPrefix, strf(".shipworld.bak{}", i));
  }
}

WorldChunks PlayerStorage::loadShipData(Uuid const& uuid) {
  RecursiveMutexLocker locker(m_mutex);
  if (!m_savedPlayersCache.contains(uuid))
    throw PlayerException(strf("No such stored player with UUID '{}'", uuid.hex()));

  String filename = File::relativeTo(m_storageDirectory, strf("{}.shipworld", uuidFileName(uuid)));
  try {
    if (File::exists(filename))
      return WorldStorage::getWorldChunksFromFile(filename);
  } catch (StarException const& e) {
    Logger::error("Failed to load shipworld file, removing {} : {}", filename, outputException(e, false));
    File::remove(filename);
  }

  return {};
}

void PlayerStorage::applyShipUpdates(Uuid const& uuid, WorldChunks const& updates) {
  RecursiveMutexLocker locker(m_mutex);
  if (!m_savedPlayersCache.contains(uuid))
    throw PlayerException(strf("No such stored player with UUID '{}'", uuid.hex()));

  if (updates.empty())
    return;
  String filePath = File::relativeTo(m_storageDirectory, strf("{}.shipworld", uuidFileName(uuid)));
  WorldStorage::applyWorldChunksUpdateToFile(filePath, updates);
}

void PlayerStorage::moveToFront(Uuid const& uuid) {
  m_savedPlayersCache.toFront(uuid);
  writeMetadata();
}

void PlayerStorage::backupCycle(Uuid const& uuid) {
  RecursiveMutexLocker locker(m_mutex);

  auto configuration = Root::singleton().configuration();
  unsigned playerBackupFileCount = configuration->get("playerBackupFileCount").toUInt();
  // FezzedOne: If the player file doesn't exist, don't do anything.
  if (!m_playerFileNames.hasLeftValue(uuid))
    return;
  auto& fileName = uuidFileName(uuid);

  auto path = [&](String const& dir, String const& extension) {
    return File::relativeTo(dir, strf("{}.{}", fileName, extension));
  };

  if (!File::isDirectory(m_backupDirectory)) {
    Logger::info("Creating player backup directory");
    File::makeDirectory(m_backupDirectory);
    return;
  }

  File::backupFileInSequence(path(m_storageDirectory, "player"), path(m_backupDirectory, "player"), playerBackupFileCount, ".bak");
  File::backupFileInSequence(path(m_storageDirectory, "shipworld"), path(m_backupDirectory, "shipworld"), playerBackupFileCount, ".bak");
  File::backupFileInSequence(path(m_storageDirectory, "metadata"), path(m_backupDirectory, "metadata"), playerBackupFileCount, ".bak");
}

void PlayerStorage::setMetadata(String key, Json value) {
  auto& val = m_metadata[std::move(key)];
  if (val != value) {
    val = std::move(value);
    writeMetadata();
  }
}

Json PlayerStorage::getMetadata(String const& key) {
  return m_metadata.value(key);
}

String const& PlayerStorage::uuidFileName(Uuid const& uuid) const {
  if (auto fileName = m_playerFileNames.rightPtr(uuid))
    return *fileName;
  else
    throw PlayerException::format("No matching filename for UUID '{}'", uuid.hex());
}

void PlayerStorage::writeMetadata() {
  JsonArray order;
  for (auto const& p : m_savedPlayersCache)
    order.append(p.first.hex());

  m_metadata["order"] = std::move(order);

  String filename = File::relativeTo(m_storageDirectory, "metadata");
  File::overwriteFileWithRename(Json(m_metadata).printJson(0), filename);
}

} // namespace Star
