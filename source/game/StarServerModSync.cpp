#include "StarServerModSync.hpp"
#include "StarAssets.hpp"
#include "StarDataStreamExtra.hpp"
#include "StarLocalization.hpp"
#include "StarLogging.hpp"
#include "StarNetPackets.hpp"
#include "StarRoot.hpp"
#include "StarSteamWorkshopClient.hpp"
#include "StarTime.hpp"
#include "StarUniverseConnection.hpp"

namespace Star {

void ServerModEntry::read(DataStream& ds) {
  ds.read(modId);
  ds.read(workshopId);
  ds.read(name);
  ds.read(version);
  ds.read(localOnly);
  ds.read(required);
}

void ServerModEntry::write(DataStream& ds) const {
  ds.write(modId);
  ds.write(workshopId);
  ds.write(name);
  ds.write(version);
  ds.write(localOnly);
  ds.write(required);
}

DataStream& operator>>(DataStream& ds, ServerModEntry& entry) {
  entry.read(ds);
  return ds;
}

DataStream& operator<<(DataStream& ds, ServerModEntry const& entry) {
  entry.write(ds);
  return ds;
}

void ServerModList::read(DataStream& ds) {
  ds.read(serverName);
  ds.read(serverUuid);
  ds.read(workshopCollectionId);
  ds.read(requireMods);
  ds.read(mods);
}

void ServerModList::write(DataStream& ds) const {
  ds.write(serverName);
  ds.write(serverUuid);
  ds.write(workshopCollectionId);
  ds.write(requireMods);
  ds.write(mods);
}

Maybe<ServerModList> ServerModSync::buildServerModList(Root& root, Uuid const& serverUuid) {
  auto config = root.configuration();
  // The sync settings are grouped under "workshopSync". A setting that is missing or null there
  // is read from its older top-level key, so configs written before the grouping keep working.
  auto workshopSync = config->get("workshopSync");
  auto syncSetting = [&](String const& key) -> Json {
    if (workshopSync.isType(Json::Type::Object)) {
      auto nested = workshopSync.get(key, Json());
      if (!nested.isNull())
        return nested;
    }
    return config->get(key);
  };

  bool shouldSendModList = false;

  ServerModList list;
  auto serverNameJson = config->get("serverName");
  list.serverName = serverNameJson.isType(Json::Type::String) ? serverNameJson.toString() : "An xStarbound Server";
  list.serverUuid = serverUuid;

  auto collectionJson = syncSetting("serverWorkshopCollection");
  if (collectionJson.isType(Json::Type::String)) {
    if (auto parsed = SteamWorkshopClient::parseWorkshopId(collectionJson.toString())) {
      shouldSendModList = true;
      list.workshopCollectionId = *parsed;
    }
  }

  // FezzedOne: Note: `"requireServerMods"` is currently unused. Not planning to implement this
  // unless some server owner actually wants it.
  auto requireJson = config->get("requireServerMods");
  list.requireMods = requireJson.isType(Json::Type::Bool) ? requireJson.toBool() : false;

  StringSet seenModIds;
  StringSet seenWorkshopIds;

  // 1. Explicit serverWorkshopMods list from xserver.config / xclient.config.
  // FezzedOne: Also supports `mod:` entries that look for a mod with the specified internal name to sync with (but not download).
  auto explicitMods = syncSetting("serverWorkshopMods");
  if (explicitMods.isType(Json::Type::Array)) {
    shouldSendModList = true;
    for (auto const& item : explicitMods.iterateArray()) {
      ServerModEntry entry;
      if (item.isType(Json::Type::String)) {
        auto itemStr = item.toString();
        if (itemStr.beginsWith("mod:")) {
          entry.modId = itemStr;
          entry.name = itemStr.substr(4);
        } else if (auto parsed = SteamWorkshopClient::parseWorkshopId(itemStr)) {
          entry.workshopId = *parsed;
          entry.modId = strf("steam:{}", *parsed);
          entry.name = strf("Workshop Mod {}", *parsed);
        } else {
          continue;
        }
        /* FezzedOne: Unused and disabled for now. */
        // } else if (item.isType(Json::Type::Object)) {
        //   try {
        //     String rawWid = item.getString("workshopId", "");
        //     if (auto parsed = SteamWorkshopClient::parseWorkshopId(rawWid))
        //       entry.workshopId = *parsed;
        //     entry.name = item.getString("name", entry.workshopId.empty() ? "Unnamed Mod" : strf("Workshop Mod {}", entry.workshopId));
        //     entry.version = item.getString("version", "");
        //     entry.localOnly = item.getBool("localOnly", false);
        //     // `"required"` is currently unused.
        //     entry.required = item.getBool("required", true);
        //     entry.modId = item.getString("modId",
        //         !entry.workshopId.empty() ? strf("steam:{}", entry.workshopId) : strf("mod:{}", entry.name.toLower()));
        //   } catch (JsonException const&) {
        //     continue;
        //   }
      } else {
        continue;
      }

      if (!entry.modId.empty() && !seenModIds.contains(entry.modId)) {
        seenModIds.add(entry.modId);
        if (!entry.workshopId.empty())
          seenWorkshopIds.add(entry.workshopId);
        list.mods.append(std::move(entry));
      }
    }
  }

  // 2. Auto-detect non-local loaded mods (especially Steam Workshop mods) from active Assets.
  // FezzedOne `"streamEnabled"` now controls specifically whether to automatically scan for installed Workshop mods.
  // Other settings can override the mod list properly now.
  auto streamSetting = syncSetting("streamWorkshopMods");
  bool streamEnabled = streamSetting.isType(Json::Type::Bool) ? streamSetting.toBool() : true;
  if (streamEnabled) {
    shouldSendModList = true;
    if (auto assets = root.assets()) {
      for (auto const& sourcePath : assets->assetSources()) {
        JsonObject metadata;
        try {
          metadata = assets->assetSourceMetadata(sourcePath);
        } catch (StarException const&) {
          continue;
        }

        String name;
        if (auto nameJson = metadata.ptr("name"))
          name = nameJson->isType(Json::Type::String) ? nameJson->toString() : nameJson->repr();
        if (name == "base" || name == "xSBassets")
          continue;

        Maybe<StringList> preloadedPaths;
        try {
          preloadedPaths = assets->assetSourcePaths(sourcePath);
        } catch (StarException const& e) {
          Logger::warn("[xSB] Exception thrown while getting source paths for loaded mods; skipping: {}", e.what());
        }

        bool isLocalOnly = ModProfileManager::isModLocalOnlyByMetadataOrAssets(sourcePath, metadata, preloadedPaths);
        if (isLocalOnly)
          continue;

        auto workshopId = SteamWorkshopClient::detectWorkshopId(sourcePath, metadata);
        // if (!workshopId) continue;
        if (workshopId && seenWorkshopIds.contains(*workshopId))
          continue;

        String canonicalId = ModProfileManager::canonicalModId(sourcePath, metadata, workshopId);
        if (seenModIds.contains(canonicalId))
          continue;

        ServerModEntry entry;
        entry.modId = canonicalId;
        entry.workshopId = workshopId.value("");
        if (auto friendly = metadata.ptr("friendlyName"))
          entry.name = friendly->isType(Json::Type::String) ? friendly->toString() : friendly->repr();
        else if (!name.empty())
          entry.name = name;
        else
          entry.name = canonicalId;

        if (auto ver = metadata.ptr("version"))
          entry.version = ver->isType(Json::Type::String) ? ver->toString() : ver->repr();

        entry.localOnly = false;
        entry.required = true;

        seenModIds.add(entry.modId);
        if (!entry.workshopId.empty())
          seenWorkshopIds.add(entry.workshopId);
        list.mods.append(std::move(entry));
      }
    }
  }

  return shouldSendModList ? list : Maybe<ServerModList>{};
}

ServerModProbeResult ServerModSync::probeServerModList(UniverseConnection connection, unsigned timeoutMs) {
  ServerModProbeResult result;
  try {
    auto request = make_shared<ProtocolRequestPacket>(xSbModListQueryProtocolVersion);
    request->setCompressionMode(PacketCompressionMode::Disabled);
    connection.pushSingle(request);
    connection.sendAll(timeoutMs);

    connection.receiveAny(timeoutMs);
    auto response = as<ProtocolResponsePacket>(connection.pullSingle());
    if (!response) {
      result.error = String("Timed out waiting for server mod list response");
      return result;
    }

    if (!response->allowed) {
      // Vanilla 1.4.4 / OpenStarbound / older xSB server or streaming disabled.
      result.supported = false;
      return result;
    }

    // Server accepted the mod list query; receive the streamed ServerModListPacket.
    auto modPacket = as<ServerModListPacket>(connection.pullSingle());
    if (!modPacket) {
      connection.receiveAny(timeoutMs);
      modPacket = as<ServerModListPacket>(connection.pullSingle());
    }

    if (!modPacket) {
      result.error = String("Server accepted mod query but did not send ServerModListPacket");
      return result;
    }

    result.supported = true;
    result.modList = std::move(modPacket->modList);
  } catch (std::exception const& e) {
    result.error = String(strf("Mod list probe failed: {}", e.what()));
  }
  return result;
}

String ServerModSync::makeServerTrustKey(Uuid const& serverUuid, String const& serverDisplayAddress) {
  String hex = serverUuid.hex();
  // Avoid treating an all-zero default Uuid as a unique server identity.
  if (!hex.empty() && hex != "00000000000000000000000000000000")
    return strf("uuid:{}", hex);
  return strf("addr:{}", serverDisplayAddress.trim().toLower());
}

bool ServerModSync::isServerTrusted(ConfigurationPtr const& config, String const& serverKey) {
  if (!config || serverKey.empty())
    return false;
  auto trusted = config->get("trustedModServers");
  if (trusted.isType(Json::Type::Object))
    return trusted.contains(serverKey);
  if (trusted.isType(Json::Type::Array)) {
    for (auto const& v : trusted.iterateArray()) {
      if (v.isType(Json::Type::String) && v.toString() == serverKey)
        return true;
    }
  }
  return false;
}

void ServerModSync::markServerTrusted(ConfigurationPtr const& config, String const& serverKey, String const& serverName) {
  if (!config || serverKey.empty())
    return;
  JsonObject trustedObj;
  auto existing = config->get("trustedModServers");
  if (existing.isType(Json::Type::Object)) {
    trustedObj = existing.toObject();
  } else if (existing.isType(Json::Type::Array)) {
    for (auto const& v : existing.iterateArray()) {
      if (v.isType(Json::Type::String))
        trustedObj[v.toString()] = JsonObject{{"trusted", true}};
    }
  }
  trustedObj[serverKey] = JsonObject{
      {"serverName", serverName},
      {"trustedAtEpoch", static_cast<int64_t>(Time::timeSinceEpoch())}};
  config->set("trustedModServers", trustedObj);
}

String ServerModSync::formatSecurityWarning(
    ServerModList const& serverList,
    String const& serverDisplayAddress,
    List<ServerModEntry> const& missingWorkshopMods,
    size_t totalStreamedMods) {
  // String downloadTag = Localization::getString("serverModWarning.downloadTag", " (download)");
  //
  // StringList previewLines;
  // size_t maxPreview = 6;
  // size_t shown = 0;
  // auto appendPreview = [&](ServerModEntry const& entry, String const& tag) {
  //   if (shown >= maxPreview)
  //     return;
  //   if (!entry.workshopId.empty()) {
  //     previewLines.append(Localization::format(
  //         "serverModWarning.modEntryWorkshop",
  //         "  - <name> [Workshop #<workshopId>]<tag>",
  //         {{"name", entry.name}, {"workshopId", entry.workshopId}, {"tag", tag}}));
  //   } else {
  //     previewLines.append(Localization::format(
  //         "serverModWarning.modEntryLocal",
  //         "  - <name><tag>",
  //         {{"name", entry.name}, {"tag", tag}}));
  //   }
  //   ++shown;
  // };
  //
  // for (auto const& m : missingWorkshopMods)
  //   appendPreview(m, downloadTag);
  // for (auto const& m : serverList.mods) {
  //   if (shown >= maxPreview)
  //     break;
  //   bool alreadyShown = false;
  //   for (auto const& miss : missingWorkshopMods) {
  //     if (miss.modId == m.modId) {
  //       alreadyShown = true;
  //       break;
  //     }
  //   }
  //   if (!alreadyShown)
  //     appendPreview(m, "");
  // }
  //
  // String remainingNote;
  // if (totalStreamedMods > shown) {
  //   remainingNote = Localization::format(
  //       "serverModWarning.moreMods",
  //       "\n  ... and <count> more mod(s).",
  //       {{"count", toString(totalStreamedMods - shown)}});
  // }

  String collectionLine;
  if (!serverList.workshopCollectionId.empty()) {
    collectionLine = Localization::format(
        "serverModWarning.collectionLine",
        "\n^yellow;Workshop collection:^reset; #<collectionId>",
        {{"collectionId", serverList.workshopCollectionId}});
  }

  return Localization::format(
      "serverModWarning.message",
      // "^orange;SECURITY WARNING - UNKNOWN SERVER^reset;\n\n"
      "Server '<serverName>' (<address>) wants to stream <totalMods> mod(s) (<missingMods> to download).<collectionLine>\n"
      "Avoid syncing mods from untrusted servers. "
      // "Streamed mods:\n<modList><remainingNote>\n\n"
      "^orange;If enabled, your saves will be isolated for this mod collection.^reset;",
      {
          {"serverName", serverList.serverName},
          {"address", serverDisplayAddress},
          {"totalMods", toString(totalStreamedMods)},
          {"missingMods", toString(missingWorkshopMods.size())},
          {"collectionLine", collectionLine},
          // {"modList", previewLines.join("\n")},
          // {"remainingNote", remainingNote},
      });
}

ServerModSyncPlan ServerModSync::planSync(
    ServerModList const& serverList,
    String const& serverDisplayAddress,
    List<ModEntry> const& localMods,
    ModProfileManager const& profileManager,
    ConfigurationPtr const& config,
    StringList const& localWorkshopSearchRoots,
    std::function<Maybe<String>(String const&)> const& ugcResolver) {
  ServerModSyncPlan plan;
  plan.serverKey = makeServerTrustKey(serverList.serverUuid, serverDisplayAddress);
  plan.serverIsTrusted = isServerTrusted(config, plan.serverKey);

  // Index locally discovered mods by canonical ID and Workshop ID.
  StringMap<ModEntry const*> localById;
  StringMap<ModEntry const*> localByWorkshopId;
  for (auto const& mod : localMods) {
    localById[mod.id] = &mod;
    if (mod.workshopId && !mod.workshopId->empty())
      localByWorkshopId[*mod.workshopId] = &mod;
  }

  // Keep user's currently enabled local-only (client-side) mods active.
  for (auto const& mod : localMods) {
    if (mod.isCore || (mod.enabled && mod.isLocalOnly))
      plan.targetEnabledModIds.add(mod.id);
  }

  bool needsModEnableOrDownload = false;

  for (auto const& serverMod : serverList.mods) {
    if (serverMod.localOnly)
      continue;

    // Every non-local server mod contributes to the isolated save combination key.
    plan.nonLocalModIdsForSave.append(serverMod.modId);

    ModEntry const* foundLocal = nullptr;
    if (!serverMod.workshopId.empty()) {
      if (auto p = localByWorkshopId.ptr(serverMod.workshopId))
        foundLocal = *p;
    }
    if (!foundLocal) {
      if (auto p = localById.ptr(serverMod.modId))
        foundLocal = *p;
    }

    if (foundLocal) {
      plan.targetEnabledModIds.add(foundLocal->id);
      if (!foundLocal->enabled)
        needsModEnableOrDownload = true;
    } else if (!serverMod.workshopId.empty()) {
      // Check if available in Steam UGC or local workshop roots even if not yet mounted.
      if (auto localDir = SteamWorkshopClient::findLocalWorkshopDirectory(
              serverMod.workshopId, localWorkshopSearchRoots, ugcResolver)) {
        if (!plan.resolvedWorkshopDirsToMount.contains(*localDir))
          plan.resolvedWorkshopDirsToMount.append(*localDir);
        plan.targetEnabledModIds.add(serverMod.modId);
        needsModEnableOrDownload = true;
      } else {
        plan.missingWorkshopMods.append(serverMod);
        plan.targetEnabledModIds.add(serverMod.modId);
        needsModEnableOrDownload = true;
      }
    } else {
      plan.missingNonWorkshopMods.append(serverMod);
    }
  }

  // Resolve save directories strictly from ALL non-local mods (ignoring client-side local-only mods!).
  plan.targetSaveDirectories = profileManager.resolveSaveDirectories(plan.nonLocalModIdsForSave);

  // Classic security warning whenever an unknown server wants to stream/download/load external mods.
  bool hasStreamedMods = !serverList.mods.empty() || !serverList.workshopCollectionId.empty();
  if (!plan.serverIsTrusted && hasStreamedMods && (needsModEnableOrDownload || !plan.missingWorkshopMods.empty() || !serverList.mods.empty())) {
    plan.requiresSecurityWarning = true;
    plan.securityWarningMessage = formatSecurityWarning(
        serverList, serverDisplayAddress, plan.missingWorkshopMods, serverList.mods.size());
  }

  return plan;
}

} // namespace Star
