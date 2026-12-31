![xStarbound logo](logo.png)

# xStarbound

This is a fork of Starbound's source code; all credit for the original code goes to the respective authors. Contributions are welcomed. You **must** own a copy of Starbound to use xStarbound. Base game assets are not provided for obvious reasons.

## **Download the latest release for Linux and Windows [here](https://github.com/xStarbound/xStarbound/releases/latest).**

## Download the v5.2 pre-release (adds performance optimisations) [here](https://github.com/xStarbound/xStarbound/releases/tag/v5.2-pre-2).

**Older releases [are also available](https://github.com/xStarbound/xStarbound/releases). FreeBSD builds are available on [GitHub CI](https://github.com/xStarbound/xStarbound/actions).**

## Features and fixes

### Main features and fixes

- **Overhauled OpenGL renderer (xGL) in v5.2+, bringing massive performance optimisations for heavy modpacks and «potato» systems (@Renkoto, AI-assisted). Included are performance fixes for heavy fog/blizzard/sandstorm weather, tile rendering optimisations and more.** The optimisations are configurable. See [`$docs/rendering/optimizations.md`](doc/rendering/optimizations.md) for details and settings.
- **Advanced mod and save management in v5.1+, with quality-of-life features.** xClient significantly updates Starbound's mod manager (nearly useless in retail) and adds a save manager on top, plus a quick-access Workshop button and quite a few QoL features for mod management. (By @Rebta; AI-generated code. Some additions by @FezzedOne.)
  - Mod/asset files can be hot-swapped (including mod additions and removals) on xClient; reload at the title screen or in xClient's mod manager. Also added full granular mod loading support.
  - Mods can be enabled or disabled in xClient's mod manager without restarting the client.
  - Mod lists and Workshop collections can be tied to mod profiles, which can optionally be bound to isolated player/universe save directories, with the ability to hot-swap save profiles at the tile screen. This is optional; you can instead opt to use one unified save directory across all mod lists and profiles. If you prefer save isolation, you can also duplicate saves into new mod profiles in the save manager.
    - One caveat: The `$storage/modstorage` directory currently persists across all profiles tied to a given xStarbound installation even with save isolation enabled, so mod settings and caches stored there are global.
  - Mods with missing or circular dependencies no longer crash xClient on startup or mod reloads, but are now safely not loaded. There are extra fallbacks for when mods fail to load, and holding **<kbd>Shift</kbd>** when xClient starts up goes into a «safe mode» that unloads all mods, like on tModLoader. If the «safe mode» is triggered on startup, a «Mods were not loaded» warning dialogue pops up when xClient gets to the title screen. (Mostly @fezzedone.)
  - You can mark client-side mods as «local only» (and thus persistent) for the purpose of server synchronisation and mod profile swaps. This can come in handy if there are client-side mods you like to use with all your servers or modpacks. Additionally, any mod author can declare a mod to be client-sided by setting any one of `"localOnly"`, `"clientSide"` or `"serverOptional"` to `true` in its metadata file; xClient automatically marks such mods local-only. Failing that, xClient scans a mod's assets and automatically marks certain mods (shader, UI changes, fonts, music/audio, fonts, cinematics) it can confirm are client-side as «local only».
- **Server mod synchronisation in v5.1+.** xClient attempts to synchronise non-client-side Workshop mods and reload with them enabled when connecting to a compatible server or P2P host with mod synchronisation enabled. By default, detected Steam Workshop mods are automatically synchronised for seamless server/session switches! Mod synchronisation uses the Steam Workshop for mod downloads and requires xStarbound v5.1+ (or a protocol-compatible server) on the server, and your server's mods need to be publicly available on the Workshop. The netcode used for synchronisation is seamlessly compatible with non-xStarbound clients and servers that don't support it. (By @Rebta; AI-generated code.)

  Several optional settings have been added to `xserver.config` (and `xclient.config` on Steam P2P hosts):
  - `"workshopSync"`: JSON object grouping the synchronisation settings below. These settings are also detected at the top level of the configuration file if missing from (or `null` in) `"workshopSync"`.
    - `"streamWorkshopMods"`: Boolean; defaults to `true`. If `true`, automatically requests supported xClient v5.1+ clients to synchronise with all detected installed Workshop mods (with Workshop IDs) on the server or host, in addition to any other mods specified in `"specifiedWorkshopMods"` and any collection specified with `"serverWorkshopCollection"`.
    - `"serverWorkshopMods"`: Array of string Workshop IDs or URLs for mods. If present, the server tells supported xClient clients to synchronise the provided Workshop mod list, in addition to any other mods detected if `"streamWorkshopMods"` is enabled and any specified `"serverWorkshopCollection"`.
      May also contain string non-Workshop mod IDs prefixed with `mod:`. Anything following that prefix is an internal mod name to check for synchronisation; for example, `"mod:xSBCompat"` tells the client to enable and load `"xSBCompat"` if installed on its end. If a non-Workshop mod is not installed and loadable on the client, it is currently skipped. Make sure to tell players to manually install any non-Workshop mods that are required (not optional) to play on the server, or put those required mods on the Workshop.
    - `"serverWorkshopCollection"`: String Workshop collection ID or URL. If present, the server tells supported xClient clients to synchronise the provided Workshop mod collection, in addition to any other mods detected if `"streamWorkshopMods"` is enabled and any explicitly specified «loose» mods in `"serverWorkshopMods"`.
  - `"requireServerMods"`: Boolean; defaults to `false`. Currently unused.
  - `"steamWorkshopDirectory"`: String file path. If specified, xServer (or an xClient host) checks this directory for mods with Workshop IDs to stream to xClient clients. Useful on dedicated servers. Not allowed to be modified by Lua `root` and `assets` configuration bindings.

  If none of `"streamWorkshopMods"`, `"serverWorkshopMods"` and `"serverWorkshopCollection"` is present, no mod synchronisation happens. An empty `"serverWorkshopMods"` array (rather than `null` or an unspecified value) requests xClient v5.4+ clients to unload all mods that aren't marked «local only» (client-side).

  _For technical users:_ An additional `"trustedModServers"` configuration setting was added to store a list of trusted servers on xClient. Like `"steamWorkshopDirectory"`, this key cannot be modified by Lua `root` and `assets` configuration bindings. If needed, mod synchronisation can be bypassed by prepending `@` to the server URL/IP address on the connection screen. Non-Steam mods are also synchronised (but not automatically downloaded).

  _UX change:_ xClient reverses the muliplayer UX flow at the title screen, which now presents the server connection/selection screen first, then shows the character selection screen after clicking **Connect** or hitting **<kbd>Enter</kbd>**. Think _Project Zomboid_ with its per-server saves. This UX change was technically necessary to implement mod synchronisation and save isolation.

  _Non-Steam users:_ If Steam isn't running or xClient is built without Steam support, mod synchronisation is still attempted. In this case, xClient will toggle «non-local» mods you already have accessible to your xClient install (even if disabled or unloaded) as needed to synchronise mods with the server, but mods you don't have will _not_ be automatically downloaded from the Workshop. Synchronisation may fail if you don't have all the needed mods available to your xClient install.

- **Control multiple characters on a single client! Is fully multiplayer-compatible. By @fezzedone.**
  - `/add` and `/adduuid`: Loads and adds a player character from your saves.
  - `/swap` and `/swapuuid`: Swaps to a different character. If the character isn't loaded, replaces your current character.
  - `/remove` and `/removeuuid`: Removes a character you're not currently controlling.
  - There are some game balance restrictions — dead characters won't respawn until you beam to your ship. The restrictions can be disabled via the Lua API on a per-character basis. Additionally, if save isolation is enabled, only characters tied to a particular mod/save profile are available.
- **An in-game character editor — use `/editor`.** Works properly with modpacks too. By @fezzedone.
- **Inventory and action bar expansion (or reduction) mods are now fully compatible with vanilla multiplayer with no changes needed on the mod's part.** Just set `"inventorySpoofing"` to `true` in your `xclient.config` to use your inventory and action bar mods in multiplayer! Additionally, regardless of that setting, these mods can be safely added or removed without item loss or crashes as long as characters are loaded in xStarbound. Added by @WasabiRaptor and @fezzedone.
  - Loading a character after changes to inventory or action bar mods will drop any items that no longer fit on the ground beside the player (which will be picked up if there still is inventory space), instead of showing an error dialogue.
  - _Warning for users of vanilla clients and other client mods:_ If you load any characters that have had their inventories resized but haven't yet dropped overflowed items on a non-xStarbound client — this can happen if you open xStarbound after changing mods, but don't actually load some characters before switching to another client — you may lose items, so load your characters in xStarbound and save your items first!
  - `"inventorySpoofing"` is disabled by default to avoid unintuitive behaviour that can prevent xClient users from joining servers running the same inventory / action bar mods or cause certain other minor issues (especially with modded keycard items). Turn it on in game with `/setclientconfig inventorySpoofing true`, then relog (onto a server without inventory mods installed) or restart your client (if you want to install inventory mods).
  - The networked inventory and action bar config can be configured separately with a patch to `$assets/player.config`; see [`$src/assets/xSBassets/player.config.patch`](https://github.com/fezzedone/xStarbound/blob/main/assets/xSBassets/player.config.patch) for the new parameters. Such a patch mod is _required_ for an xClient client with `"inventorySpoofing"` enabled to join a non-xServer server with inventory or action bar mods installed, but allows joining the server with mismatched mods (assuming mismatched assets are allowed).
- **As of v4.0+, xServer (the xStarbound server) supports scriptable functionality previously confined to wrappers like [StarryPy3k](https://github.com/StarryPy/StarryPy3k) (by @fezzedone), including:**
  - **Permission-based build protection for worlds and systems, complete with optional container modification/viewing protection and automatic shipworld protection and claims.** Includes protection against spawning or removing entities not controlled by the player's own client (except item drops, which cannot run scripts).
  - Dedicated guest accounts and the ability to detect and handle anonymous connections in server-side scripts.
  - Scriptable connection handling, allowing mods to run, e.g., IP address checks on connecting players.
  - Account- and UUID-based world claims.
  - Chat message creation, filtering and redirection. This can be used for permission-based nickname colouring, server and world MOTDs, profanity filtering, etc.
  - Permission control, including world claim support, for entity messages handled by the server.

  See [`$docs/lua/lua.md`](doc/lua/lua.md), [`$docs/lua/world.md`](doc/lua/world.md) and [`$docs/lua/universeserver.md`](doc/lua/universeserver.md) for more.

  **An xServerHelper utility mod is available.** This mod adds a `/claim` command for setting world protection and claims, as well as an optional user account registration command and several admin commands for viewing and changing the server configuration without having to restart xServer. Download xServerHelper on [the releases page](https://github.com/xStarbound/xStarbound/releases/latest).

- **Heavy optimisations to image directive parsing and processing, making those generated clothes and objects much less of an FPS tank and stuttering trigger.** Optimisations include caching already parsed directives, which works well in conjunction with Starbound's image caching. By @LumiKalt, with some optimisations by @FezzedOne and @Novaenia.
  - Also added configurable limits on image directive parsing and processing to prevent certain exploits (by @FezzedOne).
- **Various other optimisations (@fezzedone, @novaenia, @WasabiRaptor).**
- **Lots and lots of crash fixes (mostly @fezzedone, plus a few by @novaenia).**
- **Various security fixes and checks by @Lonaasan and @fezzedone for both xServer (xStarbound's server) and xClient (xStarbound's client).**

### Building

- **As of v4.2, xStarbound supports a new «creative mode» (by @fezzedone) that bypasses various placement restrictions applied to tiles, objects, plants and liquids.** Its status is controlled by the `"bypassBuildChecks"` world property on a given world; if `true`, «creative mode» is enabled for that world. On xServer, build permission (or admin access) is required to toggle «creative mode» on a world. [xWEdit](https://github.com/FezzedOne/xWEdit) provides a `/creative` command for toggling «creative mode». More details:
  - The following «creative mode» features require xClient v4.2+, but do not require xServer in multiplayer:
    - Non-consumable material, liquid and object items.
    - Instant tree growth upon placement.
    - Unrestricted object placement: Allows objects to be placed in mid-air or overlapping tiles, plants or other objects.
  - The following «creative mode» features require xServer v4.2+ / hosting xClient v4.2+ but _not_ xClient on the client's end in multiplayer, or xClient v4.2+ in single-player:
    - Ability to remove tiles, plants and objects without removing objects or plants anchored to them. Note that liquids still remove hydrophobic objects (like vanilla torches) even with «creative mode» enabled, because if this exception weren't made, hydrophobic objects would still plop off anyway as soon as «creative mode» is disabled.
    - Ability to place or remove gravity-affected tiles without them falling.
    - Ability to place or remove liquids without «proccing» falling tiles or flows of liquids other than what you're placing.
    - Ability to remove unbreakable objects as if they are breakable.
  - The following «creative mode» features require _both_ xServer / hosting xClient v4.2+ _and_ xClient v4.2+ on the client's end in multiplayer, or xClient v4.2+ in single-player:
    - In-place tile replacement. Works with all placeable material items.
    - Mid-air tile placement with placeable material items.
    - Removal of all other tile placement restrictions.
- **Resizable tile placement areas (@novaenia).** Find the keybinds in the **Mod Binds** settings.
- **Client-side tile placement prediction (by @novaenia).** This makes building feel less laggy.
- **Client- and server-side support for placing foreground tiles with a custom collision type (@novaenia; requires an xServer/OpenStarbound server or an xClient/OpenStarbound/oSBM host).** Compatible with the collision modifier feature of OpenStarbound clients. [xWEdit](https://github.com/fezzedone/xWEdit), a fork of WEdit with support for these features, is available; xWEdit requires xClient for full client-side functionality, but partially works with OpenStarbound clients.
  - Additionally, objects can be placed under non-solid foreground tiles (@novaenia).
- **Platforms can be placed as background tiles (@FezzedOne, based on the same feature by @SilverSokolova in OpenStarbound).**
- **Script support for placing tiles in mid-air, not connected to existing ones, via an extra argument to `world.placeMaterial()` (requires _both_ xClient and, in multiplayer, xServer/xClient on the host).** By @fezzedone.
- Support for `"animationCustom"` in object instance parameters (@fezzedone). xClient clients can see custom sprites and the like set up in an object's instance parameters, within certain limitations (no custom transformation group changes, for instance). These limitations don't apply if both the server and all clients are running xStarbound (avoiding synchronisation issues that may cause kicks or derendering).
- Support for `"defaultImageKeys"` in object orientation parameters. `"defaultImageKeys"` is an optional JSON object whose keys are substitution tags and values are string replacements. Substitutions apply to tags used in image paths specified for the orientation in question; they can be used for setting up default animation frames, default `"color"` specifiers other than `"default"`, and the like. For retail compatibility, a `"color": "default"` key is implicitly inserted if not otherwise defined. By @WasabiRaptor.

### Cosmetics

- **Wardrobe interface with 16 extended cosmetic slots.** By @fezzedone; UI by @unitgx48. Compatible with vanilla multiplayer (thanks to @novaenia) and cross-compatible with OpenStarbound (and forks), but other players must have xClient or OpenStarbound to see extended-slot cosmetics. xClient users can see all OpenStarbound cosmetics; OpenStarbound client users can see most cosmetics in xStarbound's wardrobe except the four «back» slots.
- **Support for underlaying and overlaying cosmetic items, by @fezzedone.** Two types of layering are supported:
  - _Underlays:_ You can right-click an item in any armour or inventory slot to _underlay_ it below any item in the associated cosmetic slot. Underlaid items have a red border by default. For instance, you can layer a wig under a hat by putting the hat in the cosmetic slot, the wig in the armour slot and right-clicking the wig. Underlaid armour grants its usual effects; note that particle effects associated with an underlaid item as `"effectSources"` won't spawn, even if the underlaid item is visible. Underlaid items are indicated with a red border.
  - _Overlays:_ You can right-click while holding **<kbd>Shift</kbd>** with an armour or clothing item in your swap slot to stack and overlay it onto another armour or clothing item of the same slot type in your armour slots or inventory — you can stack as many items as you want! To remove or «pop» the topmost item from an overlay stack, **<kbd>Shift</kbd> + Right Click** with an _empty_ swap slot — you'll see the «popped» item in your swap slot. Items are layered in the order they are stacked, with the lowest-layered item (aside from underlays) being the base item shown in the tooltip. Stacked cosmetic items have a red stack count indicator, and their tooltip preview shows what the entire stack looks like on your player. Overlaid cosmetic items do _not_ give players any additional game effects or spawn particles — they are purely cosmetic.

  Underlaid items can have overlays. This client feature is compatible with vanilla multiplayer, but other players must have xClient to see your underlays and overlays.
  - _Network compatibility note:_ This cross-client cosmetics compatibility does not work in the OpenStarbound-to-xStarbound direction (but does the other way around!) for OpenStarbound v0.1.11+ clients connected to OpenStarbound v0.1.11+ servers, unless the OpenStarbound clients are connected in legacy mode.

- **Support for OpenStarbound cosmetic features (left-facing «flipped» clothing directives for custom items, humanoid config overrides, custom armour hiding, middle-clicking to hide armour) by @novaenia.** Tweaked for xStarbound by @fezzedone, including support for `"flipDirectives"` in `/render` and overridden movement parameters in humanoid config overrides.
- **New optional `"xSBdirectives"` and `"xSBflipDirectives"` instance parameters for cosmetic items, by @fezzedone.** These override the standard `"directives"` and `"flipDirectives"` parameters when present and support animator-like substitution tags. And yes, xClient networks these parameters and any substitutions in a fully multiplayer-compatible manner that allows stock and OpenStarbound client users to see your worn items with `"xSBdirectives"` and `"xSBflipDirectives"` exactly as they appear to xClient users, so there's no need to worry about the clients other people are using! Stock client users can even see the left-facing sprites on your flippable clothing/cosmetic items if you use `"xSBflipDirectives"` instead of `"flipDirectives"` (and you're facing left, of course). See [`$docs/cosmetics.md`](doc/cosmetics.md) for more info.
- **Support for humanoid `"identity"` and `"movementController"` overrides, by @fezzedone.** These allow cosmetic items to change your humanoid appearance/sprites or movement parameters when worn. The overrides also support substitution tags. If you use the new boolean `"broadcast"` parameter in `"identity"`, any visual `"identity"` overrides are networked in a way that allows stock and OpenStarbound client users to see them, including tag substitutions. See [`$docs/cosmetics.md`](doc/cosmetics.md) for more info.
- **Nicer (and optimised) non-pixelated humanoid tech and status effect scaling for players and NPCs (reimplementation by @fezzedone).**

### Other client features (xClient)

- **Additional Lua callbacks to make player characters fully scriptable, just like NPCs!** By @fezzedone. v4.5.3 includes `songbook` bindings (for controlling musical instruments) in generic player scripts (by @novaenia). v4.7 adds various new `quest` and `player` bindings related to quests and codexes (@JamesTheMaker and @Novaenia).
- **Now runs [Pluto](https://pluto-lang.org/), an optimised fork of Lua 5.4!**
  - As of xStarbound v4.0, Pluto's jump table optimisation is enabled, speeding up Lua scripts.
  - xStarbound v4.6 adds additional optimisations by @LumiKalt to conversions between Lua and JSON.
- **Several new commands (by @fezzedone)!** Type `/xclient` for info on the new client-side commands, or `/help` (on xServer, an xClient host or in single-player on xClient) to see the new server-side ones.
- **Optional Terraria-like placement animations for objects, tiles and liquids (@fezzedone).** Can be enabled in `xclient.config` by setting `"terrariaPreview"` to `true` (or running `/setclientconfig terrariaPreview true` and relogging). An optional boolean `"terrariaPreview"` parameter is also accepted in any placeable item's config or parameters.
- **Support for message handlers in pane scripts.** By @FezzedOne.
- **Persistent, scriptable server-side data storage that can be accessed and modified from any server-side universe, world or entity script (@FezzedOne).** See [`$docs/lua/universeserver.md`](doc/lua/universeserver.md) for more.
- **Client-side positional voice chat that works on completely vanilla servers. This uses Opus for crisp-sounding HD audio.** By @novaenia.
  - Configure voice chat in the options menu.
  - Extra voice chat options, including persistent saved mutes, are available with the `/voice` command (@fezzedone).
- **Custom user input support with a keybindings menu (by @novaenia, visual redesign by @unitgx48).**
- **Various API bindings and tweaks for UI modding by @grbr404, @WasabiRaptor and @Novaenia.**
- **Chat message history is now saved to `messages.json` in your storage directory instead of being reset on every disconnection (@fezzedone).** Use the new `/clear` command on xClient to clear the chat history.
- **A search box for long character lists.** By @KrashV. Also an extra **Create Character** button while in the main menu, by @WasabiRaptor; this button is only visible if no empty character nameplates are visible.
- **A multiplayer server list that lets you save your server IPs and accounts (@KrashV).**
- **Adjustable UI scale, complete with fractional scaling support.** The UI scale can be adjusted in the graphics settings dialogue. There are configurable keybinds and support for fractional scales (@fezzedone). UI scaling mods are no longer needed (and in fact no longer do anything) on xClient!
- **In-game camera zoom keybinds (@novaenia).**
- **Script bindings for the UI scale and zoom level (@fezzedone).**
- **Some minor UI polish (@fezzedone, @unitgx48).**
- **Wayland support on Linux (@emanueljg).**
- **Support for custom mod icons in the in-game mods dialogue (@novaenia).**

> #### Why does xClient look vanilla?
>
> xStarbound avoids all non-retail visual/UI changes in its stock configuration, with a few sparing exceptions:
>
> - Visual fixes for clipping issues in warp cinematics.
> - A few necessary changes to retail settings dialogues.
> - Needed visual indicators for cosmetic stack counts and markers
> - QoL additions to the server connection screen and character selection menus.
> - Futara-style alpha fullbright, where pixels with an alpha value of 254 (`fe` in hexadecimal) are displayed as fullbright. A lot of mods and custom items rely on this feature for fullbright pixels. This can be disabled in xClient's Shaders menu under the xShade category.
>
> Any other visual changes xStarbound makes or allows to Starbound are strictly optional toggles, either in asset config files or in `xclient.config`. On top of avoiding potentially unwanted default visual/UI changes, this approach lets xStarbound maintain compatibility with retail-compatible UI/UX mods (at the cost of breaking OpenUI compatibility).

### Other server features (xServer)

- **Fully scriptable world metadata modification, including support for changing any existing world's in-game size (@fezzedone). Modders can now modify _all_ attributes of any existing world without resorting to external Python tools.** Additionally, xClient (the xStarbound client) users can safely explore very small worlds without crashing (aside from some harmless visual glitches).
- **Scriptable weather control for worlds (@Mofurka and @fezzedone) — scripts can now change a world's weather on demand.**
- Full, up-to-date Lua API documentation. (Aside from a lot of engine calls into Lua scripts.)
  - _Note:_ OpenStarbound also has `"movementController"` override support, later added by @novaenia.
- **World file flattening and bloat fixes by @novaenia.**
- **`/settileprotection` supports variadic arguments and ranges (@novaenia).**

### Lighting, graphics and visual features on xClient

- **xShade, an optional path-traced global illumination (GI) system on xClient v4.8+ (@Rebta), complete with scattering, god rays, relief, etc. xClient still defaults to retail lighting and shading. Enable the new xShade system in xClient's graphics settings dialogue.**
- **Lighting is partially asynchronous (@novaenia), speeding it up.**
- **Scriptable global shader and lighting parameters are supported (@fezzedone, extended by @Rebta).**
- **Support for modular post-process shaders on xClient v4.8+/v5.0+ (@Bottinator22, @Rebta, a few bugfixes by @FezzedOne), as well as «mid-process» shaders and GLSL shader file `#includes` (@Rebta).** This includes compatibility with OpenStarbound shader mods! «Mid-process» shaders are currently xStarbound-only and may cause visual glitches on other forks. The port was done by @Rebta, with a few fixes and tweaks by @fezzedone.
- **Multiple font support (switch fonts inline with `^font=name;`, `.ttf` assets are auto-detected).** Added by @novaenia, fixed by @fezzedone. Additionally, escape codes and custom fonts wrap and propagate across wrapped lines properly in the chat box (@fezzedone).

> **Disclaimer:** @Rebta used an AI agent / LLM to write the code for the additions credited to her above. Don't worry, it was properly reviewed and tested.

### Under-the-hood features and fixes

- **An internal object reference tracking system for «smuggled» Lua API bindings (added in v4.5) that prevents hard game crashes from poorly written Lua scripts while maintaining compatibility with mods that use «Lua smuggling» for inter-script communication.** By @FezzedOne.
  - If you want more performance, disabling `"legacySmuggling"` in `xclient.config` or `xserver.config` may help. This disables the dynamic reference system but enforces Lua VM isolation to prevent shared Lua references from causing crashes. The VM isolation with `"legacySmuggling"` disabled can cause compatibility issues with mods that rely on shared Lua state. If your mods are having glitches, re-enable `"legacySmuggling"`.

  See [`$docs/lua/lua.md`](doc/lua/lua.md) for more on cross-context data sharing and inter-script communication in Starbound Lua, including xStarbound-specific features and functionality.

- **Persistent JSON data storage for mods (@LumiKalt), introduced in xStarbound v4.6.** Both client- and server-side. Cross-compatible with OpenStarbound v0.1.16+. See [`$docs/lua/root.md`](doc/lua/root.md) for more.
- **Automatic repacking of shipworld and celestial world files when loading them, saving you quite a bit of disk space and, for xClient, reducing server lag caused by shipworlds.** By @fezzedone, based on @novaenia's BTree file repacker.
  - Shipworld repacking is client-side; celestial world repacking is server-side.
  - Disable this automatic repacking by adding `"disableRepacking": true` to `xclient.config` or `xserver.config`.
- **Support for scriptable asset preprocessing.** By @novaenia; fixed and greatly enhanced by @fezzedone. Many mods make use of this support.
- **Modded techs and status effects no longer cause crashes to the menu when the offending mod is removed (@WasabiRaptor and @novaenia).**
- **Support for merge `.patch` files, like Koala-era Starbound (@novaenia).**
- **Various JSON patch extensions (by @JamesTheMaker) are also supported: nested patches, `.patch.N` files where `N` is a number from 0 to 9, and several new JSON patch operations.** See [`$docs/preprocessing.md`](doc/preprocessing.md) for more.
- **Almost all Lua API additions from the original xSB (by @fezzedone), `input` bindings (by @novaenia), `world.entity` (by @Bottinator22, with extensions by @WasabiRaptor), plus some extra `root`, `sb`, `world`, `player`, `animation`, `animationConfig`, `chat`, `interface` and `clipboard` bindings for compatibility with OpenStarbound mods (@fezzedone, @Bottinator22, @WasabiRaptor, @Novaenia, @JamesTheMaker).**
- **Nix build & install support (emanueljg).** See [the Nix documentation](#nix) for more.
- **Anything converted to a Perfectly Generic Item now has its parameters saved in the item and will be restored once any missing mods are reinstalled (@WasabiRaptor and @fezzedone).** Requires xServer (or xClient on the host) for server-side items (such as those in containers on worlds, even shipworlds!) and xClient for single-player and client-side items (those in the player's inventory).
- **Lots of miscellaneous bugfixes** (@fezzedone, @novaenia, @Dessix, @LDAsuku, @emanueljg, @kblaschke, @Renkoto, @WasabiRaptor).

## Mod compatibility

**Retail mods:** xStarbound v4.5+ is compatible with almost all retail Starbound 1.4.4 mods out of the box, barring a very small handful of abandoned mods listed under _Unmaintained retail mods fixed by xSBCompat_ and _Mod incompatibilities_.

As of xStarbound v5.1+, another exception to the rule is retail title screen mods that move the gear (mod manager) button in the lower right corner of the title screen; depending on how a given mod's patch file or asset override is structured, xStarbound's replacement of that button may cause patch errors to be logged and title screen changes to not be applied.

On the other hand, xStarbound v5.1+'s changes to the mod manager window itself are designed to be as compatible as possible with retail mods that modify the window's appearance, so compatibility issues there are very unlikely.

**«[oSB]»- and «[OpenSB]»-tagged mods:** Most «[oSB]»-tagged mods work on xStarbound, including shader mods as of xStarbound v4.8. However, a few of these mods require xSBCompat and several aren't supported because xStarbound is missing the required OpenStarbound features. See below.

> **Container QoL mods:** The «quick stack» features of [Enhanced Storage](https://steamcommunity.com/sharedfiles/filedetails/?id=731220462) and [Improved Containers](https://steamcommunity.com/sharedfiles/filedetails/?id=729427606) are _not_ aware of xStarbound's world claim system. If you have those mods installed on an xStarbound server or host with world claims enabled, check your server configuration and have claim owners ensure that guests either can't open containers _or_ can _both_ open and modify them, as these mods do not check if containers are modifiable before potentially «quick-stacking» items into the void (and losing them). Server owners may want to modify their copy of xServerHelper to prevent «one but not the other» situations with container permissions if a mod that allows «quick-stacking» is installed on the server or recommended to players.

> **OpenStarbound and DLL features:** xStarbound does not and will not support «body dynamics» and text-to-speech features added by obsolete DLLs, nor will it support the OpenStarbound nightlies' scriptable humanoid animation system. Details:
>
> - Armour, clothing and race mods with included «body dynamics» support are compatible, but the «non-jiggle» sprites will be displayed.
> - Mods intended to patch in «body dynamics» support for other mods simply will not work at all.
> - Race mods that support text-to-speech features from legacy DLL mods will work just fine, but the text-to-speech functionality won't work.
> - Race mods that use the scriptable humanoid animation system in OpenStarbound v0.1.15+ will not have correct humanoid rendering on xStarbound and may even throw a fatal error on startup due to missing expected parameters.

<details>

<summary>☑️ <b>Supported xStarbound, Asterbound, oSBM and OpenStarbound mods</b> </summary>

The following mods for xStarbound, Asterbound, and/or OpenStarbound have special functionality that requires or is supported by xStarbound.

- [Actionbar Group Scrolling](https://steamcommunity.com/sharedfiles/filedetails/?id=3051031813) — fully supported by xStarbound.
- [Advanced Inventory Interaction](https://steamcommunity.com/sharedfiles/filedetails/?id=3779709650), [AII - Enhanced Storage Patch](https://steamcommunity.com/sharedfiles/filedetails/?id=3780999731) and [AII - Improved Containers Patch](https://steamcommunity.com/sharedfiles/filedetails/?id=3783216469) — requires xStarbound, Asterbound, oSBM or OpenStarbound for its functionality. Install xSBCompat if you want the mod to be properly aware of player swaps on xClient.
- [Advanced Teleporter Interface](https://steamcommunity.com/sharedfiles/filedetails/?id=3788629855) — requires xStarbound, Asterbound, oSBM or OpenStarbound; can be used as a client-side mod if using the Quickbar entry. In order for this mod to affect placed teleporters, xStarbound or OpenStarbound must be installed _on the server_ to detect and patch teleporter objects. Only install this mod server-side if all clients have it installed. The party member listing functionality isn't currently supported on xClient because xStarbound's binding for listing team members differs from OpenStarbound's and oSBM's; use the 'open vanilla interface' button to teleport to party members.
- [all blocks fall](https://github.com/bongus-jive/all-blocks-fall) — requires xStarbound, Asterbound, oSBM or OpenStarbound; is _server-side_. Note that xStarbound's «creative mode» prevents falling and cascading tiles from being triggered when enabled.
- [Almandine Edits](https://steamcommunity.com/sharedfiles/filedetails/?id=3761333758) — requires xStarbound, Asterbound or OpenStarbound. _This mod is deprecated; consider removing it from your modpack or mod list._
- [Alternate UI Sounds [oSB]](https://steamcommunity.com/sharedfiles/filedetails/?id=3360332852) — should be supported by xStarbound; report any issues.
- [Animis](https://github.com/Lonaasan/Animis) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [Anomaly Project: Mutation Research](https://steamcommunity.com/sharedfiles/filedetails/?id=3826485142) — requires xStarbound, but should be compatible with OpenStarbound and oSBM.
- [Arlmenarum | Systems and Utils](https://steamcommunity.com/sharedfiles/filedetails/?id=3815758714) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [Arlmenarum | UI](https://steamcommunity.com/sharedfiles/filedetails/?id=3815758214) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [Armor Augment Slot](https://steamcommunity.com/sharedfiles/filedetails/?id=3448934708) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [asset scrambler](https://steamcommunity.com/sharedfiles/filedetails/?id=3703414215) — requires xStarbound, Asterbound, oSBM or OpenStarbound. Ensure you have plenty of RAM when loading Starbound with this mod, especially on a large modpack.
- [Astral Tear - Spacetime Rift Shader](https://steamcommunity.com/sharedfiles/filedetails/?id=3849190712) — requires xStarbound v5.0+.
- [Auto DoubleTap Bind for Modded Techs](https://steamcommunity.com/sharedfiles/filedetails/?id=3502260176) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [Back Weapon II](https://steamcommunity.com/sharedfiles/filedetails/?id=3405399202) — has extra feature support for xStarbound and OpenStarbound; should support Asterbound.
- [Back Weapon II SChinese patch](https://steamcommunity.com/sharedfiles/filedetails/?id=3581572023) — requires xStarbound, Asterbound, oSBM or OpenStarbound for some of the translation patches to work properly.
- [Bee Abusive Industry](https://steamcommunity.com/sharedfiles/filedetails/?id=3822748368) — requires xStarbound, Asterbound, oSBM or OpenStarbound to handle nested JSON patch arrays. Will prevent the game from loading on retail!
- [Boss Health Bar - Crimson Gold](https://steamcommunity.com/sharedfiles/filedetails/?id=3850820498) — needs server-side asset preprocessing from xStarbound, Asterbound or OpenStarbound to add HP numbers to non-vanilla bosses. Unlike its fully retail-compatible companion [Monster Health Bar - Crimson Gold](https://steamcommunity.com/sharedfiles/filedetails/?id=3850826821), created by the same author, this mod is mostly server-side. If installed on a server, any client will see HP numbers on the boss health bar (though won't have the client-side bar sprite change).
- [Bott's Shaders - Disabled By Default](https://steamcommunity.com/sharedfiles/filedetails/?id=3468244512) — requires xStarbound, Asterbound or OpenStarbound, without which this mod does nothing.
- [Camera Look++](https://steamcommunity.com/sharedfiles/filedetails/?id=3754903454) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [Casual Beacon](https://steamcommunity.com/sharedfiles/filedetails/?id=3856273968) — requires xStarbound, Asterbound, oSBM or OpenStarbound. Will run into script errors on retail Starbound.
- [Chaos](https://steamcommunity.com/sharedfiles/filedetails/?id=3590904263) — requires xStarbound, Asterbound, oSBM or OpenStarbound to actually scramble treasure pools. Fun for randomiser playthroughs.
- [Character Editor](https://steamcommunity.com/sharedfiles/filedetails/?id=3782196111) — requires xStarbound, Asterbound, oSBM or OpenStarbound to actually edit your character; also requires Stardust Core or Stardust Core Lite. xStarbound has its own `/editor`, but this mod adds niceties like presets. xStarbound does _not_ support the NPC editor functionality, as that requires OpenStarbound v0.1.15+'s NPC API bindings and netcode (_and_ this mod installed) on both the client and server.
- [Chroma Colour Utils](https://steamcommunity.com/sharedfiles/filedetails/?id=3632274480) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [Clicky Keyboard UI Sounds](https://steamcommunity.com/sharedfiles/filedetails/?id=3476945792) — should be supported by xStarbound; report any issues.
- [Complaint Department](https://steamcommunity.com/sharedfiles/filedetails/?id=3827182325) — requires xStarbound for some mod patches; should work on OpenStarbound and oSBM.
- [Crew Commander](https://steamcommunity.com/sharedfiles/filedetails/?id=3847289190) — the keybinds require xStarbound or OpenStarbound client-side, and the remote crew deployment/dismissal feature requires xStarbound or OpenStarbound server-side (and works more reliably on xStarbound). The mod is otherwise compatible with retail Starbound, but must be installed on both the client and server to be useful, since NPCs are server-side; only clients using the functionality need the mod installed.
  - _Note:_ For client-side controllable «crew» without the need for server-side mods, use [This Squad of Mine](https://steamcommunity.com/sharedfiles/filedetails/?id=3849554936) for advanced functionality or [xPlayer](https://github.com/FezzedOne/xPlayer) for more basic functionality. Both are xStarbound-only!
- [Cumulative Dynamic Lights](https://steamcommunity.com/sharedfiles/filedetails/?id=3444407977) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [Custom Ship Capsule](https://steamcommunity.com/sharedfiles/filedetails/?id=3740868265) — requires xStarbound, Asterbound, oSBM or OpenStarbound. In multiplayer, must be installed on the server.
- [DHZ Quick Sell](https://steamcommunity.com/sharedfiles/filedetails/?id=3862226050) — requires xStarbound, Asterbound or OpenStarbound for the keybind; the interface requires the keybind to open.
- [Disable Parallax](https://steamcommunity.com/sharedfiles/filedetails/?id=3748974083) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [Double-Tap Hotkey](https://steamcommunity.com/sharedfiles/filedetails/?id=3706488418) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [DPS Meter & Boss Recap](https://steamcommunity.com/sharedfiles/filedetails/?id=3852823437) — requires xStarbound, Asterbound or OpenStarbound for modded boss support. On xStarbound, like other forks, this mod also uses a somewhat nicer «OSB» rendering mode for its overlays.
- [Drop pixels on death](https://steamcommunity.com/sharedfiles/filedetails/?id=3350355857) ([GitHub](https://github.com/bongus-jive/drop-money-on-death)) — requires xStarbound, Asterbound, oSBM or OpenStarbound to detect a dead character's current difficulty.
- [Dump IDs to log](https://steamcommunity.com/sharedfiles/filedetails/?id=3333016442&searchtext=) ([GitHub](https://github.com/bongus-jive/dump-ids)) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [Enhanced Storage Cumulative Patch](https://steamcommunity.com/sharedfiles/filedetails/?id=3432475751) — ditto.
- [Enterable Fore Block](https://steamcommunity.com/sharedfiles/filedetails/?id=3025026792) — ditto.
- [Equipment Set Bonuses](https://steamcommunity.com/sharedfiles/filedetails/?id=3827183700) — requires xStarbound, Asterbound, oSBM or OpenStarbound for asset preprocessing.
- [Extra Mannequin Slots](https://steamcommunity.com/sharedfiles/filedetails/?id=3834384957) — equipping extra-slot items from a dummy requires xStarbound, Asterbound, oSBM or OpenStarbound in order to have extra cosmetic slots on your character in the first place. Must be installed on both the server and clients to work properly. The mod itself doesn't require a fork, but why would you have it installed if you can't wear those cosmetics yourself?
- [FezzedTech](https://steamcommunity.com/sharedfiles/filedetails/?id=2962923060) ([GitHub](https://github.com/fezzedone/FezzedTech)) — requires xStarbound for full functionality, but also supports OpenStarbound (with reduced functionality) and is compatible with stock Starbound.
- [Forgemaster's Inventory](https://steamcommunity.com/sharedfiles/filedetails/?id=3815033263) (mirror link; message Darchon on Steam for the main version) — requires xStarbound, Asterbound, oSBM or OpenStarbound. Using xStarbound enhances this mod by removing the server-side requirement if `"inventorySpoofing"` is enabled in your `xclient.config`; see below for caveats.
- [Frackin' Foundations](https://steamcommunity.com/sharedfiles/filedetails/?id=3834200939) — requires xStarbound for asset preprocessing.
- [Head Cosmetics](https://steamcommunity.com/sharedfiles/filedetails/?id=3827185581) — requires xStarbound; may or may not work on OpenStarbound or oSBM.
- [Improved Containers: OpenStarbound Post-Load Mega-Patch](https://steamcommunity.com/sharedfiles/filedetails/?id=3430203726) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [Improved Inventory Stack Management](https://steamcommunity.com/sharedfiles/filedetails/?id=3758908230) — requires xStarbound, Asterbound, oSBM or OpenStarbound for its functionality. Install xSBCompat if you want the mod to be properly aware of player swaps on xClient.
- [Lexi's Automation](https://steamcommunity.com/sharedfiles/filedetails/?id=3673481087&tscn=1783028287) — requires xStarbound, Asterbound, oSBM or OpenStarbound. Don't expect support from this mod's author.
- [Loading Screen AAA Gaming Tips](https://steamcommunity.com/sharedfiles/filedetails/?id=3742480361) — requires xStarbound, Asterbound, oSBM or OpenStarbound. Now has patches for Pixelflame's [Ancient Cosmos](https://steamcommunity.com/sharedfiles/filedetails/?id=3744936641) and [Starburst Rework](https://steamcommunity.com/sharedfiles/filedetails/?id=3744928917).
- [Local and Planetary Terraformers](https://steamcommunity.com/sharedfiles/filedetails/?id=3827186678) — requires xStarbound for asset preprocessing; should work on OpenStarbound or oSBM.
- [Loot Multiplier - Works with ALL MODS!] — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [LR's Storage Dimension](https://steamcommunity.com/sharedfiles/filedetails/?id=3432253227) — automatic recipe detection requires xStarbound, Asterbound or OpenStarbound.
- [LR Storage Multiplayer Guard](https://steamcommunity.com/sharedfiles/filedetails/?id=3854682383) — this patch for LR's Storage Dimension above fixes item loss due to network synchronisation issues in multiplayer and requires xStarbound, Asterbound or OpenStarbound.
- [Matter Manipulator Keybinds](https://steamcommunity.com/sharedfiles/filedetails/?id=3266061335) ([GitHub](https://github.com/bongus-jive/mm-keybinds/tree/main)) — fully supported by xStarbound as of v3.1.6.
- [Minecraft UI Sounds](https://steamcommunity.com/sharedfiles/filedetails/?id=3412449426) — should be supported by xStarbound; report any issues.
- [Minimap - Alpha Enhancements](https://steamcommunity.com/sharedfiles/filedetails/?id=3765546722) — requires xStarbound, Asterbound, oSBM or OpenStarbound. There is one minor OpenStarbound-only feature: Trees and vines on the minimap use appropriate biome colours if you're using OpenStarbound.
- [moldy starbound](https://steamcommunity.com/sharedfiles/filedetails/?id=3846376213) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [Monster Spawn Multiplier](https://steamcommunity.com/sharedfiles/filedetails/?id=3810305582) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [More Action Bar Binds](https://steamcommunity.com/sharedfiles/filedetails/?id=2962464896) — requires xStarbound, Asterbound or OpenStarbound.
- [Mouse Aim Camera](https://steamcommunity.com/sharedfiles/filedetails/?id=3817704664) and its [Chinese translation patch](https://steamcommunity.com/sharedfiles/filedetails/?id=3817720562) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [NamjeShipwright](https://github.com/namje0/namje_shipwright) — requires xStarbound, Asterbound or OpenStarbound.
- [Natural Reactions](https://steamcommunity.com/sharedfiles/filedetails/?id=3827187927) — requires xStarbound, Asterbound, oSBM or OpenStarbound for asset preprocessing.
- [Nearby Craft (Vanilla)](https://steamcommunity.com/sharedfiles/filedetails/?id=3856561564) and [Nearby Craft (FU)](https://steamcommunity.com/sharedfiles/filedetails/?id=3856562114) — the seamless crafting keybind requires xStarbound, Asterbound or OpenStarbound.
- [Neki](https://steamcommunity.com/sharedfiles/filedetails/?id=2875605913) ([GitHub](https://github.com/hyperjuni/Neki)) and [Nekibound](https://steamcommunity.com/sharedfiles/filedetails/?id=2875605913) — head rotation no longer clips Neki ears in xStarbound as of v3.4.4.
- [No Falling or Cascading Blocks](https://steamcommunity.com/sharedfiles/filedetails/?id=3795740702) — requires xStarbound, Asterbound, oSBM or OpenStarbound; is server-side. Be careful when exploring the Ruin with this mod installed!
- [No Food Rotting](https://steamcommunity.com/sharedfiles/filedetails/?id=3484110634) — requires xStarbound, Asterbound, oSBM or OpenStarbound. Is client-side.
- [Nytes Ship Parts](https://steamcommunity.com/sharedfiles/filedetails/?id=3777627193) — the OpenStarbound-specific patches require xStarbound, Asterbound, oSBM or OpenStarbound.
- [OCD Tooltip Fix](https://steamcommunity.com/sharedfiles/filedetails/?id=3355387636) — technically supported by xStarbound, but unnecessary.
- [Omnicrafter - Compact Crafting QoL] — requires xStarbound, Asterbound, oSBM or OpenStarbound for nested JSON patch arrays.
- [One-For-All Compact and Perennial Crops Patch](https://steamcommunity.com/sharedfiles/filedetails/?id=3427751671), [One-For-All Perennial Crops Patch](https://steamcommunity.com/sharedfiles/filedetails/?id=3435109352) and [One-For-All Compact Crops Patch](https://steamcommunity.com/sharedfiles/filedetails/?id=3457819726) — these require xStarbound, Asterbound or OpenStarbound.
- [OpenStarbound WEdit](https://github.com/Mofurka/OpenStarbound-WEdit) — this WEdit fork requires OpenStarbound, Asterbound or xStarbound; it doesn't support xStarbound's mid-air tile placement.
- [Pan Dimensional Vending](https://steamcommunity.com/sharedfiles/filedetails/?id=3464213838&searchtext=) — requires OpenStarbound, Asterbound or xStarbound.
- [Persona Roleplay Suite](https://steamcommunity.com/sharedfiles/filedetails/?id=3602045663) ([GitLab](https://gitlab.ysrv.de/fluffybound/persona)) — requires xStarbound v4.5.2+, Asterbound or OpenStarbound v0.1.15+ for full functionality (particularly player render layer support). On xClient, install xSBCompat if you do multi-charactering or use FezzedTech — the xSBCompat patch fixes some compatibility issues with xStarbound's multi-player-character feature (`/add`, `/remove`, xPlayer, etc.) and resolves a minor FezzedTech compatibility issue that can override poses and rotations.
- [Pet Commander](https://steamcommunity.com/sharedfiles/filedetails/?id=3835387060) — the keybind is supported by xStarbound, oSBM and OpenStarbound.
- [Planet Search](https://steamcommunity.com/sharedfiles/filedetails/?id=3269792617) — fully supported by xStarbound.
- [PuppetLab!](https://steamcommunity.com/sharedfiles/filedetails/?id=3836960204) and [PuppetLab Lite!](https://steamcommunity.com/sharedfiles/filedetails/?id=3838312208) — these require xStarbound, OpenStarbound or oSBM for clipboard support.
- [Quality of Life](https://steamcommunity.com/sharedfiles/filedetails/?id=3852523087) — requires xStarbound, Asterbound or OpenStarbound. xStarbound recommended. Not a client-side mod.
- [Quest Library](https://steamcommunity.com/sharedfiles/filedetails/?id=3806638814) — requires xStarbound v4.7+, OpenStarbound v0.1.15+ or Asterbound.
- [Quick Commands!](https://steamcommunity.com/sharedfiles/filedetails/?id=3145473452) — requires xStarbound v5.0+, OpenStarbound or Asterbound.
- [Quick Select](https://steamcommunity.com/sharedfiles/filedetails/?id=3814429020) ([GitHub](https://github.com/notSagyo/quick-select)) — requires xStarbound, Asterbound, oSBM or OpenStarbound. Consider binding the quick select key to the middle mouse button for Minecraft-like UX.
- [Quick Stack Gun [OpenStarbound Fix]](https://steamcommunity.com/sharedfiles/filedetails/?id=3501752811) — despite the name, requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [Quick Stack Gun [oSB + Cosmetic Slots Fix]](https://steamcommunity.com/sharedfiles/filedetails/?id=3674332086) — not to be confused with the other one. Despite the name, requires xStarbound, Asterbound, oSBM or OpenStarbound. That said, it's recommended to use the other fix above instead.
- [Raptor's Metroid Mod](https://steamcommunity.com/sharedfiles/filedetails/?id=3541573028) — requires xStarbound, Asterbound or OpenStarbound on both the client and server.
- [Recipe Browser](https://steamcommunity.com/sharedfiles/filedetails/?id=2018183533) — Recipe Browser's universal mod support requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [RPG Growth Keybind Fix](https://steamcommunity.com/sharedfiles/filedetails/?id=3368499316) — this mod fixes a compatibility issue between RPG Growth and xStarbound/OpenStarbound/oSBM.
- [RPG Levels](https://steamcommunity.com/sharedfiles/filedetails/?id=3705791048) — its automatic boss patching functionality («OpenStarbound» support) requires xStarbound, Asterbound, oSBM or OpenStarbound. The disabled debug logging mode would require an xSBCompat patch if enabled, but it's disabled. Don't expect xStarbound support from this mod's author.
- [Ruler](https://steamcommunity.com/sharedfiles/filedetails/?id=2451043851) — requires xStarbound, Asterbound or OpenStarbound.
- [Save Inventory Position](https://steamcommunity.com/sharedfiles/filedetails/?id=3331093074) ([GitHub](https://github.com/bongus-jive/save-inventory-position)) — requires xStarbound, Asterbound or OpenStarbound. Use `/resetinventoryposition` if your inventory ends up off-screen after installation.
- [Salt Support](https://steamcommunity.com/sharedfiles/filedetails/?id=3838884947) — requires xStarbound, OpenStarbound or oSBM for asset preprocessing.
- [Scanner Shows Printability](https://steamcommunity.com/sharedfiles/filedetails/?id=3145469034) — requires xStarbound, Asterbound or OpenStarbound.
- [scorchedcityfridge.png](https://steamcommunity.com/sharedfiles/filedetails/?id=3702246480) — requires xStarbound, Asterbound, oSBM or OpenStarbound. Ensure you have plenty of RAM when loading Starbound with this mod, especially on a large modpack.
- [Searchable Colony Tags](https://steamcommunity.com/sharedfiles/filedetails/?id=3496192756) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [Show Me My Binds!](https://fixsteamcommunity.com/sharedfiles/filedetails/?id=3849449805) — requires xStarbound or a _nightly_ version of mainline OpenStarbound built on or after 22 September 2026 (or certain new forks thereof that have `assets.getConfiguration`).
- [Shut up about raceeffects](https://steamcommunity.com/sharedfiles/filedetails/?id=3549581457) — requires xStarbound, Asterbound, oSBM or OpenStarbound. Recommended if you have [Frackin' Races](https://steamcommunity.com/sharedfiles/filedetails/?id=763259329) installed.
- [Size of Life - Framework](https://steamcommunity.com/sharedfiles/filedetails/?id=3218820111), [Size of Life - Vanilla Species](https://steamcommunity.com/sharedfiles/filedetails/?id=3218826863) and other mods based on the framework — xStarbound supports «nice» non-pixelated scaling as of v2.4.1.1.
- [Solzucht Optional Compatibility Fixes](https://steamcommunity.com/sharedfiles/filedetails/?id=3814727424) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [Space Station Terminal Quick Sell QoL](https://steamcommunity.com/sharedfiles/filedetails/?id=3723886096) — requires xStarbound, Asterbound, oSBM or OpenStarbound for the added shift-click functionality to work.
- [Spawnable Item Pack](https://steamcommunity.com/sharedfiles/filedetails/?id=733665104) — SIP's universal mod support requires xStarbound v2.5+, oSBM or OpenStarbound.
- [Spenbed Starbound osb logo replacer](https://steamcommunity.com/sharedfiles/filedetails/?id=3623212132) — another logo replacement mod for OpenStarbound (or an oSB fork) and the like. Should be supported. The associated modpack is fully compatible with xStarbound.
- [Sprite Dragon Interact (FDR)](https://steamcommunity.com/sharedfiles/filedetails/?id=3748728626) — requires xStarbound, Asterbound, oSBM or OpenStarbound. Not supported by xStarbound are this mod's optional «hooks» on OpenStarbound-only bind tags (e.g., `"interact"` or `"playerInteract"`) potentially added by other OpenStarbound mods; all other functionality is supported.
- [Starbound Item Finder](https://steamcommunity.com/sharedfiles/filedetails/?id=3782116674) — requires xStarbound, Asterbound, oSBM or OpenStarbound. If using xStarbound v4.6+ or OpenStarbound v0.1.16+, uses the new mod storage feature to significantly reduce in-game lag from this mod.
  - _Note:_ If you're running a large modpack on xClient, consider upping `"maxModDataSize"` from its default of `4194304` (4 megabytes) to something larger (say, 16 MiB) by adding `"maxModDataSize": 16777216` (or any other number of bytes) to your `xsbinit.config` (normally found in the same folder as `xclient`/`xclient.exe`).
- [Starburst Rework T6 Armor Recipe Patch](https://steamcommunity.com/sharedfiles/filedetails/?id=3472326270) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [Starlu's Colony Overhaul](https://steamcommunity.com/sharedfiles/filedetails/?id=3852409541) and its [Chinese localisation](https://steamcommunity.com/sharedfiles/filedetails/?id=3852414358) — full functionality, including interactable object configuration for NPCs, requires xStarbound, Asterbound or OpenStarbound. Functionality is significantly more limited on retail.
  - _Note:_ The one feature of this mod that lacks xStarbound support is NPC renaming, which requires non-retail Asterbound/OpenStarbound netcode; the mod's code gracefully degrades in that case. To set villager NPC names, use [NpcSpawner+](https://steamcommunity.com/sharedfiles/filedetails/?id=895140470) or a client-side fork to spawn NPCs with custom names, or swap to an Asterbound/OpenStarbound client/server.
- [StarCustomChat](https://steamcommunity.com/sharedfiles/filedetails/?id=3208917628) ([GitHub](https://github.com/KrashV/StarCustomChat)) and [StarCustomChatRP](https://steamcommunity.com/sharedfiles/filedetails/?id=3445409664) ([GitHub](https://github.com/KrashV/StarCustomChatRP)) — requires xStarbound, Asterbound or OpenStarbound.
  - If you regularly visit servers where people do multi-charactering on xStarbound or Asterbound clients, xSBCompat adds an optional patch that allows StarCustomChat to correctly route SCCRP messages and whispers/DMs to xStarbound and Asterbound clients that have swapped player characters, since SCC's code for converting entity IDs to connection IDs is incorrect and only works properly for the first/lowest entity ID in a given client's range of allowed entity IDs. While this «first ID is the player» rule holds for player characters/swaps on OpenStarbound and retail clients (because they lack multi-character support), it doesn't necessarily hold after player swaps on xStarbound and Asterbound.
  - The optional xSBCompat patch also removes duplicate messages from client-side commands.
  - The translator and spell check plugins available on StarCustomChat's Discord guild both require the specific `http` API present on OpenStarbound and Asterbound. An xSBCompat patch (which _will_ require `"safeScripts"` to be disabled) with shims for Pluto `http` calls on xStarbound may be added if there is enough demand.
  - The media embedding feature requires asset embedding support from mainline OpenStarbound's nightly builds and is thus not supported by xStarbound; you won't be able to see images, GIFs and audio files embedded by nightly users. StarCustomChat already gracefully handles OpenStarbound nightly client detection, so no xSBCompat patch is needed here.
- [StarTechUltimateUpgrade](https://steamcommunity.com/sharedfiles/filedetails/?id=3781692656) — xStarbound, Asterbound, oSBM or OpenStarbound is required because of the «use other techs with Nanofield» functionality.
- [Subspace Black Market](https://steamcommunity.com/sharedfiles/filedetails/?id=3764065766) — requires xStarbound, Asterbound, oSBM or OpenStarbound for an item-related `root` call.
- [Swap & Save](https://steamcommunity.com/sharedfiles/filedetails/?id=3828770356) — requires xStarbound v4.6+, Asterbound or OpenStarbound v0.1.16+ for JSON mod storage.
- [Tech Loadout Binds](https://steamcommunity.com/sharedfiles/filedetails/?id=2920684844) — requires xStarbound, Asterbound or OpenStarbound.
- [Teleport Effects](https://steamcommunity.com/sharedfiles/filedetails/?id=3827192748) — requires xStarbound; may or may not work on OpenStarbound or oSBM.
- [Terrain Effects](https://steamcommunity.com/sharedfiles/filedetails/?id=3827194183) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [This Squad of Mine](https://steamcommunity.com/sharedfiles/filedetails/?id=3849554936) and its [Lunar Base Navmesh Demo](https://steamcommunity.com/sharedfiles/filedetails/?id=3849577776) — these require xStarbound or Asterbound for scriptable player functionality and multi-charactering support, but are fully client-side and can be used on any server (regardless of whether it's running retail or any fork) without needing the mod installed server-side.
  - _Note:_ If you use retail Starbound, OpenStarbound or oSBM, Crew Commander, which is xStarbound/Asterbound-compatible but _not_ client-side, provides similar functionality. In multiplayer, Crew Commander must be installed server-side to do anything (and for full functionality, it should be an xServer, Asterbound or OpenStarbound server).
- [Tiles & Furniture](https://steamcommunity.com/sharedfiles/filedetails/?id=3858120588) — requires xStarbound, Asterbound or OpenStarbound. Useful adjunct to Spawnable Item Pack or xSIP.
- [Time Control Command](https://steamcommunity.com/sharedfiles/filedetails/?id=3256623666) ([GitHub](https://github.com/bongus-jive/TimeControlCommand)) — requires xStarbound, Asterbound or OpenStarbound.
- [Title Comment](https://steamcommunity.com/sharedfiles/filedetails/?id=3827196450) — requires xStarbound. May or may not have visual issues on oSBM or OpenStarbound.
- [Toggled Walking](https://steamcommunity.com/sharedfiles/filedetails/?id=3706549533) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [throwable npcs](https://steamcommunity.com/sharedfiles/filedetails/?id=3751241517) — the optional keybinds require xStarbound, Asterbound, OpenStarbound or oSBM, but the mod does work on retail without them.
- [Ultimate Mech Manager](https://steamcommunity.com/sharedfiles/filedetails/?id=3742826593) — requires xStarbound, Asterbound, oSBM or OpenStarbound for keybinds and some mech aiming functionality.
- [Uncrafter Interface](https://steamcommunity.com/sharedfiles/filedetails/?id=3766727660) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [Unde Venis](https://steamcommunity.com/sharedfiles/filedetails/?id=3425456029) — ditto.
- [Universal BYOS Patcher](https://steamcommunity.com/sharedfiles/filedetails/?id=3648814036) — ditto.
- [Universal Keybind Patch](https://steamcommunity.com/sharedfiles/filedetails/?id=3466851780) ([GitHub](https://github.com/FezzedOne/Starbound-Universal-Keybind-Compatibility)) — requires xStarbound, Asterbound, oSBM or OpenStarbound. Install this mod if you have issues with getting mod keybinds, like RPG Growth's tech keybinds, to work on xStarbound, Asterbound, oSBM or OpenStarbound.
- [Universal Printable Objects Patch](https://steamcommunity.com/sharedfiles/filedetails/?id=3603139264) — requires xStarbound, Asterbound, oSBM or OpenStarbound to do anything.
- [Universal Upgradeable Armor Patch](https://steamcommunity.com/sharedfiles/filedetails/?id=3845044886) — ditto.
- [Universal Upgradeable Weapons Patch](https://steamcommunity.com/sharedfiles/filedetails/?id=3595603580) — ditto.
- [Universal Weapon DPS & DPE Display](https://steamcommunity.com/sharedfiles/filedetails/?id=3819862111) — ditto.
- [universe](https://steamcommunity.com/sharedfiles/filedetails/?id=3831225178) — requires xStarbound, OpenStarbound or oSBM for asset processing, without which this mod does nothing. This mod's description does not explain that it requires a fork to do anything or what it actually does: removing all Frackin' Universe content and changes to vanilla content when Frackin' Universe and/or related mods are installed. Not particularly useful outside of a few edge cases.
- [Wardrobe Cumulative Patch](https://steamcommunity.com/sharedfiles/filedetails/?id=3433498458) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- [Worldweaver](https://steamcommunity.com/workshop/filedetails/discussion/3846301579/573807613531300300/) and its [Music Module](https://steamcommunity.com/sharedfiles/filedetails/?id=3846305225) — ditto.
- [xDPC](https://github.com/FezzedOne/xDPC) — requires xStarbound for full support, but is also supported on OpenStarbound and oSBM, albeit with a few missing features. Recommended instead of the original Dynamic Proximity Chat due to a hostile author.
- [xPlayer](https://github.com/FezzedOne/xPlayer) — requires xStarbound; Asterbound support may be considered. This mod includes quality-of-life features for controlling multiple characters on xClient, including NPC-like pathing for controlled players.
- [xNeeds](https://steamcommunity.com/sharedfiles/filedetails/?id=3800045195) / [oNeeds](https://steamcommunity.com/sharedfiles/filedetails/?id=3801345641) — requires xStarbound, OpenStarbound or oSBM.
- [xSIP](https://github.com/fezzedone/xSIP) — xSIP's universal mod support requires xStarbound v2.5+, oSBM or OpenStarbound.
- [xWEdit](https://github.com/fezzedone/xWEdit) — this WEdit fork requires xStarbound for full functionality, but is partially supported by Asterbound and OpenStarbound (no mid-air tile placement) and compatible with vanilla Starbound (with no extra functionality above WEdit).
- [Ztarbound S.A.I.L. All-In-One Race Support](https://steamcommunity.com/sharedfiles/filedetails/?id=3506162421) — requires xStarbound, Asterbound, oSBM or OpenStarbound.
- **OpenStarbound shader mods:** These are now supported on xStarbound as of v4.8/v5.0. These mods include:
  - [Aberration Palette Shader](https://steamcommunity.com/sharedfiles/filedetails/?id=3431152501).
  - [AR's Shader's Pack](https://steamcommunity.com/sharedfiles/filedetails/?id=3487232242).
  - [Bloom Shader](https://steamcommunity.com/sharedfiles/filedetails/?id=3431151049).
  - [Far Bloom Shader](https://steamcommunity.com/sharedfiles/filedetails/?id=3511613628).
  - [Perceptual Lighting](https://steamcommunity.com/sharedfiles/filedetails/?id=3860997190) — not toggleable in the shader settings window and also makes xClient's alpha fullbright toggle useless while loaded. Toggle this mod by enabling or disabling it in xClient's mod manager and reloading.
  - [Psychedelic Shader](https://steamcommunity.com/sharedfiles/filedetails/?id=3573193020).
  - [NostalgiaLights](https://steamcommunity.com/sharedfiles/filedetails/?id=3845859384).
  - [Recolour Shader](https://steamcommunity.com/sharedfiles/filedetails/?id=3431151263).

The following mods _should_ be compatible with xStarbound, but haven't been reviewed for compatibility:

- The Orbit Observatory mods (like [this one](https://steamcommunity.com/sharedfiles/filedetails/?id=3865258730)) — a bunch of mostly AI-generated mods that includes a number of borrowed ports; these _should_ not require any OpenStarbound/Asterbound-only APIs. Feel free to test.

The following «[oSB]»- or «[OpenStarbound]»-tagged mods either do not actually require OpenStarbound (or xStarbound, or oSBM) for any part of their intended functionality, or only «require» OpenStarbound or xStarbound in the sense that they are designed for clients that support extended cosmetic slots, overlays or underlays:

- [Aiko's Additions](https://steamcommunity.com/workshop/filedetails/?id=3603021961) — has no OpenStarbound requirement despite the mod's description.
- [Arcana NPC Invincibility Fix](https://steamcommunity.com/sharedfiles/filedetails/?id=3782021392) — has no OpenStarbound requirement despite the mod's description; the bug it fixes is not even an OpenStarbound bug anyway.
- [Digital Storage & Digital Crafting OpenStarbound Multiplayer Fix](https://steamcommunity.com/sharedfiles/filedetails/?id=3784233810) — has no OpenStarbound requirement despite the mod's description.
- [GM Vehicles](https://steamcommunity.com/sharedfiles/filedetails/?id=3644577479) — has no OpenStarbound requirement despite the mod's description.
- [NIGHTMARE Clothin' Pack] — has no particular OpenStarbound or xStarbound support, actually, but the items are designed for clients that support extended cosmetic slots or cosmetic overlays/underlays.
- [OpenStarbound No Highlights on Scanned Objects and Players](https://steamcommunity.com/sharedfiles/filedetails/?id=3432675895) — has no particular OpenStarbound or xStarbound support, actually.
- [OSB Armor Dropoff](https://steamcommunity.com/sharedfiles/filedetails/?id=3816648717) — does not actually require OpenStarbound or any other Starbound fork.
- [oSB Proper Punch](https://www.nexusmods.com/starbound/mods/1143) — ditto.
- [TBWorkaround](https://steamcommunity.com/sharedfiles/filedetails/?id=3827191933) — does not actually require any Starbound fork; that said, xStarbound is, of course, recommended.
- [Tiri's Accessories](https://steamcommunity.com/sharedfiles/filedetails/?id=3619906462) — has no particular OpenStarbound or xStarbound support, actually, but the items are designed for clients that support extended cosmetic slots or cosmetic overlays/underlays.

The following retail mod implements an OpenStarbound feature on xStarbound:

- [Sparkle items 2.0](https://steamcommunity.com/sharedfiles/filedetails/?id=3822180314) — adds rarity beams to item drops, like the OpenStarbound/oSBM default. Can't _disable_ the rarity beams on an OpenStarbound or oSBM client. This is the way rarity beams should have been implemented, not as a hardcoded fork feature.

Additionally, xStarbound gives mods that change the size or number of bags in the inventory, or modify the action bar, full compatibility with existing characters «out of the box». You can also use these mods in multiplayer by enabling `"inventorySpoofing"` in your `xclient.config`, though this does have some caveats: xClient spoofs a vanilla inventory by default, letting you use inventory and action bar mods on servers _not_ running such mods (such as vanilla servers). A patch to `"networkedItemBags"` in `$assets/player.config` may be needed to play on servers running inventory mods (and/or desired to avoid issues with keycards in Frackin' Universe and Elithian Races in single-player) if you have `"inventorySpoofing"` enabled and use inventory-extending mods like bk3k's Inventory.

</details>

<details>

<summary>⚠️ <b>OpenStarbound mods that require xSBCompat</b> </summary>

The following OpenStarbound mods require xSBCompat to bypass unnecessary OpenStarbound checks, but are otherwise fully compatible:

- [All Items are Stackable!](https://steamcommunity.com/sharedfiles/filedetails/?id=3370469697).
- [All Reward Items Faster & Stackable](https://steamcommunity.com/sharedfiles/filedetails/?id=3714760211).
- [Automatically Scan Objects!](https://steamcommunity.com/sharedfiles/filedetails/?id=3545869822).
- [Beta Hotbar!](https://steamcommunity.com/sharedfiles/filedetails/?id=3472065640).
- [Cheap as Dirt](https://steamcommunity.com/sharedfiles/filedetails/?id=3302756487).
- [Hunger Fighting Chairs](https://steamcommunity.com/sharedfiles/filedetails/?id=3546473893).
- [Is this Printable (Or Craftable)?](https://steamcommunity.com/sharedfiles/filedetails/?id=3507216031).
- [Limited Lives](https://steamcommunity.com/sharedfiles/filedetails/?id=3222951645).
- [Ship Pet Swapper](https://steamcommunity.com/sharedfiles/filedetails/?id=3474107812).
- [Show Item Names!](https://steamcommunity.com/sharedfiles/filedetails/?id=2283501469).
- [Starbound Title Logo Revert](https://steamcommunity.com/sharedfiles/filedetails/?id=3826462179).
- [Universal Instant Crafting for All Mods](https://steamcommunity.com/sharedfiles/filedetails/?id=3251274439).
- [Unlimited Food Stacking](https://steamcommunity.com/sharedfiles/filedetails/?id=3301942276).
- [ZB SAIL: Standalone](https://steamcommunity.com/sharedfiles/filedetails/?id=3336389472).

> **Notes:** Additional notes for the mods above:
>
> - **Beta Hotbar!:** Using xStarbound with xSBCompat enhances this mod by removing the server-side requirement if `"inventorySpoofing"` is enabled in your `xclient.config`; see below for caveats.
> - **Starbound Title Logo Revert:** Mostly redundant on xClient for obvious reasons, but if you have an ultrawide (or «standard» wide) monitor, this mod's extended `blackbar.png` texture applies on xClient.

</details>

<details>

<summary>🪦 <b>Unmaintained retail mods fixed by xSBCompat</b> </summary>

xSBCompat fixes minor script typos and goofs that throw off xStarbound's Lua/Pluto interpreter in the following three retail mods, all abandoned or no longer updated by their creators.

- [Nodachi](https://steamcommunity.com/sharedfiles/filedetails/?id=2995409356).
- [NPC Mechs](https://steamcommunity.com/sharedfiles/filedetails/?id=1788644520).
- [The Bookstore](https://steamcommunity.com/sharedfiles/filedetails/?id=1108897518).

xSBCompat also fixes bugs in the following retail mods that are unrelated to xStarbound compatibility:

- [More Planet Info](https://steamcommunity.com/sharedfiles/filedetails/?id=1117007107) and some of its reuploads and derivatives.

</details>

<details>

<summary> ❌ <b>Mod incompatibilities</b> </summary>

> **Note:** If you're removing these mods from your modpack, only the ones explicitly called out as «Affects saves» or «Removal caveats» may affect save data or have other caveats when removed; all other incompatible mods are safe to remove.

The following OpenStarbound mods are _NOT_ fully compatible with xStarbound due to their reliance on OpenStarbound-specific features, implementations or bugs:

- [AI Crew](https://steamcommunity.com/sharedfiles/filedetails/?id=3802136597) — uses OpenStarbound/Asterbound's version of `http`, not xStarbound's. Ask about an xSBCompat wrapper, or consider using Asterbound instead of OpenStarbound for this mod.
- [BansheeUI](https://steamcommunity.com/sharedfiles/filedetails/?id=3864978837) — glaring visual issues due to this mod expecting OpenStarbound's UI changes, like the OpenUI mod it's based on.
- [Betabound CosmicExt Quests Fix](https://steamcommunity.com/sharedfiles/filedetails/?id=3747815781) — its CosmicExt dependency (see below) is not compatible with xStarbound.
- [Character Color Wheel](https://steamcommunity.com/sharedfiles/filedetails/?id=3852979274) — requires OpenStarbound's nightly-only `/editor` implementation. Not compatible with xStarbound, Asterbound, oSBM or stable OpenStarbound. It's recommended to use [Character Editor](https://steamcommunity.com/sharedfiles/filedetails/?id=3782196111) instead.
- [CosmicExt](https://steamcommunity.com/sharedfiles/filedetails/?id=3632179576) — this OpenStarbound mod's compiled Lua 5.3 bytecode (yes, all the scripts are bytecode!) is not compatible with xStarbound's Pluto interpreter for security reasons, and will log errors.
- [Crafting Overhaul](https://steamcommunity.com/sharedfiles/filedetails/?id=3659637859) — OpenStarbound mod with the same author as CosmicExt. Also has compiled bytecode.
- [Crew Band](https://steamcommunity.com/sharedfiles/filedetails/?id=3791721686) — not compatible with xStarbound because it depends on Asterbound/OpenStarbound/oSBM's NPC `songbook` callbacks _and_ retail-incompatible netcode (meaning an Asterbound or OpenStarbound server is _required_). Consider using xClient's retail-netcode-compatible multi-character support (optionally with xPlayer or This Squad of Mine) instead.
- [Lexicon](https://steamcommunity.com/sharedfiles/filedetails/?id=3856791412) — OpenStarbound mod with the same author as CosmicExt. Also likely has compiled bytecode.
- [Light Limiter](https://steamcommunity.com/sharedfiles/filedetails/?id=3470727854) — neither compatible with nor necessary on xStarbound for obvious reasons.
- [MUCHU's Simplified Chinese localisation for OpenStarbound UIs](https://steamcommunity.com/sharedfiles/filedetails/?id=3863608267) — not compatible with xStarbound because it specifically localises OpenStarbound's specific added UIs.
- [NEONPUNK Title Screen [oSB]](https://steamcommunity.com/sharedfiles/filedetails/?id=3359876550) — partially incompatible with xStarbound due to this mod's dependence on OpenStarbound's title screen changes.
- [OpenStarbound Revert](https://steamcommunity.com/sharedfiles/filedetails/?id=3509533339) — ditto.
- [OpenUI](https://steamcommunity.com/workshop/filedetails/?id=3546647977), its [Race Extender](https://steamcommunity.com/sharedfiles/filedetails/?id=3546654953), its [third-party Chinese localisation](https://steamcommunity.com/sharedfiles/filedetails/?id=3863162784), and other OpenUI extensions — these have glaring visual issues (namely, the main settings dialogue, server connection dialogue and escape/pause menu) that warrant placing these mods here under _Mod incompatibilities_.
- [oSB Proper AI Dialogue](https://www.nexusmods.com/starbound/mods/1144) — incompatible with xStarbound for the same reason that AI Crew is incompatible. The same xSBCompat policy applies. Consider using Asterbound instead of OpenStarbound for this mod.
- [Phantasy Starbound Title](https://steamcommunity.com/sharedfiles/filedetails/?id=3475986947) — likely not fully compatible with xStarbound due to dependence on OpenStarbound's title screen changes.
- [Slow Movement](https://steamcommunity.com/sharedfiles/filedetails/?id=3847884010) — depends on a patch to OpenStarbound's Mod Binds dialogue. Several settings are not visible or changeable with xStarbound's equivalent. Roleplayers should consider using FezzedTech on xStarbound instead for similar functionality.
- [Starbound - Retro Title Replacer](https://steamcommunity.com/sharedfiles/filedetails/?id=3861951728) — likely not fully compatible with xStarbound due to dependence on OpenStarbound's title screen changes.
- [Starcrash (Cozy Life-Sim)](https://steamcommunity.com/sharedfiles/filedetails/?id=3860680218) and its [Brazilian Portuguese version](https://steamcommunity.com/sharedfiles/filedetails/?id=3860689830) — requires OpenStarbound/Asterbound-only `npc` callbacks and NPC netcode for setting/changing NPC appearances.
- [Stuck Energy Bar](https://steamcommunity.com/sharedfiles/filedetails/?id=3840290285) — is a fix for a (now) stable-OpenStarbound-only bug (which may also manifest on oSBM). Redundant on xStarbound, Asterbound and retail Starbound.
- [Weather parallax changes test](https://steamcommunity.com/sharedfiles/filedetails/?id=3865454581) — requires a weather-based parallax feature present only in Asterbound and OpenStarbound that modifies netcode, and is therefore not compatible with xStarbound.

The following OpenStarbound mods have an author who is actively hostile to xStarbound and potentially Asterbound:

- [Configurable Currency](https://steamcommunity.com/sharedfiles/filedetails/?id=3820038816). Likely xStarbound-compatible (at least with xSBCompat) anyway. Don't use unless required by a server.
- [Dynamic Proximity Chat](https://steamcommunity.com/sharedfiles/filedetails/?id=3450266347) ([GitHub](https://github.com/cptsalt/Dynamic-Proximity-Chat)). Technically xStarbound-compatible, but unless a server requires this specific mod, xDPC (see _Supported xStarbound and OpenStarbound mods_ above) is recommended instead.
- [(Starbound) Without Number - RPG Mechanics](https://steamcommunity.com/sharedfiles/filedetails/?id=3677633744). Likely xStarbound-compatible (at least with xSBCompat) anyway. Don't use unless required by a server.
- [Warp Doors](https://steamcommunity.com/sharedfiles/filedetails/?id=3608977430) — xStarbound, Asterbound, oSBM or OpenStarbound is required to use the client-side commands for generating warp doors and getting coordinates. The mod must be installed server-side for placed warp doors to function, but placed warp doors function on any client regardless of whether the mod is installed client-side. Don't use unless required by a server.

While the above mods may be compatible with xStarbound (with or without xSBCompat), no xSBCompat patch will be made for these mods due to the hostility of their author.

The following mods are Asterbound-only:

- [Bloom Shader - Asterbound Patch](https://steamcommunity.com/sharedfiles/filedetails/?id=3858791708) — as it says on the tin. Neither compatible with nor necessary on xStarbound.
- [Fleurs Boss Health Bar Framework](https://steamcommunity.com/sharedfiles/filedetails/?id=3857535571) — requires Asterbound-only Lua bindings.
- [Fleurs Vanilla Boss Health Bar](https://steamcommunity.com/sharedfiles/filedetails/?id=3857535700) — requires the Asterbound-only Fleurs Boss Health Bar Framework above.

In terms of general compatibility caveats, Asterbound shader mods are not compatible with xStarbound or OpenStarbound because Asterbound runs on a Vulkan backend instead of OpenGL.

The following mods depend on a Starbound fork other than xStarbound, Asterbound, oSBM or mainline OpenStarbound:

- [Forgemaster's Inventory - Main Inventory](https://steamcommunity.com/sharedfiles/filedetails/?id=3813931790) — depends on a custom OpenStarbound patch/fork created by its author. xStarbound support for scripted inventory replacements based on the author's patch may be added if there is demand.
- [Codex - Tooltips for Crafting Recipes](https://steamcommunity.com/sharedfiles/filedetails/?id=3845135358) — depends on a nightly build of an [OpenStarbound fork](https://github.com/Dessix/OpenStarbound/tree/tooltip-hook) created by its author; will not work on any other Starbound fork. The necessary extensions may be added to xStarbound if there is demand.
- [Polaris Keep Inventory](https://steamcommunity.com/sharedfiles/filedetails/?id=3866751109) — apparently requires a bespoke OpenStarbound patch/fork put out by its author. _Warning:_ The link to that OpenStarbound fork was removed by Steam.

The following mods are dependent on legacy DLLs and thus at least partially _incompatible_ with xStarbound:

- [Camera Look+](https://steamcommunity.com/sharedfiles/filedetails/?id=3386502382) — depends on an obsolete DLL mod. Use [Camera Look++](https://steamcommunity.com/sharedfiles/filedetails/?id=3754903454) (see _Supported xStarbound, Asterbound, oSBM and OpenStarbound mods_ above) instead.
- [Remote Module](https://steamcommunity.com/sharedfiles/filedetails/?id=2943917766) — requires a Windows DLL attached to retail Starbound, so it won't work and is likely to log script errors.
- [Русификатор Zoom Keybinds](https://steamcommunity.com/sharedfiles/filedetails/?id=2980671752) — technically fully compatible, but the mod it patches isn't compatible anyway.
- [Text to Speech Droids](https://steamcommunity.com/sharedfiles/filedetails/?id=2933125939) — depends on an obsolete DLL mod. Won't do anything on xStarbound or other Starbound forks.
- [Unitilities | Lua Modding Library](https://steamcommunity.com/sharedfiles/filedetails/?id=2826961297) — the Hasibound-DLL-specific functionality is not supported by xStarbound.
  - **[Removal caveats]** Removal breaks any mod scripts (none known) that are dependent on this library mod to work properly.
- [Zoom Keybinds](https://steamcommunity.com/sharedfiles/filedetails/?id=2916058850) — will log script errors (xStarbound has differently named callbacks) and is redundant anyway because xStarbound already fully supports this feature.
- Mods that patch in DLL-based «body dynamics» support for other mods. These won't do anything.

The following retail mods are _NOT_ fully compatible with xStarbound due to redundancy or visual issues:

- [1x UI scaling](https://steamcommunity.com/sharedfiles/filedetails/?id=1782208070), [3x UI scaling](https://steamcommunity.com/sharedfiles/filedetails/?id=2681858844), [4x UI scaling](https://steamcommunity.com/sharedfiles/filedetails/?id=2870596125) and other UI scaling mods — these won't do anything and are redundant. Any non-scaling features in such mods should still work though.
- [Alternative Mods Menu Button](https://steamcommunity.com/sharedfiles/filedetails/?id=744929741) — not fully visually compatible with xStarbound v5.1+. On xStarbound, this mod's **MODS** button is forced onto the right side, looks wonky, leaves an OpenStarbound-like gap between **OPTIONS** and **QUIT**.
- [Futara's Dragon Pixel Full Bright Shader](https://steamcommunity.com/sharedfiles/filedetails/?id=2422986190) — not compatible with xStarbound or any other major fork because retail shaders are no longer supported by the forks. That said, all major forks include this shader's main feature, fullbright for pixels with an alpha value of 254 (or `fe` in hexadecimal); this «alpha fullbright» can be disabled if desired in xClient's shaders menu under xShade. If requested, a compatibility shim for retail shaders may be added to xSBCompat.
- [Optimizebound](https://steamcommunity.com/sharedfiles/filedetails/?id=902555153) and its [two](https://steamcommunity.com/sharedfiles/filedetails/?id=2954344118) [counterparts](https://steamcommunity.com/sharedfiles/filedetails/?id=2954354494) — their PNG compression does not play well with xClient's hardware cursor, potentially making it invisible. Use `/cursor off` if you want to use these mods.

</details>

## Network compatibility

**xStarbound v5.1+ supports an «out-of-band» protocol for mod synchronisation that doesn't affect compatibility with other clients or servers. Additionally, xStarbound supports a modified networking protocol that adds support for chat metadata, which is used by certain mods if present. However, for compatibility, this modified protocol is _disabled by default_ on xClient and xServer installs. To enable the modified protocol on xClient, change `"useNewProtocol"` to `true` in `xclient.config`.**

<details>

<summary>⚙️ <b>Networking info</b> </summary>

> **Overriding networking features:** Prepending `@` to a server address in the connection dialogue bypasses mod synchronisation if you're connecting to an xServer v5.1+ (or compatible) server. Additionally, if `"useNewProtocol"` is enabled on your client, prepending `@` to a server address in the connection dialogue also lets you connect to any non-xStarbound server (or to an xStarbound server with the chat protocol disabled). In short, the `@` prefix disables all non-retail networking features when connecting to a server.

Mod synchronisation requires xClient v5.1+ on the client and xServer v5.1+ (or a compatible server) server-side. Other things to note:

- For xClient v5.1+ users, you must have Steam running (and xClient must be built with Steam support) in order to automatically download Workshop mods that aren't already present in mod directories accessible to your xClient install.
- Clients without mod synchronisation support (OpenStarbound, Asterbound, older xStarbound, retail, etc.) can still connect to xServer v5.1+ (or compatible servers) that have mod synchronisation enabled; they just won't synchronise mods automatically prior to connecting.

The following applies to xServer servers using the newer chat protocol:

- Retail client users can still connect, but won't support xStarbound chat metadata.
- Users of Asterbound and OpenStarbound clients need to tick the «FORCE LEGACY» box on the connection screen before connecting, but won't be able to take advantage of xStarbound chat metadata. The «Open» protocol used by Asterbound and OpenStarbound has its own chat metadata support, but this is _not_ compatible with xStarbound's protocol for technical reasons.

</details>

## Building

This repository is already set up for easy building (mostly @kblaschke's work, with an updated Windows build script and some additional fixes by @fezzedone). Follow the appropriate instructions for your OS if listed; if your OS _isn't_ listed, adjustments generally shouldn't be too complex.

<details>

<summary>🐧 <b>Linux</b></summary>

#### Dynamically linked builds

On Linux, the xStarbound binaries are by default built against the system libraries. To build xStarbound on any reasonably up-to-date Linux install (assuming `bash` or `zsh`):

Wayland should work OOTB if you're using the `xclient.sh`. If you're running the binary yourself, you can enable this support yourself with `SDL_VIDEODRIVER="wayland"`.

1. If you're on SteamOS, run `sudo steamos-readonly disable`.
2. Make sure you have GCC installed; it should come preinstalled on most distros. If not, install your distribution's «base development» package.
3. Install CMake, Git and the required build libraries for xStarbound:
   - _Arch-based distros (CachyOS, Endeavour, etc.):_ `sudo pacman -S clang cmake git ninja mesa libx11 glu libxcb libxrender libxi libxkbcommon libxkbcommon-x11 egl-wayland qt6-svg qt6-base sdl2 libpng freetype2 libvorbis opus glew re2` (you may need to `-Syu` first)
   - _RPM/`dnf`-based distros:_ `sudo dnf install gcc-c++ clang cmake git ninja-build mesa-libGLU libXrender libXi libxkbcommon egl-wayland qt6-qtbase qt6-qtsvg SDL2-devel libpng-devel freetype-devel libvorbis-devel opus-devel glew-devel re2-devel` (yes, Fedora doesn't come with a C++ compiler preinstalled!)
   - _Debian/`apt`-based distros:_ `sudo apt install clang cmake git ninja-build build-essential libgl1-mesa-dev libglu1-mesa-dev mesa-common-dev libx11-xcb-dev libglu1-mesa-dev libxrender-dev libxi-dev libxkbcommon-dev libxkbcommon-x11-dev libegl1-mesa-dev qt6-base qt6-svg libsdl2-dev libpng-dev libfreetype6-dev libvorbis-dev libopus-dev libglew-dev libre2-dev`
   - _Gentoo:_ `sudo emerge -a llvm-core/clang dev-vcs/git dev-build/cmake dev-build/ninja media-libs/mesa virtual/glu x11-misc/xcb x11-libs/libGLw x11-libs/libXrender x11-libs/libXi x11-libs/libxkbcommon gui-libs/egl-wayland media-libs/libsdl2 dev-qt/qtbase dev-qt/qtsvg media-libs/freetype media-libs/libvorbis media-libs/libpng media-libs/opus media-libs/glew dev-libs/re2`
   - _SteamOS:_ `sudo steamos-readonly disable; sudo pacman -Syu clang cmake git ninja mesa libx11 glu libxcb libxrender libxi libxkbcommon libxkbcommon-x11 egl-wayland qt6-svg qt6-base sdl2 libpng freetype2 libvorbis opus re2; sudo steamos-readonly enable`
4. `git clone --recursive https://github.com/xStarbound/xStarbound.git` (`--recursive` is needed to clone the Opus sources in `$src/extern/opus`, which may be necessary on some configurations)
5. `cd xStarbound/`
6. `CC=/usr/bin/clang CXX=/usr/bin/clang++ cmake -DCMAKE_BUILD_TYPE=Release -DSTAR_ENABLE_STEAM_INTEGRATION=ON -DSTAR_USE_RPMALLOC=ON -DPACKAGE_XSB_ASSETS=ON -S . -B build/ -G Ninja` (Clang is recommended now, but you can use `gcc` and `g++` instead for GCC)
7. `cmake --build build/`
8. `cmake --install build/ --prefix ${sbInstall}/` (replace `${sbInstall}` with the path to your Starbound install)
9. `cp scripts/linux/{xclient,xserver,mod_uploader}.sh ${sbInstall}/linux/`
10. Run `./xclient.sh` to play or `./xserver.sh` to host the server! Optionally configure Steam or your other launcher to launch `${sbInstall}/linux/xclient.sh`.

> **Important:** If you're getting library linking errors while attempting to build or run xStarbound (this is likely on Debian-based distros, Slackware and CentOS due to their older libraries) or your distro is old enough to still use `yum` or `apt-get`, you'll need to either build a statically linked version of xStarbound (see below), figure out how to build xStarbound against the Steam runtime (hint: update the runtime's CMake somehow!) or find a way to update your system libraries.

#### Statically linked builds

To build a statically linked version of xStarbound (assuming `bash` or `zsh`):

> **Important:** It is _highly_ recommended you use an older LTS distribution such as Debian 11 or 12, or Ubuntu 20.x or 22.x, in order to guarantee portability. You can use a Docker, Toolbox or Podman container for this. If the chosen distro does not have CMake 4.0+ available in its repositories, download the latest `tar.gz` archive from [CMake's website](https://cmake.org/download/), extract it somewhere, and add its `bin/` directory to your `$PATH` _instead_ of installing it via the package manager.

1. If you're on SteamOS, run `sudo steamos-readonly disable`.
2. Make sure you have GCC installed; it should come preinstalled on most distros. If not, install your distribution's «base development» package.
3. Install CMake, Git and the required build libraries for xStarbound:
   - _Arch-based distros (CachyOS, Endeavour, etc.):_ `sudo pacman -S clang cmake git ninja patchelf mesa libx11 glu libxcb libxrender libxi libxkbcommon libxkbcommon-x11 egl-wayland` (you may need to `-Syu` first)
   - _RPM/`dnf`-based distros:_ `sudo dnf install gcc-c++ clang cmake git ninja-build patchelf mesa-libGLU libXrender libXi libxkbcommon egl-wayland xcb* libX11-xcb` (yes, Fedora doesn't come with a compiler preinstalled!)
   - _Debian/`apt`-based distros:_ `sudo apt install clang cmake git ninja-build patchelf build-essential libgl1-mesa-dev libglu1-mesa-dev mesa-common-dev libx11-xcb-dev libglu1-mesa-dev libxrender-dev libxi-dev libxkbcommon-dev libxkbcommon-x11-dev libegl1-mesa-dev libxcb-*`
   - _Gentoo:_ `sudo emerge -a sys-devel/clang dev-vcs/git dev-build/cmake dev-build/ninja dev-util/patchelf media-libs/mesa virtual/glu x11-misc/xcb x11-libs/libGLw x11-libs/libXrender x11-libs/libXi x11-libs/libxkbcommon gui-libs/egl-wayland`
   - _SteamOS:_ `sudo steamos-readonly disable; sudo pacman -Syu clang cmake git ninja patchelf mesa libx11 glu libxcb libxrender libxi libxkbcommon libxkbcommon-x11 egl-wayland; sudo steamos-readonly enable`
4. `mkdir -p ~/.local/opt; git clone https://github.com/microsoft/vcpkg.git ~/.local/opt/vcpkg`
5. `cd ~/.local/opt/vcpkg; ./bootstrap-vcpkg.sh -disableMetrics` (yes, VCPKG sends telemetry by default)
6. `cd $devDirectory` (where `$devDirectory` is the folder you want to put the xStarbound source in)
7. `git clone --recursive https://github.com/xStarbound/xStarbound.git` (`--recursive` is needed to clone the Opus sources in `$src/extern/opus`, which may be necessary on some configurations)
8. `cd xStarbound/; export VCPKG_ROOT="${HOME}/.local/opt/vcpkg"; export PATH="${VCPKG_ROOT}:${PATH}"`
9. `CC=/usr/bin/clang CXX=/usr/bin/clang++ cmake --build cmake-build-linux-x86_64/ --preset "linux-vcpkg-x86_64-release" -G Ninja` (Clang is recommended on up-to-date distros; GCC — `gcc` and `g++` — on less up-to-date ones)
10. `cmake --install cmake-build-linux-x86_64/ --prefix ${sbInstall}/` (replace `${sbInstall}` with the path to your Starbound install)
11. `cp scripts/linux/{xclient-static,xserver,mod_uploader}.sh ${sbInstall}/linux/`
12. `mv ${sbInstall}/linux/xclient-static.sh ${sbInstall}/linux/xclient.sh`
13. Optionally configure Steam or your other launcher to launch `${sbInstall}/xsb-linux/xclient.sh`.

#### Nix / NixOS

See [`$xsbSrc/nix/README.md`](nix/README.md) as well as the [`nix/` directory](nix/). The Nix flake is currently out of date.

</details>

<details>

<summary>🪟 <b>Windows</b> </summary>

To build and install xStarbound on Windows 10 or 11:

1. Download and install [Visual Studio 2022](https://visualstudio.microsoft.com/vs/whatsnew/) and [CMake](https://cmake.org/download/). For Visual Studio, make sure to install C++ support (and optionally the game dev stuff) when the VS installer asks you what to install. For CMake, make sure you download and use the `.msi` installer for 64-bit Windows.
2. Install [Git](https://git-scm.com/download/win); the build script _requires_ Git. On the «Adjusting your PATH environment» page of the installation wizard, make sure to select the _second_ option[^gitOptions], which the wizard recommends anyway.
3. Open up Git Bash and run `git clone --recursive https://github.com/xStarbound/xStarbound.git`.
4. Go into `scripts\windows\` and double-click `build.bat`. CMake and VCPKG will take care of the entire build process.
5. If the build succeeds, you will be prompted to select your Starbound install directory.
6. Optionally configure Steam, GoG or [MultiBound2](https://github.com/zetaPRIME/MultiBound2) to launch `xsb-win64\xclient.exe`.

[^gitOptions]: Linux/WSL nerds _can_ use the third option; xStarbound's build script doesn't depend on the overridden CLI tools.

> **Building on older Windows versions:** Building on earlier versions of Windows is _not_ recommended, although it _should_ still be possible to build xStarbound on Windows 7, 8 or 8.1 if you can get VS 2022 installed.

</details>

<details>

<summary>🍎 <b>macOS and other OSes</b></summary>

> **FreeBSD builds:** Builds for FreeBSD are now available on xStarbound's GitHub CI. Check the [Actions](https://github.com/xStarbound/xStarbound/actions) page for prebuilt per-commit FreeBSD build downloads. If you want to build xStarbound yourself, use the build instructions below.

The basic process for building on macOS, older Windows versions and other OSes:

1. Install CMake, a C++ compiler toolchain and (optionally) Git.
   - On _macOS 10.11+_, you should use [Homebrew](https://brew.sh/) to install CMake, Git and the needed build dependencies on your system. Manual installation of dependencies via wizards or drag-and-drop is likely to cause build issues or be a pain to work with.
   - If you're targeting _older versions of macOS / OS X_, look into [Tigerbrew](https://github.com/mistydemeo/tigerbrew). Expect to do more tinkering and/or manual installation of build dependencies.
   - Most _BSDs_ and other reasonably up-to-date _\*nix OSes_ (like Haiku) should have the necessary packages in their ports system or equivalent. Make sure to disable Steam and Discord integrations.
   - For _Windows XP_ or _Vista_ targets, your best bet is to use Visual Studio 2017 or 2019 on a newer version of Windows or on WINE with the `v141_xp` toolchain (it doesn't work on VS 2022!). Make sure to disable Steam and Discord integrations.
   - Targeting _older Windows versions_, _pre-OSX Mac OS_, _Android_, the _Switch_ or any other niche device or OS is left as an exercise for the reader.
2. If you can, install any dependencies needed to build SDL2 and GLEW on your OS. If you can't, hopefully VCPKG runs on your build OS and/or has packages for your target OS. If not, get ready for a lot of tinkering.
3. If you're not using Git or don't have it installed, download the latest xStarbound source ZIP, extract it somewhere and go to step 5. Otherwise go to the next step.
4. If you're using Git, run `git clone https://github.com/xStarbound/xStarbound.git` in a terminal or command prompt, or use a graphical Git utility to download the repo.
5. In the xStarbound directory, run `cmake -DCMAKE_BUILD_TYPE=Release -S . -B build/`. On some OSes, you may need to add the full path to your CMake executable to the beginning of the command. If necessary, add `-DCMAKE_C_COMPILER=<path to C++ compiler> -DCMAKE_CXX_COMPILER=<path to C++ compiler>`. Note that a CMake build preset already exists for modern macOS; consider using that if you have build issues.

> **ARM / Apple Silicon builds:** @LumiKalt's floating-point defines in [`$xsb/source/core/StarColor.cpp`](source/core/StarColor.cpp) do not work on Clang targeting ARM or Apple Silicon (i.e., modern Macs, mobile devices, etc.). This means slight, almost unnoticeable idiosyncrasies in `?hueshift` and `?saturation` image directives that do not match the x86-64 Windows and Linux builds of xStarbound (or the Windows builds of retail Starbound, OpenStarbound and oSBM).
>
> This is a minor issue that doesn't affect most generated cosmetics/armour or other generated directives, as they don't use these directives, but a discrepancy is a discrepancy. To fix this discrepancy, remove `-ffast-math` (MSVC: `/fp:fast`) from the appropriate compiler flags in [`CMakeLists.txt`](CMakeLists.txt) for `Release`, `RelWithDebInfo` and `RelWithAsserts` builds, and (if necessary) add `-fno-fast-math -ffp-contract=off` to those flags before building.

> **Old/niche OSes and compilers:** If you're targeting an old OS or a niche/outdated compiler, or you're getting linker or compiler errors related to function mismatches or unrecognised options, you should remove `-flto` (GCC and Clang compiler flag), `/GL` (MSVC compiler flag) and `/LTCG` (MSVC linker flag) from the compiler flags in `$xsb/CMakeLists.txt`. Also consider removing these flags if you have 16 GB or less of RAM or a low-end CPU, as link-time optimisation is very RAM- and CPU-intensive. Link-time optimisation is also not recommended for cross-compiled builds (which is why it is already disabled for some such builds in `CMakeLists.txt`).

</details>

### Packaging and installing xSB assets

The build system can automatically take care of packaging the additional xSB assets and install the resulting .pak file automatically. To enable asset packing, pass `-DPACKAGE_XSB_ASSETS=ON` to the CMake command, e.g. after the `--preset` argument. This will create a directory `xsb-assets` in the project's main dir, and package the resources in `assets/xSBassets` into a `packed.pak` file.

It is important to note that automatic packaging will _only_ work if the built binaries (specifically `asset_packer[.exe]`) run on the host system. If you are cross-compiling, e.g. for a different CPU architecture (building for ARM64 on a x64 OS) or a different OS (building with MinGW on Linux, or with WSL on Windows), this feature cannot be used. In this case, you have to manually package the assets with an asset*packer that runs locally, and copy the resulting file to `xsb-assets/packed.pak` \_before installing the project*. Due to how CPack works, this is only feasible when packaging manually from the install dir.

### Tracy profiler support

xStarbound now supports [the Tracy profiler](https://github.com/wolfpld/tracy)! To build xStarbound with Tracy, tack `-DXSB_ENABLE_TRACY` onto the end of the _first_ CMake configuration command from the appropriate build instructions for your OS/platform.

To build the Tracy profiler on Linux, `cd $xsb/tracy`, then `mkdir -p build; cmake -B build/ -DCMAKE_BUILD_TYPE=Release; cmake --build build/ --config Release --parallel`. The profiler binary will be a file called `tracy-profiler` in `$xsb/tracy/build/`; feel free to move this to `~/.local/bin/` or wherever else you find convenient.

Windows users can download a prebuilt Tracy profiler [here](https://github.com/wolfpld/tracy/releases/latest) or build it themselves using the build instructions in section 2.3 of [Tracy's manual](tracy.pdf).

#### Tracy Pluto/Lua callbacks

`tracy` callbacks are now available in all script contexts on Tracy-instrumented builds of xStarbound, allowing modders to instrument and profile their scripts. See section 3.12 of [Tracy's manual](tracy.pdf) for more information. (Don't forget to use an `if tracy` clause to check if you're on a Tracy-instrumented build first!)

## Contributing

**Pull requests and feature proposals are welcome!** Just be sure to follow a few rules:

- **No politics in your code.** End of story. Attempts to smuggle politics into the codebase or anything related _will be rejected_, and likely with prejudice. Yes, «politics» includes identity-based activism. That said, political discussion is allowed on the Discord and Stoat guilds.
- LLM-written code is at least up for consideration (not necessarily _accepted_) as long as you _declare your LLM / AI agent usage up front_ and _don't just hand over outright slop_. Try to avoid that «lazy AI user» code smell — that massively ups rejection chances — and if you must, use a good LLM.
- All proposed Lua/Pluto API extensions must use the `SmugglePtr` tracking interface (see [`$xsb/source/core/StarLua.hpp`](source/core/StarLua.hpp)) or otherwise be «borrow-checked» at runtime or compile time. This includes any object references used by bindings, which must be owned or properly borrow-checked. Several operator and macro wrappers are available for your convenience. Any Lua API extensions or other Lua/Pluto-extending C/C++ code that aren't properly «borrow-checked» will be either modified or rejected.
- Any proposed default changes to visuals or UI, including on-by-default shaders, rendering changes, visual tweaks, etc., that aren't strictly bugfixes, will be rejected automatically. _Don't do this._ Leave this kind of thing to other forks like OpenStarbound, Asterbound, etc. However, adding scaffolding for visual changes toggled by an asset mod (or optional config setting) is fine as long as the changes are _off by default_ without the mod or setting.

## Stoat and Discord groups

For support, suggestions or just plain old chit-chat, check out [FezzedOne's Corner on Stoat](https://stt.gg/BG79mBDm) and the [xStarbound Discord group](https://discord.gg/GJ5RTkyFCX).

## Font attributions

Attributions for the fonts that come with xStarbound:

- **7 Segmental Digital Display:** By Ash Pikachu Font. Link: https://www.dafont.com/7-segmental-digital-display.font
- **Beech:** By Yuji Oshimoto. Link: http://04.jp.org/ [under **font ps&tt**] (Licence: http://www.dsg4.com/04/extra/font/about.html)
- **Avali Scratch:** By AikaDee. Link: https://fontstruct.com/fontstructions/show/1108804/avali_scratch
- **Free Pixel:** By levelb. Link: https://www.dafont.com/free-pixel.font
- **Hobo (pixelised Koala build version):** By Chucklefish, of course.
- **Iosevka:** By @be5invis. Link: https://typeof.net/Iosevka/ (GitHub link: https://github.com/be5invis/Iosevka)
- **LED Real:** By Matthew Welch. Link: https://www.dafont.com/led-real.font
- **Libre Barcode 128:** By Lasse Fister. Link: https://fonts.google.com/specimen/Libre+Barcode+128
- **Libre Barcode 128 Text:** By Lasse Fister. Link: https://fonts.google.com/specimen/Libre+Barcode+128+Text
- **Moder Dos:** By Grandoplex Productions. Link: https://fontmeme.com/fonts/moder-dos-437-font/
- **Newspaper Cutout White on Black:** By onlygfx.com. Link: https://www.dafont.com/newspaper-cutout-white-on-black.font
- **Pixel Arial 11:** By «Max». Link: https://www.dafont.com/pixel-arial-11.font
- **Pixel Operator:** By Jayvee Enaguas. Link: https://www.dafont.com/pixel-operator.font
- **Pixolde:** By jeti. Link: https://www.dafont.com/pixolde.font
- **Roses are FF0000:** By AJ Paglia. Link: https://www.dafont.com/roses-are-ff0000.font
- **Runescape UF:** By Nathan P. Link: https://www.dafont.com/runescape-uf.font
- **Smooth Hobo:** By The_Pro. Link to Steam community page: https://steamcommunity.com/profiles/76561198054550016
- **Space Mono:** By Colophon Foundry. Link: https://fonts.google.com/specimen/Space+Mono
- **UnifontEX:** By @stgiga (fork of GNU Unifont). Link: https://stgiga.github.io/UnifontEX/ (GitHub: https://github.com/stgiga/UnifontEX)
- **VCR OSD Mono:** By Riciery Leal. Link: https://www.dafont.com/vcr-osd-mono.font
