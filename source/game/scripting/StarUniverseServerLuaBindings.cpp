#include "StarUniverseServerLuaBindings.hpp"
#include "StarJsonExtra.hpp"
#include "StarLuaGameConverters.hpp"
#include "StarRoot.hpp"
#include "StarSystemWorld.hpp"
#include "StarTeamManager.hpp"
#include "StarUniverseServer.hpp"
#include "StarUuid.hpp"
#include "StarWarping.hpp"

namespace Star {

LuaCallbacks LuaBindings::makeUniverseServerCallbacks(UniverseServer* universe) {
  LuaCallbacks callbacks;

  callbacks.registerCallbackWithSignature<List<ConnectionId>>("clientIds", bind(UniverseServerCallbacks::clientIds, universe));
  callbacks.registerCallbackWithSignature<size_t>("numberOfClients", bind(UniverseServerCallbacks::numberOfClients, universe));
  callbacks.registerCallbackWithSignature<bool, ConnectionId>("isConnectedClient", bind(UniverseServerCallbacks::isConnectedClient, universe, _1));
  callbacks.registerCallbackWithSignature<Maybe<String>, ConnectionId>("clientNick", bind(UniverseServerCallbacks::clientNick, universe, _1));
  callbacks.registerCallbackWithSignature<Maybe<String>, ConnectionId>("clientAccount", bind(UniverseServerCallbacks::clientAccount, universe, _1));
  callbacks.registerCallbackWithSignature<Maybe<bool>, ConnectionId, Maybe<Vec3I>>("hasBuildPermission", bind(UniverseServerCallbacks::hasBuildPermission, universe, _1, _2));
  callbacks.registerCallbackWithSignature<Maybe<ConnectionId>, String>("findNick", bind(UniverseServerCallbacks::findNick, universe, _1));
  callbacks.registerCallbackWithSignature<void, String, Maybe<JsonObject>>("adminBroadcast", bind(UniverseServerCallbacks::adminBroadcast, universe, _1, _2));
  callbacks.registerCallbackWithSignature<void, ConnectionId, String, Maybe<JsonObject>>("adminWhisper", bind(UniverseServerCallbacks::adminWhisper, universe, _1, _2, _3));
  callbacks.registerCallbackWithSignature<bool, ConnectionId>("isAdmin", bind(UniverseServerCallbacks::isAdmin, universe, _1));
  callbacks.registerCallbackWithSignature<bool, ConnectionId>("isGuest", bind(UniverseServerCallbacks::isGuest, universe, _1));
  callbacks.registerCallbackWithSignature<bool, ConnectionId>("canBeAdmin", bind(UniverseServerCallbacks::canBeAdmin, universe, _1));
  callbacks.registerCallbackWithSignature<bool, ConnectionId>("isPvp", bind(UniverseServerCallbacks::isPvp, universe, _1));
  callbacks.registerCallbackWithSignature<void, ConnectionId, bool>("setPvp", bind(UniverseServerCallbacks::setPvp, universe, _1, _2));
  callbacks.registerCallbackWithSignature<bool, ConnectionId>("isLocal", bind(UniverseServerCallbacks::isLocal, universe, _1));
  callbacks.registerCallbackWithSignature<bool, String>("isWorldActive", bind(UniverseServerCallbacks::isWorldActive, universe, _1));
  callbacks.registerCallbackWithSignature<StringList>("activeWorlds", bind(UniverseServerCallbacks::activeWorlds, universe));
  callbacks.registerCallbackWithSignature<RpcThreadPromise<Json>, String, String, LuaVariadic<Json>>("sendWorldMessage", bind(UniverseServerCallbacks::sendWorldMessage, universe, _1, _2, _3));
  callbacks.registerCallbackWithSignature<String, ConnectionId>("clientWorld", bind(UniverseServerCallbacks::clientWorld, universe, _1));
  callbacks.registerCallbackWithSignature<Maybe<String>, ConnectionId>("clientUuid", bind(UniverseServerCallbacks::clientUuid, universe, _1));
  // Novaenia: Callbacks for kicking and banning clients.
  callbacks.registerCallbackWithSignature<void, ConnectionId, Maybe<String>>("disconnectClient", bind(UniverseServerCallbacks::disconnectClient, universe, _1, _2));
  callbacks.registerCallbackWithSignature<void, ConnectionId, Maybe<String>, Maybe<bool>, Maybe<bool>, Maybe<int>>("banClient", bind(UniverseServerCallbacks::banClient, universe, _1, _2, _3, _4, _5));

  callbacks.registerCallback("sendChat", [universe](ConnectionId clientId, Json const& chatMessage) {
    universe->addPendingChatMessage(clientId, ChatReceivedMessage(chatMessage));
  });

  callbacks.registerCallback("clientTeam", [universe](ConnectionId clientId) -> Maybe<String> {
    return universe->clientTeam(clientId);
  });

  callbacks.registerCallback("warpClient", [universe](ConnectionId clientId, String const& warpAction) {
    universe->clientWarpPlayer(clientId, parseWarpAction(warpAction));
  });

  callbacks.registerCallback("flyClientShip", [universe](ConnectionId clientId, Vec3I const& system, Json const& location) {
    universe->clientFlyShip(clientId, system, jsonToSystemLocation(location));
  });

  callbacks.registerCallback("clientShipCoordinate", [universe](ConnectionId clientId) -> Json {
    return universe->clientShipCoordinate(clientId).toJson();
  });

  callbacks.registerCallback("clientShipLocation", [universe](ConnectionId clientId) -> Json {
    return jsonFromSystemLocation(universe->clientShipLocation(clientId));
  });

  callbacks.registerCallback("clientReturnWarp", [universe](ConnectionId clientId) -> Maybe<String> {
    auto returnWarp = universe->clientReturnWarp(clientId);
    return returnWarp ? printWarpAction(*returnWarp) : Maybe<String>{};
  });

  callbacks.registerCallback("clientReviveWarp", [universe](ConnectionId clientId) -> Maybe<String> {
    auto reviveWarp = universe->clientReviveWarp(clientId);
    return reviveWarp ? printWarpAction(*reviveWarp) : Maybe<String>{};
  });

  callbacks.registerCallback("setClientReturnWarp", [universe](ConnectionId clientId, String const& warpAction) {
    universe->setClientReturnWarp(clientId, parseWarpAction(warpAction));
  });

  callbacks.registerCallback("setClientReviveWarp", [universe](ConnectionId clientId, String const& warpAction) {
    universe->setClientReviveWarp(clientId, parseWarpAction(warpAction));
  });

  callbacks.registerCallback("getServerData", [universe](String const& key) -> Json {
    return universe->getServerData(key);
  });

  callbacks.registerCallback("getServerDataPath", [universe](String const& path) -> Json {
    return universe->getServerDataPath(path);
  });

  callbacks.registerCallback("setServerData", [universe](String const& key, Maybe<Json> const& value) {
    if (value)
      universe->setServerData(key, *value);
    else
      universe->eraseServerData(key);
  });

  callbacks.registerCallback("setServerDataPath", [universe](String const& path, Maybe<Json> const& value) {
    if (value)
      universe->setServerDataPath(path, *value);
    else
      universe->eraseServerDataPath(path);
  });

  // Scripted team management. Lets server-side scripts create teams and move players
  // between them without invitations. Every callback here throws a Lua error unless `"allowScriptedTeams"` is
  // set to `true` in the server config. Clients pick up the change on their next periodic team status pull.
  auto requireScriptedTeams = []() {
    if (!Root::singleton().configuration()->get("allowScriptedTeams").optBool().value(false))
      throw StarException("Scripted team management is disabled. Set \"allowScriptedTeams\" to true in the server config to enable it.");
  };
  auto parseTeamUuid = [](String const& hex) -> Maybe<Uuid> {
    try {
      return Uuid(hex);
    } catch (UuidException const&) {
      return {};
    }
  };

  // Returns whether scripted team management is enabled on this server.
  callbacks.registerCallback("scriptedTeamsEnabled", []() -> bool {
    return Root::singleton().configuration()->get("allowScriptedTeams").optBool().value(false);
  });

  // Creates a new team led by the given client, removing them from any current team first.
  // @return The new team's UUID, or nil if the client isn't connected or isn't registered with the team manager yet.
  callbacks.registerCallback("createTeam", [universe, requireScriptedTeams](ConnectionId leaderId) -> Maybe<String> {
    requireScriptedTeams();
    if (auto leaderUuid = universe->uuidForClient(leaderId)) {
      if (auto teamUuid = universe->teamManager()->scriptCreateTeam(*leaderUuid))
        return teamUuid->hex();
    }
    return {};
  });

  // Adds the given client to an existing team, removing them from any other team.
  // @return true on success (or if already a member), false if the client or team doesn't exist or the team is full.
  callbacks.registerCallback("addToTeam", [universe, requireScriptedTeams, parseTeamUuid](ConnectionId clientId, String const& teamUuidHex) -> bool {
    requireScriptedTeams();
    auto playerUuid = universe->uuidForClient(clientId);
    auto teamUuid = parseTeamUuid(teamUuidHex);
    if (!playerUuid || !teamUuid)
      return false;
    return universe->teamManager()->scriptAddToTeam(*playerUuid, *teamUuid);
  });

  // Removes the given client from their current team. A team left with one or fewer members is disbanded.
  // @return true if the client was in a team.
  callbacks.registerCallback("removeFromTeam", [universe, requireScriptedTeams](ConnectionId clientId) -> bool {
    requireScriptedTeams();
    if (auto playerUuid = universe->uuidForClient(clientId))
      return universe->teamManager()->scriptRemoveFromTeam(*playerUuid);
    return false;
  });

  // Makes the given client the leader of their current team.
  // @return true if the client was in a team.
  callbacks.registerCallback("setTeamLeader", [universe, requireScriptedTeams](ConnectionId clientId) -> bool {
    requireScriptedTeams();
    if (auto playerUuid = universe->uuidForClient(clientId))
      return universe->teamManager()->scriptMakeLeader(*playerUuid);
    return false;
  });

  // Gets a team's leader and members.
  // @return nil if no such team exists, otherwise `{leaderUuid = "...", leader = <clientId or nil>,
  //   members = {{uuid = "...", clientId = <clientId or nil>}, ...}}`.
  callbacks.registerCallback("teamInfo", [universe, requireScriptedTeams, parseTeamUuid](String const& teamUuidHex) -> Json {
    requireScriptedTeams();
    auto teamUuid = parseTeamUuid(teamUuidHex);
    if (!teamUuid)
      return Json();
    auto info = universe->teamManager()->scriptTeamInfo(*teamUuid);
    if (!info)
      return Json();
    JsonArray members;
    for (auto const& memberUuid : info->second) {
      JsonObject member{{"uuid", memberUuid.hex()}};
      if (auto memberId = universe->clientForUuid(memberUuid))
        member["clientId"] = *memberId;
      members.append(std::move(member));
    }
    JsonObject result{{"leaderUuid", info->first.hex()}, {"members", std::move(members)}};
    if (auto leaderId = universe->clientForUuid(info->first))
      result["leader"] = *leaderId;
    return result;
  });

  return callbacks;
}

// Gets a list of client ids
//
// @return A list of numerical client IDs.
List<ConnectionId> LuaBindings::UniverseServerCallbacks::clientIds(UniverseServer* universe) {
  return universe->clientIds();
}

// Gets the number of logged in clients
//
// @return An integer containing the number of logged in clients
size_t LuaBindings::UniverseServerCallbacks::numberOfClients(UniverseServer* universe) {
  return universe->numberOfClients();
}

// Returns whether or not the provided client ID is currently connected
//
// @param clientId the client ID in question
// @return A bool that is true if the client is connected and false otherwise
bool LuaBindings::UniverseServerCallbacks::isConnectedClient(UniverseServer* universe, ConnectionId arg1) {
  return universe->isConnectedClient(arg1);
}

// Returns the nickname for the given client ID
//
// @param clientId the client ID in question
// @return A string containing the nickname of the given client
Maybe<String> LuaBindings::UniverseServerCallbacks::clientNick(UniverseServer* universe, ConnectionId arg1) {
  if (universe->isConnectedClient(arg1))
    return universe->clientNick(arg1);
  return {};
}

// FezzedOne: Returns the server account name for the given client ID
//
// @param clientId the client ID in question
// @return A string containing the account name of the given client, or nil if the client connected anonymously
Maybe<String> LuaBindings::UniverseServerCallbacks::clientAccount(UniverseServer* universe, ConnectionId arg1) {
  if (universe->isConnectedClient(arg1))
    return universe->clientAccount(arg1);
  return {};
}

// FezzedOne: Returns whether the client is allowed to spawn worlds / stations in the system where the client's ship is located
//
// @param clientId the client ID in question
// @return True if the client is allowed to spawn worlds in the system where the client's ship is located, false if not
//         or if the client's ship is not currently in a system, nil if there's no connected client with that ID
Maybe<bool> LuaBindings::UniverseServerCallbacks::hasBuildPermission(UniverseServer* universe, ConnectionId arg1, Maybe<Vec3I> arg2) {
  if (universe->isConnectedClient(arg1))
    return universe->clientHasBuildPermissionCallback(arg1, arg2);
  return {};
}

// Returns the client ID for the given nick
//
// @param nick the nickname of the client to search for
// @return An integer containing the clientID of the nick in question
Maybe<ConnectionId> LuaBindings::UniverseServerCallbacks::findNick(UniverseServer* universe, String const& arg1) {
  return universe->findNick(arg1);
}

// Sends a message to all logged in clients
//
// @param message the message to broadcast
// @param metadata optional chat message metadata
// @return nil
void LuaBindings::UniverseServerCallbacks::adminBroadcast(UniverseServer* universe, String const& arg1, Maybe<JsonObject> const& arg2) {
  universe->adminBroadcast(arg1, arg2.value(JsonObject{}));
}

// Sends a message to a specific client
//
// @param clientId the client id to whisper
// @param message the message to whisper
// @param metadata optional chat message metadata
// @return nil
void LuaBindings::UniverseServerCallbacks::adminWhisper(UniverseServer* universe, ConnectionId arg1, String const& arg2, Maybe<JsonObject> const& arg3) {
  ConnectionId client = arg1;
  String message = arg2;
  universe->adminWhisper(client, message, arg3.value(JsonObject{}));
}

// Returns whether or not a specific client is flagged as an admin
//
// @param clientId the client id to check
// @return a boolean containing true if the client is an admin, false otherwise
bool LuaBindings::UniverseServerCallbacks::isAdmin(UniverseServer* universe, ConnectionId arg1) {
  return universe->isAdmin(arg1);
}

// FezzedOne: Returns whether or not a specific client is flagged as a guest or anonymous connection
//
// @param clientId the client id to check
// @return a boolean containing true if the client is logged in anonymously or under a guest account, false otherwise
bool LuaBindings::UniverseServerCallbacks::isGuest(UniverseServer* universe, ConnectionId arg1) {
  return universe->clientIsGuest(arg1).value(false);
}

// FezzedOne: Returns whether or not a specific client is allowed to use `/admin`
//
// @param clientId the client id to check
// @return a boolean containing true if the client is allowed to use `/admin`, false otherwise
bool LuaBindings::UniverseServerCallbacks::canBeAdmin(UniverseServer* universe, ConnectionId arg1) {
  return universe->canBecomeAdmin(arg1);
}

// Returns whether or not a specific client is flagged as pvp
//
// @param clientId the client id to check
// @return a boolean containing true if the client is flagged as pvp, false
// otherwise
bool LuaBindings::UniverseServerCallbacks::isPvp(UniverseServer* universe, ConnectionId arg1) {
  return universe->isPvp(arg1);
}

// Set (or unset) the pvp status of a specific user
//
// @param clientId the client id to check
// @param setPvp set pvp status to this bool, defaults to true
// @return nil
void LuaBindings::UniverseServerCallbacks::setPvp(UniverseServer* universe, ConnectionId arg1, Maybe<bool> arg2) {
  ConnectionId client = arg1;
  bool setPvpTo = arg2.value(true);
  universe->setPvp(client, setPvpTo);
}

// Returns whether the user is local (i.e., the user's client is also the server)
//
// @param clientId The connection ID to check.
// @return A boolean containing true if the client in question is also the server, false otherwise.
bool LuaBindings::UniverseServerCallbacks::isLocal(UniverseServer* universe, ConnectionId arg1) {
  return universe->isLocal(arg1);
}

// Returns whether the user is local (i.e., the user's client is also the server).
//
// @param worldId The world ID to check.
// @return A boolean containing true if the world is active, false otherwise.
bool LuaBindings::UniverseServerCallbacks::isWorldActive(UniverseServer* universe, String const& worldId) {
  return universe->isWorldActive(parseWorldId(worldId));
}

// Returns whether the user is local (i.e., the user's client is also the server)
//
// @return A list of active world IDs.
StringList LuaBindings::UniverseServerCallbacks::activeWorlds(UniverseServer* universe) {
  StringList worlds;
  for (WorldId& world : universe->activeWorlds())
    worlds.append(printWorldId(world));

  return worlds;
}

// Sends a message to a world, returning an RPC promise for that message. Similar to world.sendEntityMessage, but the target is a world's global context and it may be used by universe server scripts.
//
// @param worldId The target world ID to which to send the message.
// @param message A string containing the message name.
// @param args... Optional JSON arguments.
// @return An RPC promise for the sent world message.
RpcThreadPromise<Json> LuaBindings::UniverseServerCallbacks::sendWorldMessage(UniverseServer* universe, String const& worldId, String const& message, LuaVariadic<Json> args) {
  return universe->sendWorldMessage(parseWorldId(worldId), message, JsonArray::from(std::move(args)));
}

// ErodeesFleurs: Returns the world a given player is located on.
//
// @param connectionId The connection ID to check.
// @return A world ID string.
String LuaBindings::UniverseServerCallbacks::clientWorld(UniverseServer* universe, ConnectionId connectionId) {
  return printWorldId(universe->clientWorld(connectionId));
}

// Returns the UUID of a given client.
//
// @param connectionId The connection ID to check.
// @return The UUID, or nil if the connection ID is not connected.
Maybe<String> LuaBindings::UniverseServerCallbacks::clientUuid(UniverseServer* universe, ConnectionId connectionId) {
  if (universe->isConnectedClient(connectionId))
    return universe->uuidForClient(connectionId)->hex();
  else
    return {};
}

// Novaenia: Disconnects (i.e., kicks) the given client from the server.
// @param clientId The client's connection ID.
// @param reason If specified, the disconnection reason that will be shown to the client.
void LuaBindings::UniverseServerCallbacks::disconnectClient(UniverseServer* universe, ConnectionId clientId, Maybe<String> const& reason) {
  return universe->disconnectClient(clientId, reason.value());
}

// Novaenia: Bans the given client from the server.
// @param clientId The client's connection ID.
// @param reason If specified, the ban reason that will be shown to the client.
// @param Whether to ban this user by IP address.
// @param Whether to ban this user by UUID.
// @param A ban timeout in seconds, if specified. Specifying this makes the ban temporary.
void LuaBindings::UniverseServerCallbacks::banClient(UniverseServer* universe, ConnectionId clientId, Maybe<String> const& reason, Maybe<bool> banIp, Maybe<bool> banUuid, Maybe<int> timeout) {
  return universe->banUser(clientId, reason.value(), make_pair(banIp.value(false), banUuid.value(false)), timeout);
}

} // namespace Star
