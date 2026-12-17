#ifndef STAR_SERVER_MOD_SYNC_HPP
#define STAR_SERVER_MOD_SYNC_HPP

#include "StarConfiguration.hpp"
#include "StarDataStream.hpp"
#include "StarModProfileManager.hpp"
#include "StarString.hpp"
#include "StarUuid.hpp"

#include <functional>

namespace Star {

STAR_CLASS(Root);
class UniverseConnection;

// Single mod entry advertised by a server during pre-connect mod list streaming.
struct ServerModEntry {
  String modId;      // Canonical ID (e.g. "steam:1543219534" or "mod:mymod")
  String workshopId; // Steam Workshop PublishedFileId, empty if non-Workshop
  String name;       // Human-readable mod name
  String version;
  bool localOnly = false;
  bool required = true;

  void read(DataStream& ds);
  void write(DataStream& ds) const;
};

DataStream& operator>>(DataStream& ds, ServerModEntry& entry);
DataStream& operator<<(DataStream& ds, ServerModEntry const& entry);

// Complete streamed mod manifest advertised by an xStarbound server.
struct ServerModList {
  String serverName;
  Uuid serverUuid;
  String workshopCollectionId;
  bool requireMods = false;
  List<ServerModEntry> mods;

  void read(DataStream& ds);
  void write(DataStream& ds) const;
};

// Result of probing a server before character selection.
struct ServerModProbeResult {
  bool supported = false;
  Maybe<String> error;
  ServerModList modList;
};

// Client-side plan computed from a streamed ServerModList and local ModProfileManager.
struct ServerModSyncPlan {
  String serverKey;
  bool serverIsTrusted = false;
  bool requiresSecurityWarning = false;

  List<ServerModEntry> missingWorkshopMods;
  List<ServerModEntry> missingNonWorkshopMods;
  StringList resolvedWorkshopDirsToMount;
  StringSet targetEnabledModIds;
  StringList nonLocalModIdsForSave;
  SaveDirectories targetSaveDirectories;

  String securityWarningMessage;
};

class ServerModSync {
public:
  // Server-side: builds the server's streamed Workshop/mod manifest from active asset sources
  // and the "workshopSync" configuration ("streamWorkshopMods", "serverWorkshopMods",
  // "serverWorkshopCollection").
  static Maybe<ServerModList> buildServerModList(Root& root, Uuid const& serverUuid);

  // Client-side: performs a backward-compatible pre-connect probe on an open UniverseConnection.
  // Returns supported=false cleanly if the remote server is vanilla 1.4.4 / oSB / older xSB.
  static ServerModProbeResult probeServerModList(UniverseConnection connection, unsigned timeoutMs = 5000);

  // Computes which mods must be downloaded/enabled, whether an unknown-server security warning
  // must be shown, and which non-local save directories (player + universe) to swap to.
  static ServerModSyncPlan planSync(
      ServerModList const& serverList,
      String const& serverDisplayAddress,
      List<ModEntry> const& localMods,
      ModProfileManager const& profileManager,
      ConfigurationPtr const& config,
      StringList const& localWorkshopSearchRoots,
      std::function<Maybe<String>(String const&)> const& ugcResolver = {});

  // Builds a stable trust key for a server (UUID when non-empty, else display address).
  static String makeServerTrustKey(Uuid const& serverUuid, String const& serverDisplayAddress);

  // Checks / persists user trust decisions in configuration ("trustedModServers").
  static bool isServerTrusted(ConfigurationPtr const& config, String const& serverKey);
  static void markServerTrusted(ConfigurationPtr const& config, String const& serverKey, String const& serverName);

  // Formats the classic security reminder shown before downloading/applying mods from an unknown server.
  static String formatSecurityWarning(
      ServerModList const& serverList,
      String const& serverDisplayAddress,
      List<ServerModEntry> const& missingWorkshopMods,
      size_t totalStreamedMods);
};

} // namespace Star

#endif
