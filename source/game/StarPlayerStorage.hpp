#ifndef STAR_PLAYER_STORAGE_HPP
#define STAR_PLAYER_STORAGE_HPP

#include "StarOrderedMap.hpp"
#include "StarUuid.hpp"
#include "StarPlayerFactory.hpp"
#include "StarThread.hpp"
#include "StarWorldStorage.hpp"
#include "StarStatistics.hpp"

namespace Star {

class PlayerStorage {
public:
  typedef function<bool(Uuid const&)> FilterCallback;

  PlayerStorage(String const& storageDir);
  ~PlayerStorage();

  // Returns the active player storage directory path.
  String storageDirectory() const;

  // Flushes current metadata and switches to a different player storage directory
  // (used when swapping save profiles across modpacks or multiplayer servers).
  void switchStorageDirectory(String const& newStorageDir);

  // Re-validates cached player entries from disk against the current asset/species databases.
  void reload();

  size_t playerCount(FilterCallback filter = {}, String const& searchStr = "");
  List<Uuid> playerUuids(FilterCallback filter = {}, String const& searchStr = "");
  // Returns nothing if index is out of bounds.
  Maybe<Uuid> playerUuidAt(size_t index, FilterCallback filter = {}, String const& searchStr = "");
  // Returns nothing if name doesn't match a player.
  Maybe<Uuid> playerUuidByName(String const& name, Maybe<Uuid> except = {});
  List<Uuid> playerUuidListByName(String const& name, Maybe<Uuid> except);

  // Also returns the diskStore Json if needed.
  Json savePlayer(PlayerPtr const& player);

  Maybe<Json> maybeGetPlayerData(Uuid const& uuid);
  Json getPlayerData(Uuid const& uuid);
  PlayerPtr loadPlayer(Uuid const& uuid);
  void deletePlayer(Uuid const& uuid);

  WorldChunks loadShipData(Uuid const& uuid);
  void applyShipUpdates(Uuid const& uuid, WorldChunks const& updates);

  // Move the given player to the top of the player ordering.
  void moveToFront(Uuid const& uuid);

  // Copy all the player relevant files for this uuid into .bak1 .bak2 etc
  // files for however many backups are configured
  void backupCycle(Uuid const& uuid);

  // Get / Set PlayerStorage global metadata
  void setMetadata(String key, Json value);
  Json getMetadata(String const& key);

private:
  void loadFromDisk();
  String const& uuidFileName(Uuid const& uuid) const;
  void writeMetadata();

  mutable RecursiveMutex m_mutex;
  String m_storageDirectory;
  String m_backupDirectory;
  OrderedHashMap<Uuid, Json> m_savedPlayersCache;
  BiMap<Uuid, String> m_playerFileNames;
  JsonObject m_metadata;
};

}

#endif
