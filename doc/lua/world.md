# `world`

The `world` table contains bindings that perform actions within a specified world, such as querying or modifying entities, tiles, etc. in that world.

The `world` table is available in the following script contexts:

- universe client scripts (client-side, only on xStarbound)
- world context scripts (server-side)
- pane scripts (client-side, _not_ including pane scripts run in the game's main menu)
- container interface scripts (client-side)
- monster, NPC and object scripts (client-side for client-mastered entities, server-side for server-mastered entities)
- monster and object animation scripts (client-side)
- stagehand scripts (server-side)
- generic player scripts (client-side)
- player companion scripts (client-side)
- player deployment scripts (client-side)
- quest scripts (client-side)
- tech scripts (client-side)
- status controller and effect scripts (client-side for client-mastered entities, server-side for server-mastered entities)
- vehicle scripts (client-side for client-mastered entities, server-side for server-mastered entities)
- projectile scripts (client-side for client-mastered projectiles, server-side for server-mastered projectiles)
- active and fireable item scripts (client-side for items used by client-mastered entities, server-side for items used by server-mastered entities)
- active item animation scripts (client-side)
- behaviour scripts (client-side if running on client-mastered entities, server-side if running on server-mastered entities)

The client-sided `world` callbacks are only available to client-sided scripts, while the server-sided callbacks are only available to server-sided scripts.

## Generic bindings

The following `world` bindings are available in both client- and server-side scripts.

---

#### `bool` world.isClient()

#### `bool` world.isServer()

> **Available on xStarbound v4.1.2+, Asterbound and OpenStarbound.**

`world.isClient` returns whether this script is running on the client, while `world.isServer` returns the opposite — whether this script is running on the server.

---

#### `Json` world.getGlobal(`Maybe<String>` key)

#### `Json` world.getGlobals()

> **Available only on xStarbound.**

Returns a global script variable (if `getGlobal` is called with a specified string key) or a JSON object containing all of them (if `getGlobal` is called with no key, or `getGlobals` is called). Global script variables may be any arbitrary JSON value.

On xClient, these variables are shared across all client-side script contexts where the `world` table is available, and persist until disconnection. On xServer, these variables are shared across all script contexts running on a given world, and persist until that world is unloaded.

**Note:** These callbacks are xStarbound's alternative to using `shared` and smuggling global context variables through metatables and library tables, which xStarbound no longer supports.

---

#### `Json` world.setGlobal(`Maybe<String>` key, `Json` value)

#### `Json` world.setGlobals(`JsonObject` newGlobals)

> **Available only on xStarbound.**

Sets a global script variable (if `setGlobal` is called with a specified string key instead of `nil`) or all of them as a single JSON object (if `setGlobal` is called with a `nil` key, or `setGlobals` is called). Global script variables may be any arbitrary JSON value. If the entire globals object is being set at once, any value other than a JSON object is ignored.

On xClient, these variables are shared across all client-side script contexts where the `world` table is available, and persist until disconnection. On xServer, these variables are shared across all script contexts running on a given world, and persist until that world is unloaded.

**Note:** These callbacks are xStarbound's alternative to using `shared` and smuggling global context variables through metatables and library tables, which xStarbound no longer supports.

---

#### `String` world.type()

Returns a string describing the world's type. For terrestrial worlds this will be the primary biome, for instance worlds this will be the instance name, and for ship or generic worlds this will be `"unknown"`.

---

#### `bool` world.terrestrial()

Returns a `true` if the current world is a terrestrial world, i.e., a planet, or `false` otherwise.

---

#### `Vec2I` world.size()

Returns a vector describing the size of the current world in world tiles.

---

#### `float` world.magnitude(`Vec2F` position1, `Vec2F` position2)

Returns the distance (known as a vector magnitude mathematically) between the specified world positions. Use this rather than simple vector subtraction to handle world wrapping.

---

#### `Vec2F` world.distance(`Vec2F` position1, `Vec2F` position2)

Returns the vector difference between the specified world positions. Use this rather than simple vector subtraction to handle world wrapping.

---

#### `bool` world.polyContains(`PolyF` poly, `Vec2F` position)

Returns `true` if the specified poly contains the specified position in world space and `false` otherwise.

---

#### `Vec2F` world.xwrap(`Vec2F` position)

Returns the specified position with its X coordinate wrapped around the world width.

#### `float` world.xwrap(`float` xPosition)

Returns the specified X position wrapped around the world width.

---

#### `Variant<Vec2F, float>` world.nearestTo(`Variant<Vec2F, float>` sourcePosition, `Variant<Vec2F, float>` targetPosition)

Returns the point nearest to (i.e. on the same side of the world as) the source point. Either argument can be specified as a `Vec2F` point or as a `float` X position. The type of the targetPosition determines the return type.

---

#### `bool` world.pointCollision(`Vec2F` point, [`CollisionSet` collisionKinds])

Returns `true` if the generated collision geometry at the specified point matches any of the specified collision kinds and `false` otherwise.

---

#### `bool` world.pointTileCollision(`Vec2F` point, [`CollisionSet` collisionKinds])

Returns `true` if the tile at the specified point matches any of the specified collision kinds and `false` otherwise.

---

#### `Tuple<Maybe<Vec2F>, Maybe<Vec2F>>` world.lineCollision(`Vec2F` startPoint, `Vec2F` endPoint, [`CollisionSet` collisionKinds])

If the line between the specified points overlaps any generated collision geometry of the specified collision kinds, returns the point at which the line collides, or `nil` if the line does not collide. If intersecting a side of the poly, also returns the normal of the intersected side as a second return.

---

#### `bool` world.lineTileCollision(`Vec2F` startPoint, `Vec2F` endPoint, [`CollisionSet` collisionKinds])

Returns `true` if the line between the specified points overlaps any tiles of the specified collision kinds and `false` otherwise.

---

#### `Maybe<pair<Vec2F, Vec2F>>` world.lineTileCollisionPoint(`Vec2F` startPoint, `Vec2F` endPoint, [`CollisionSet` collisionKinds])

Returns a table of `{position, normal}` where `position` is the position that the line intersects the first collidable tile, and `normal` is the collision normal. Returns `nil` if no tile is intersected.

---

#### `bool` world.rectCollision(`RectF` rect, [`CollisionSet` collisionKinds])

Returns `true` if the specified rectangle overlaps any generated collision geometry of the specified collision kinds and `false` otherwise.

---

#### `bool` world.rectTileCollision(`RectF` rect, [`CollisionSet` collisionKinds])

Returns `true` if the specified rectangle overlaps any tiles of the specified collision kinds and `false` otherwise.

---

#### `bool` world.polyCollision(`PolyF` poly, [`Vec2F` position], [`CollisionSet` collisionKinds])

Returns `true` if the specified polygon overlaps any generated collision geometry of the specified collision kinds and `false` otherwise. If a position is specified, the polygon coordinates will be treated as relative to that world position.

---

#### `List<Vec2I>` world.collisionBlocksAlongLine(`Vec2F` startPoint, `Vec2F` endPoint, [`CollisionSet` collisionKinds], [`int` maxReturnCount])

Returns an ordered list of tile positions along the line between the specified points that match any of the specified collision kinds. If maxReturnCount is specified, the function will only return up to that number of points.

---

#### `List<pair<Vec2I, LiquidLevel>>` world.liquidAlongLine(`Vec2F` startPoint, `Vec2F` endPoint)

Returns a list of pairs containing a position and a `LiquidLevel` for all tiles along the line between the specified points that contain any liquid.

---

#### `Vec2F` world.resolvePolyCollision(`PolyF` poly, `Vec2F` position, `float` maximumCorrection, [`CollisionSet` collisionKinds])

Attempts to move the specified poly (relative to the specified position) such that it does not collide with any of the specified collision kinds. Will only move the poly up to the distance specified by maximumCorrection. Returns `nil` if the collision resolution fails.

---

#### `bool` world.tileIsOccupied(`Vec2I` tilePosition, [`bool` foregroundLayer], [`bool` includeEphemeral])

Returns `true` if the specified tile position is occupied by a material or tile entity and `false` if it is empty. The check will be performed on the foreground tile layer if `foregroundLayer` is `true` (or unspecified) or the background tile layer if it is `false`. The check will include ephemeral tile entities such as preview objects if includeEphemeral is `true`, and will not include these entities if it is `false` (or unspecified).

---

#### `bool` world.placeObject(`String` objectName, `Vec2I` tilePosition, [`int` direction], [`Json` parameters], [`bool` forcePlacement])

> _The `forcePlacement` parameter is only available on xStarbound._

Attempts to place the specified object into the world at the specified position, preferring it to be right-facing if direction is positive (or unspecified) and left-facing if it is negative. If parameters are specified they will be applied to the object. If `forcePlacement` is `true`, ignores all object placement restrictions (tile/object overlaps, anchors, etc.), aside from xServer/wrapper build protection, when placing the object; usage of forced placement requires xClient but not xServer. Returns `true` if the object is placed successfully or `false` otherwise.

---

#### `EntityId` world.spawnItem(`ItemDescriptor` item, `Vec2F` position, [`unsigned` count], [`Json` parameters], [`Vec2F` velocity], [`float` intangibleTime])

Attempts to spawn the specified item into the world as the specified position. If item is specified as a name, it will optionally apply the specified count and parameters. The item drop entity can also be spawned with an initial velocity and intangible time (delay before it can be picked up) if specified. Returns an `EntityId` of the item drop if successful and `nil` otherwise. If a `nil` item descriptor is specified, nothing is spawned.

---

#### `List<EntityId>` world.spawnTreasure(`Vec2F` position, `String` poolName, `float` level, [`unsigned` seed])

Attempts to spawn all items in an instance of the specified treasure pool with the specified level and seed at the specified world position. Returns a list of `EntityId`s of the item drops created if successful and `nil` otherwise.

---

#### `EntityId` world.spawnMonster(`String` monsterType, `Vec2F` position, [`Json` parameters])

Attempts to spawn a monster of the specified type at the specified position. If parameters are specified they will be applied to the spawned monster. If they are unspecified, they default to an object setting aggressive to be randomly `true` or `false`. Level for the monster may be specified in parameters. Returns the `EntityId` of the spawned monster if successful and `nil` otherwise.

---

#### `EntityId` world.spawnNpc(`Vec2F` position, `String` species, `String` npcType, `float` level, [`unsigned` seed], [`Json` parameters])

Attempts to spawn an NPC of the specified type, species, level with the specified seed and parameters at the specified position. Returns `EntityId` of the spawned NPC if successful and `nil` otherwise.

---

#### `EntityId` world.spawnStagehand(`Vec2F` position, `String` type, [`Json` overrides])

Attempts to spawn a stagehand of the specified type at the specified position with the specified override parameters. Returns `EntityId` of the spawned stagehand if successful and `nil` otherwise.

---

#### `EntityId` world.spawnProjectile(`String` projectileName, `Vec2F` position, [`EntityId` sourceEntityId], [`Vec2F` direction], [`bool` trackSourceEntity], [`Json` parameters])

Attempts to spawn a projectile of the specified type at the specified position with the specified source entity ID, direction, and parameters. If trackSourceEntity is `true` then the projectile's position will be locked relative to its source entity's position. Returns the `EntityId` of the spawned projectile if successful and `nil` otherwise.

---

#### `EntityId` world.spawnVehicle(`String` vehicleName, `Vec2F` position, [`Json` overrides])

Attempts to spawn a vehicle of the specified type at the specified position with the specified override parameters. Returns the `EntityId` of the spawned vehicle if successful and `nil` otherwise.

---

#### `float` world.threatLevel()

Returns the threat level of the current world.

---

#### `double` world.time()

Returns the absolute time of the current world.

---

#### `unsigned` world.day()

Returns the absolute numerical day of the current world.

---

#### `double` world.timeOfDay()

Returns a value between 0 and 1 indicating the time within the day of the current world.

---

#### `float` world.dayLength()

Returns the duration of a day on the current world.

---

#### `Maybe<String>` world.biomeAt(`Vec2I` tilePos, `Maybe<bool>` getBlockBiome)

> **Only available on xStarbound.**

Returns the biome at the given world tile position for this world, or `nil` if there's no biome there. If `getBlockBiome` is `false` or unspecified, this returns the biome that affects the visible _parallax_; if `true`, this returns any biome or sub-biome at the location, even if it _doesn't_ affect parallax.

---

#### `Maybe<JsonObject>` world.biomeParametersAt(`Vec2I` tilePos, `Maybe<bool>` getBlockBiome)

> **Only available on xStarbound.**

Similar to `world.biomeAt` above, but returns a JSON object containing the parameters for any biome at the specified location, or `nil`/`null` if there's no biome there. `getBlockBiome` functions as it does for `world.biomeAt`.

---

#### `Json` world.getProperty(`String` propertyName, [`Json` defaultValue])

Returns the JSON value of the specified world property, or defaultValue or `nil` if it is not set.

---

#### `void` world.setProperty(`String` propertyName, `Json` value)

Sets the specified world property to the specified value.

---

#### `LiquidLevel` world.liquidAt(`Vec2I` position)

Returns the `LiquidLevel` at the specified tile position, or `nil` if there is no liquid.

#### `LiquidLevel` world.liquidAt(`RectF` region)

Returns the average `LiquidLevel` of the most plentiful liquid within the specified region, or `nil` if there is no liquid.

---

#### `float` world.gravity(`Vec2F` position)

Returns the gravity at the specified position. This should be consistent for all non-dungeon tiles in a world but can be altered by dungeons.

---

#### `bool` world.spawnLiquid(`Vec2F` position, `LiquidId` liquid, `float` quantity)

Attempts to place the specified quantity of the specified liquid at the specified position. Returns `true` if successful and `false` otherwise.

> **xStarbound v4.2:** If `"bypassBuildChecks"` is enabled on xServer, liquid placement does not «proc» falling tiles or liquid flows outside of the liquid type being spawned.

---

#### `LiquidLevel` world.destroyLiquid(`Vec2F` position)

Removes any liquid at the specified position and returns the LiquidLevel containing the type and quantity of liquid removed, or `nil` if no liquid is removed.

---

#### `bool` world.isTileProtected(`Vec2F` position)

Returns `true` if the tile at the specified position is protected and `false` otherwise.

---

#### `List<Json>` world.findPlatformerPath(`Vec2F` startPosition, `Vec2F` endPosition, `JsonObject` movementParameters, `JsonObject` searchParameters)

Attempts to synchronously pathfind between the specified positions using the specified movement and pathfinding parameters. Returns the path as a list of nodes as successful, or `nil` if no path is found.

The `movementParameters` are standard actor movement parameters. See `$xSBassets/scripts/pathing.lua` for examples of the `searchParameters`.

> _On xStarbound, enabling `multiJump` in the `airJumpProfile` within `movementParameters` allows the A\* platformer to use mid-air jumps in pathing._

Example of a returned list of path nodes:

```lua
jarray{
    jobject{
        cost = 12.0 -- The cost of the action. A `float`.
        action = "Walk" -- The action type. Is one of `"Walk"`, `"Jump"`, `"Arc"`,
        -- `"Drop"`, `"Swim"`, `"Fly"` or `"Land"`.
        jumpVelocity = 25.0 -- For jumps (but not mid-air arcs), the jump velocity.
        source = jobject{ -- The source node where this action is expected to start.
            position = {346.233, 567.234}.
            velocity = {0.0, -12.332}
        },
        target = jobject{ -- The target node where this action is expected to end.
            position = {346.233, 557.25}.
            velocity = {0.0, 0.0}
        }
    },
    ...
}
```

---

#### `PathFinder` world.platformerPathStart(`Vec2F` startPosition, `Vec2F` endPosition, `JsonObject` movementParameters, `JsonObject` searchParameters)

Creates and returns a Lua userdata value which can be used for pathfinding over multiple frames.

The `movementParameters` are standard actor movement parameters. See `$xSBassets/scripts/pathing.lua` for examples of the `searchParameters`.

> _On xStarbound, enabling `multiJump` in the `airJumpProfile` within `movementParameters` allows the A\* platformer to use mid-air jumps in pathing._

The `PathFinder` returned has the following two methods:

##### `bool` explore([`int` nodeLimit])

Explores the path up to the specified node count limit. Returns `true` if the pathfinding is complete and `false` if it is still incomplete. If nodeLimit is unspecified, this will search up to the configured maximum number of nodes, making it equivalent to world.platformerPathStart.

##### `List<Json>` result()

Returns the completed path. This is in the format shown under `world.findPlatformerPath`.

---

#### `float` world.lightLevel(`Vec2F` position)

Returns the current logical light level at the specified position. Requires recalculation of lighting, so this should be used sparingly.

---

#### `float` world.windLevel(`Vec2F` position)

Returns the current wind level at the specified position.

---

#### `bool` world.breathable(`Vec2F` position)

Returns `true` if the world is breathable at the specified position and `false` otherwise.

---

#### `List<String>` world.environmentStatusEffects(`Vec2F` position)

Returns a list of the environmental status effects at the specified position.

---

#### `List<String>` world.weatherStatusEffects(`Vec2F` position)

> **Only available on xStarbound v5.0+, Asterbound and OpenStarbound.**

Returns a list of active weather status effects affecting the specified position (empty if sheltered or no weather effects are active).

---

#### `bool` world.exposedToWeather(`Vec2F` position)

> **Only available on xStarbound v5.0+, Asterbound and OpenStarbound.**

Returns `true` if the specified position is above ground, not submerged in liquid, and unobstructed from the sky along the current wind direction.

---

#### `Maybe<String>` world.activeWeather(`Vec2F` position)

> **Only available on xStarbound v5.0+, Asterbound and OpenStarbound.**

Returns the current weather. This is `nil` if the weather pool on this world has no options. If an area has weather, it will always return the current weather. Note that `"clear"` is a valid weather type (unless an overhaul mod removes it), and usually equivalent to `nil` effects-wise.

---

#### `bool` world.underground(`Vec2F` position)

Returns `true` if the specified position is below the world's surface level and `false` otherwise.

---

#### `bool` world.inSurfaceLayer(`Vec2I` position)

Returns `true` if the world is terrestrial and the specified position is within its surface layer, and `false` otherwise.

> **Warning for non-xStarbound/Asterbound modders:** This callback causes an immediate segfault when invoked with a negative Y coordinate on OpenStarbound and stock Starbound. The bug has been fixed on xStarbound and Asterbound. If stock/OpenStarbound compatibility is important, ensure any position value passed to this callback has a non-negative Y coordinate (i.e., 0 or higher).

---

#### `float` world.surfaceLevel()

Returns the surface layer base height.

---

#### `int` world.oceanLevel(`Vec2I` position)

If the specified position is within a region that has ocean (endless) liquid, returns the world Y level of that ocean's surface, or `0` if there is no ocean in the specified region.

---

#### `Variant<String, bool>` world.material(`Vec2F` position, `String` layerName)

Returns the name of the material at the specified position and layer. Layer can be specified as 'foreground' or 'background'. Returns `false` if the space is empty in that layer. Returns `nil` if the material is NullMaterial (e.g. if the position is in an unloaded sector).

---

#### `String` world.mod(`Vec2F` position, `String` layerName)

Returns the name of the mod at the specified position and layer, or `nil` if there is no mod.

---

#### `float` world.materialHueShift(`Vec2F` position, `String` layerName)

Returns the hue shift of the material at the specified position and layer.

---

#### `float` world.modHueShift(`Vec2F` position, `String` layerName)

Returns the hue shift of the mod at the specified position and layer.

---

#### `unsigned` world.materialColor(`Vec2F` position, `String` layerName)

Returns the colour variant (i.e., painted colour) of the material at the specified position and layer.

---

#### `void` world.setMaterialColor(`Vec2F` position, `String` layerName, `unsigned` color)

Sets the colour variant of the material at the specified position and layer to the specified colour.

---

#### `bool` world.damageTiles(`List<Vec2I>` positions, `String` layerName, `Vec2F` sourcePosition, `String` damageType, `float` damageAmount, [`unsigned` harvestLevel], [`EntityId` sourceEntity])

Damages all tiles in the specified layer and positions by the specified amount. The source position of the damage determines the initial direction of the damage particles. Damage types are: `"plantish"`, `"blockish"`, `"beamish"`, `"explosive"`, `"fire"`, `"tilling"`. Harvest level determines whether destroyed materials or mods will drop as items. Returns `true` if any damage was done and `false` otherwise.

> **xStarbound v4.2+:** If the `"bypassBuildChecks"` world property is enabled on an xStarbound v4.2+ server (regardless of client), tile damage on the world does not «proc» liquid flows, falling tiles or object/plant breakages on neighbouring tiles, and unbreakable objects can be damaged or broken. Objects _occupying_ damaged foreground tiles are still damaged even with the bypass enabled; that is, the bypass only disables changes to tiles and tile entities _not_ explicitly specified by this callback.

> **Technical note:** Tiles with a configured `"health"` value of infinity (`math.huge` in Lua) can only be destroyed with an infinite amount of damage (again, `math.huge` in Lua). The only way to set such a `"health"` value is with a Lua patch script (_not_ a preprocessor script!), as this is the only way to set any value _after_ text parsing, which considers any `inf` or `Infinity` values invalid (as per the JSON standard).

---

#### `bool` world.damageTileArea(`Vec2F` center, `float` radius, `String` layerName, `Vec2F` sourcePosition, `String` damageType, `float` damageAmount, [`unsigned` harvestLevel], [`EntityId` sourceEntity])

Identical to `world.damageTiles`, but applies to tiles in a circular radius around the specified center point.

> **xStarbound v4.2:** Again identical to `world.damageTiles`.

---

#### `List<Vec2I>` world.radialTileQuery(`Vec2F` position, `float` radius, `String` layerName)

Returns a list of existing tiles within `radius` of the given position, on the specified tile layer.

---

#### `List<Vec2I>` world.radialModQuery(`Vec2F` position, `float` radius, `String` layerName)

> **Only available on xStarbound v5.0+ and OpenStarbound.**

Returns a list of tile coordinates within `radius` of the given position that have a material mod on the specified tile layer.

---

#### `bool` world.placeMaterial(`Vec2I` position, `String` layerName, `String` materialName, [`int` hueShift], [`bool` allowOverlap], [`bool` allowFreePlacement])

#### `bool` world.placeMaterial(`Vec2I` position, `String` layerName, `String` materialName, [`int` hueShift], [`bool` allowOverlap])

> _`allowFreePlacement` is only available on xStarbound, and collision modifiers in layer names are only available on xStarbound, Asterbound and OpenStarbound. In-place tile replacement with this callback requires xStarbound v4.2+ on both the client and server._

Attempts to place the specified material in the specified position and layer. If `allowOverlap` is `true`, the material can be placed in a space occupied by mobile entities, otherwise such placement attempts will fail. If `allowFreePlacement` is `true`, the material does not need to be connected to any other tiles to be placed, _any_ material can be placed on either layer regardless of restrictions defined by its asset config, placed materials can overlap objects regardless of collision modifiers, and existing tiles can be replaced Terraria-style (retaining any anchored objects and matmods). Returns `true` if the placement succeeds or `false` otherwise.

> **`allowFreePlacement` argument:** Client-side use of `allowFreePlacement` currently requires _both_ xClient _and_ xServer, or only xClient if you're in single-player. Server-side use of `allowDisconnected` only requires xServer.

> **OpenStarbound tile replacement:** xStarbound does _not_ support OpenStarbound's or Asterbound's tile replacement feature (either way around) due to incompatible netcode. Despite that, OpenStarbound/Asterbound clients on an xStarbound-hosted world with `"bypassBuildChecks"` enabled in its properties can still use OpenStarbound/Asterbound's tile replacement feature _almost_ as advertised (since OpenStarbound and Asterbound use vanilla-compatible netcode on xStarbound servers). The «almost» is because the replaced tiles currently aren't dropped as items by xServer.

> **`layerName` argument:** On xStarbound, Asterbound and OpenStarbound, the `layerName` may optionally include any one of the following collision modifiers (e.g. `"foreground+none"`, `"background+block"`):
>
> - `+none`: The tile is placed with no collision. Entities can move through the tile regardless of whether collision is active in their movement controllers, and objects can normally be placed in front of or behind the tile, depending on its layer. However, entities with active collision cannot stand on the tile, nor can objects be anchored to it.
> - `+platform`: The tile is placed with platform collision. Entities can move through the tile regardless of whether collision is active in their movement controllers, but objects cannot normally be placed in front of or behind the tile. Entities with active collision can stand on the tile and objects can be anchored to it, provided there is enough space around the tile.
> - `+block`: The tile is placed with block collision. Entities cannot move through the tile unless collision is disabled in their movement controllers, nor can objects normally be placed in front or behind the tile. Entities with active collision can stand on the tile and objects can be anchored to it, provided there is enough space around the tile.
>
> Collision modifiers affect only foreground tiles; background tiles always have no collision. To see what kind of tile collision a given foreground tile has, enable `/debug` and `/boxes`. If no collision modifier is specified, the default configured collision for the material type is used when placing foreground tiles; this is normally platform collision for platforms and block collision for other tiles.
>
> Collision modifiers are currently supported on xServer, Asterbound and OpenStarbound servers.

> **Tip:** Use [xWEdit](https://github.com/FezzedOne/xWEdit) if you want WEdit support for all of xStarbound's added features in `placeMaterial`.

---

#### `bool` world.placeMod(`Vec2I` position, `String` layerName, `String` modName, [`int` hueShift], [`bool` allowOverlap])

Attempts to place the specified material mod in the specified position and layer. If `allowOverlap` is `true` the mod can be placed in a space occupied by mobile entities. Otherwise, any such placement attempts will fail. Returns `true` if the placement succeeds and `false` otherwise.

---

#### `List<EntityId>` world.entityQuery(`Vec2F` position, `Variant<Vec2F, float` positionOrRadius, [`LuaTable` options])

Queries for entities in a specified area of the world and returns a list of their entity IDs. Area can be specified either as the `Vec2F` lower left and upper right positions of a rectangle, or as the `Vec2F` center and `float` radius of a circular area. The following additional parameters can be specified in the `options` table; the «[Legacy / non-xStarbound]» variants apply for xStarbound with `"legacySmuggling"` enabled and on non-xStarbound clients and servers regardless.

- **withoutEntityId** - Specifies an `EntityId` that will be excluded from the returned results
- **includedTypes** - Specifies a list of one or more `String` entity types that the query will return. The valid entity type names are:
  - `"plant"`
  - `"object"`
  - `"vehicle"`
  - `"itemDrop"`
  - `"plantDrop"`
  - `"projectile"`
  - `"stagehand"`
  - `"monster"`
  - `"npc"`
  - `"player"`

  In addition to standard entity type names, this list can include `"mobile"` for all mobile entity types or `"creature"` for players, monsters and NPCs.

- **boundMode** - Specifies the bounding mode for determining whether entities fall within the query area. Valid options are `"position"`, `"collisionarea"` and `"metaboundbox"`. Defaults to `"collisionarea"` if unspecified.
- **order** - A `String` used to specify how the results will be ordered. If this is set to `"nearest"` the entities will be sorted by ascending distance from the first positional argument. If this is set to `"random"` the list of results will be shuffled. If not specified, the list of entities will be in an undefined order.
- **callScript** - Specifies a `String` name of a function that should be called in the script context of all scripted entities matching the query. Accepts Lua dot notation. Does not do anything for entities not mastered by the client or server that is executing the query.
- **callScriptArgs** - Specifies a list of `Json`-convertible arguments that will be passed to the function called by `callScript`. An error is thrown if any passed argument isn't JSON-convertible.
- **callScriptArgs [Legacy / Non-xStarbound]** - Same as above, but the argument are arbitrary `LuaValue`s.
- **callScriptResult** - Specifies a `Json`-convertible value that the function called by `callScript` must return; entities whose script calls do not return this value will be excluded from the results. Defaults to `true`. `null` or `json.null` may be passed if you want to make sure the called function returns a `nil` or nothing. An error is thrown if the returned or expected value isn't JSON-convertible.
- **callScriptResult** - Same as above, but the expected result is an arbitrary `LuaValue`. In this case on xStarbound, the `null` / `json.null` passing trick checks for a literal `null` / `json.null`, not `nil`.

> **Warning:** When `"legacySmuggling"` is enabled on xStarbound v4.5+, any Lua binding references shared through `callScriptArgs` or `callScriptResult` will throw a Lua reference error upon invocation if they're overleased; check your log for this error. **On non-xStarbound servers and clients, invoking an overleased binding will cause a crash to desktop or memory corruption!** On such servers and clients, you should avoid passing Lua bindings or anything that can call them. Calling entity bindings after the entity has been removed from the game on a non-xStarbound client or server _will_ almost certainly cause segfaults or memory corruption!

---

#### `List<EntityId>` world.monsterQuery(`Vec2F` position, `Variant<Vec2F, float` positionOrRadius, [`LuaTable` options])

Identical to `world.entityQuery`, but only considers monsters.

---

#### `List<EntityId>` world.npcQuery(`Vec2F` position, `Variant<Vec2F, float` positionOrRadius, [`LuaTable` options])

Identical to `world.entityQuery`, but only considers NPCs.

---

#### `List<EntityId>` world.objectQuery(`Vec2F` position, `Variant<Vec2F, float` positionOrRadius, [`LuaTable` options])

Similar to `world.entityQuery`, but only considers objects. Allows an additional option, **name**, which specifies a `String` object type name and will only return objects of that type.

---

#### `List<EntityId>` world.itemDropQuery(`Vec2F` position, `Variant<Vec2F, float` positionOrRadius, [`LuaTable` options])

Identical to `world.entityQuery`, but only considers item drops.

---

#### `List<EntityId>` world.playerQuery(`Vec2F` position, `Variant<Vec2F, float` positionOrRadius, [`LuaTable` options])

Identical to `world.entityQuery`, but only considers players.

---

#### `List<EntityId>` world.loungeableQuery(`Vec2F` position, `Variant<Vec2F, float` positionOrRadius, [`LuaTable` options])

Similar to world.entityQuery but only considers loungeable entities. Allows an additional option, **orientation**, which specifies the `String` name of a loungeable orientation ("sit", "lay" or "stand") and only returns loungeable entities which use that orientation.

---

#### `List<EntityId>` world.entityLineQuery(`Vec2F` startPosition, `Vec2F` endPosition, [`LuaTable` options])

Similar to world.entityQuery but only returns entities that intersect the line between the specified positions.

---

#### `List<EntityId>` world.objectLineQuery(`Vec2F` startPosition, `Vec2F` endPosition, [`LuaTable` options])

Identical to world.entityLineQuery but only considers objects.

---

#### `List<EntityId>` world.npcLineQuery(`Vec2F` startPosition, `Vec2F` endPosition, [`LuaTable` options])

Identical to world.entityLineQuery but only considers NPCs.

---

#### `List<EntityId>` world.entities([`LuaTable` options])

> **Only available on xStarbound v5.0+ and OpenStarbound.**

Queries all currently loaded entities in the world without requiring spatial bounds, supporting the same `options` table as `world.entityQuery` (`includedTypes`, `withoutEntityId`, `callScript`, `callScriptArgs`, `callScriptResult`, `boundMode`, `order`).

---

#### `EntityId` world.objectAt(`Vec2I` tilePosition)

Returns the entity ID of any object occupying the specified tile position, or `nil` if the position is not occupied by an object.

---

#### `bool` world.entityExists(`EntityId` entityId)

Returns `true` if an entity with the specified ID exists in the world, or `false` otherwise.

---

#### `Maybe<Entity>` world.entity(`EntityId` entityId)

> **Available only on xStarbound v4.7+, OpenStarbound v0.1.15+ and oSBM.**

Returns an `Entity` userdata for the specified entity, or `nil` if the entity with the specified ID does not exist in the world. Holding the returned `Entity` userdata value also holds the entity internally as long as any reference to the value is held. See _`Entity` userdata_ below for all the `Entity` userdata methods.

---

#### `Maybe<bool>` world.entityMaster(`EntityId` entityId)

> **Available only on xStarbound v3.5.2.3+.**

Returns `true` if the entity with the specified ID is locally mastered (controlled by the client or server that is invoking this callback, and therefore targetable with `world.callScriptedEntity`), `false` if the entity is not locally mastered, or `nil` if the entity doesn't exist or isn't scriptable.

---

#### `DamageTeam` world.entityDamageTeam(`EntityId` entityId)

Returns the current damage team (team type and team number) of the specified entity, or `nil` if the entity doesn't exist.

---

#### `bool` world.entityCanDamage(`EntityId` sourceId, `EntityId` targetId)

Returns `true` if the specified source entity can damage the specified target entity using their current damage teams and `false` otherwise.

---

#### `bool` world.entityAggressive(`EntityId` entity)

Returns `true` if the specified entity is an aggressive monster or NPC, or `false` otherwise.

---

#### `Maybe<String>` world.entityType(`EntityId` entityId)

Returns the entity type name of the specified entity, or `nil` if the entity doesn't exist. The valid entity type names are:

- `"plant"`
- `"object"`
- `"vehicle"`
- `"itemDrop"`
- `"plantDrop"`
- `"projectile"`
- `"stagehand"`
- `"monster"`
- `"npc"`
- `"player"`

---

#### `Maybe<Vec2F>` world.entityPosition(`EntityId` entityId)

Returns the current world position of the specified entity, or `nil` if the entity doesn't exist.

---

#### `Maybe<Vec2F>` world.entityMouthPosition(`EntityId` entityId)

Returns the current world mouth position of the specified player, monster, NPC or object, or `nil` if the entity doesn't exist or isn't a valid type.

---

#### `Maybe<Vec2F>` world.entityVelocity(`EntityId` entityId)

Returns the current velocity of the entity if it is a vehicle, monster, NPC or player and `nil` otherwise.

---

#### `Maybe<RectF>` world.entityMetaBoundBox(`EntityId` entityId)

Returns the meta bound box of the specified entity, if any. This bound box is used by the game as the bound box for entity interactions and chunkloading. In regards to entity interactions, a middle-click or **Interact** bind press within an entity's meta bound box, provided it is within the player's interaction range and the entity is marked as interactive (_or_ provided that `/admin` or overreach mode is enabled), will trigger an interaction with the entity, notwithstanding other conflicting meta bound boxes partially or completely inside the returned one.

---

#### `Maybe<unsigned>` world.entityCurrency(`EntityId` entityId, `String` currencyType)

Returns the specified player entity's stock of the specified currency type, or `nil` if the entity is not a player.

---

#### `Maybe<unsigned>` world.entityHasCountOfItem(`EntityId` entityId, `Json` itemDescriptor, [`bool` exactMatch])

Returns the total count (sum of the stack counts of all matching items) of the specified item in the specified player's inventory, `0` if no matching items (or stacks) are found, or `nil` if the entity is not a player. If `exactMatch` is `true`, both the item name and parameters in the specified descriptor must match a given item stack in order for that stack to be counted; if `false`, only the item name needs to match for a given item stack to be counted, and any parameters are permissible.

> **Note:** If the specified player has any inventory slots or bags that aren't networked, any matching items in these «hidden» slots will _not_ be counted.

---

#### `Maybe<Vec2F>` world.entityHealth(`EntityId` entityId)

Returns a `Vec2F` containing the specified entity's current and maximum health, as the first and second elements, respectively, if the entity is a player, monster or NPC, or `nil` otherwise.

---

#### `Maybe<String>` world.entitySpecies(`EntityId` entityId)

Returns the name of the specified entity's species if it is a player or NPC, or `nil` otherwise.

---

#### `Maybe<String>` world.entityGender(`EntityId` entityId)

Returns the name of the specified entity's gender if it is a player or NPC, or `nil` otherwise.

---

#### `Maybe<String>` world.entityName(`EntityId` entityId)

Returns a `String` name of the specified entity. This callback has different behaviour for different entity types. For players, monsters and NPCs, this will be the configured name of the specific entity. For objects, vehicles or stagehands, this will be the name of the object, vehicle or stagehand type. For item drops, this will be the name of the contained item. Returns `nil` if the specified entity is a plant or plant drop.

---

#### `Maybe<String>` world.entityTypeName(`EntityId` entityId)

Similar to `world.entityName` but returns the names of configured types for NPCs and monsters. Returns `nil` if the specified entity is a player, plant, plant drop or stagehand.

---

#### `Maybe<String>` world.entityDescription(`EntityId` entityId, [`String` species])

Returns the configured description for the specified inspectable entity (i.e., a player, object or plant). Will return a species-specific description if a species name is specified, or a generic description otherwise. If the specified entity is non-inspectable, a generic description is returned. Note that player descriptions are never species-specific.

---

#### `Maybe<JsonArray>` world.entityPortrait(`EntityId` entityId, `String` portraitMode)

Generates a portrait of the specified entity in the specified portrait mode and returns a list of drawables, or `nil` if the entity is not a portrait entity (i.e., a monster, NPC or player). `portraitMode` only affects portraits of players and NPCs; for monsters, a full portrait is always returned. The available modes are as follows:

- `"head"`: Just the entity's head and a sliver of the entity's upper body. `?crop` directives will be added to the portrait drawables.
- `"bust"`: The entity's head and the upper part of the entity's body. `?crop` directives will be added to the portrait drawables.
- `"full"`: The entity's full body.
- `"fullneutral"`: The entity's full body, posed «neutrally» in the species' first configured personality (normally `idle.1`).
- `"fullnude"`: The entity's full body, without any armour or clothing. Note that any «clothing» in the form of modified humanoid directives is still rendered.
- `"fullneutralnude"`: The entity's full body, posed «neutrally» _and_ without clothing (as above).

> **Note:** On xStarbound, OpenStarbound and oSBM, a portrait of an NPC or player wearing items with `"flipDirectives"` will show those items with their `"flipDirectives"` applied if the NPC or player is facing left when this function is invoked.

---

#### `Maybe<String>` world.entityHandItem(`EntityId` entityId, `String` handName)

Returns the name of the item held in the specified hand of the specified player or NPC, or `nil` if the entity is not holding an item or is not a player or NPC. Hand name should be specified as `"primary"` (left hand; two-handed items also go here) or `"alt"` (right hand).

---

#### `Maybe<Vec2F>` world.entityAimPosition(`EntityId` entityId)

**Only available on xStarbound, Asterbound and OpenStarbound.**

Returns the current aim position of this entity, or `nil` if the entity is not a player or NPC.

---

#### `Maybe<ItemDescriptor>` world.entityHandItemDescriptor(`EntityId` entityId, `String` handName)

Similar to `world.entityHandItem`, but returns the full descriptor of the item rather than the name.

---

#### `Maybe<Json>` world.entitySong(`EntityId` entityId)

> **Only available on xStarbound v4.5.3+, but can access JSON data broadcast by OpenStarbound or oSBM clients.**

If the entity is a player playing a song, returns the notes of the song currently being played, in the following format:

```lua
jobject{
    abc = "<ABC notation>"
}
```

... or `nil` if no song is currently being played by the player or the entity is not a player. The song data may contain other arbitrary JSON data, which can potentially be useful as data storage for script mods. The only required key is `"abc"`, whose value must be a string constituting a (hopefully valid) ABC song.

---

#### `Maybe<ItemDescriptor>` world.itemDropItem(`EntityId` entityId)

Returns the item descriptor of an item drop's contents, or `nil` if the specified entity is not an item drop.

---

#### `Maybe<List<MaterialId>>` world.biomeBlocksAt(`Vec2I` position)

Returns the list of biome specific blocks that can place in the biome at the specified position.

---

#### `Maybe<String>` world.entityUniqueId(`EntityId` entityId)

Returns the unique ID of the specified entity, or `nil` if the entity does not have a unique ID. Will return a vanity UUID if the entity uses such.

---

#### `Json` world.getNpcScriptParameter(`EntityId` entityId, `String` parameterName, [`Json` defaultValue])

Returns the value of the specified NPC's variant script config parameter, or defaultValue or `nil` if the parameter is not set or the entity is not an NPC.

---

#### `Json` world.getObjectParameter(`EntityId` entityId, `String` parameterName, [`Json` defaultValue])

Returns the value of the specified object's config parameter, or defaultValue or `nil` if the parameter is not set or the entity is not an object.

---

#### `List<Vec2I>` world.objectSpaces(`EntityId` entityId)

Returns a list of tile positions that the specified object occupies, or `nil` if the entity is not an object.

---

#### `Maybe<int>` world.objectDirection(`EntityId` entityId)

> **This callback is available only on xStarbound.**

Returns the facing direction of the specified object — `-1` if facing left, `1` if facing right — or `nil` if the entity is not an object.

---

#### `Maybe<int>` world.farmableStage(`EntityId` entityId)

Returns the current growth stage of the specified farmable object, or `nil` if the entity is not a farmable object.

---

#### `Maybe<int>` world.containerSize(`EntityId` entityId)

Returns the total capacity of the specified container, or `nil` if the entity is not a container.

---

#### `bool` world.containerClose(`EntityId` entityId)

Visually closes the specified container. Returns `true` if the entity is a container and `false` otherwise.

---

#### `bool` world.containerOpen(`EntityId` entityId)

Visually opens the specified container. Returns `true` if the entity is a container and `false` otherwise.

---

#### `Maybe<JsonArray>` world.containerItems(`EntityId` entityId)

Returns a list of pairs of item descriptors (or `nil`s for empty slots) and container positions of all items in the specified container, or `nil` if the entity is not a container.

---

#### `Maybe<ItemDescriptor>` world.containerItemAt(`EntityId` entityId, `unsigned` offset)

Returns an item descriptor of the item at the specified slot in the specified container, or `nil` if the entity is not a container, the offset is out of range or there no item in that slot.

---

#### `Maybe<bool>` world.containerConsume(`EntityId` entityId, `ItemDescriptor` item)

Attempts to consume items from the specified container that match the specified item descriptor and returns `true` if successful, `false` if unsuccessful, or `nil` if the entity is not a container. Only succeeds if the full count of the specified item can be consumed.

---

#### `Maybe<bool>` world.containerConsumeAt(`EntityId` entityId, `unsigned` offset, `unsigned` count)

Similar to `world.containerConsume`, but only considers the specified slot within the container.

---

#### `Maybe<unsigned>` world.containerAvailable(`EntityId` entityId, `ItemDescriptor` item)

Returns the total count (sum of all stack counts) of the specified item that is currently available to consume in the specified container, `0` if no matching items are found, or `nil` if the entity is not a container. Both the item name and parameters must match in order for a given item stack to be counted.

If the specified descriptor's count is not 0 or 1, the returned total stack count is divided by the count size specified in the descriptor and then rounded down. This allows querying how many "full stacks of X" of a given item are present in the container.

> **Note:** Specifying a count of 0 causes an immediate crash on retail Starbound due to the lack of a division-by-zero check.

---

#### `Maybe<JsonArray>` world.containerTakeAll(`EntityId` entityId)

Similar to `world.containerItems` but also consumes all items in the container.

---

#### `Maybe<ItemDescriptor>` world.containerTakeAt(`EntityId` entityId, `unsigned` offset)

Similar to `world.containerItemAt`, but consumes all items in the specified slot of the container.

---

#### `Maybe<ItemDescriptor>` world.containerTakeNumItemsAt(`EntityId` entityId, `unsigned` offset, `unsigned` count)

Similar to `world.containerTakeAt`, but consumes up to (but not necessarily equal to) the specified count of items from the specified slot of the container and returns only the items consumed.

---

#### `Maybe<unsigned>` world.containerItemsCanFit(`EntityId` entityId, `ItemDescriptor` item)

Returns the number of times the specified item can fit in the specified container, or `nil` if the entity is not a container.

---

#### `Json` world.containerItemsFitWhere(`EntityId` entityId, `ItemDescriptor` items)

Returns a `JsonObject` containing a list of `"slots"` where the specified item would fit and the count of `"leftover"` items that would remain after attempting to add the items. Returns `nil` if the entity is not a container.

---

#### `Maybe<ItemDescriptor>` world.containerAddItems(`EntityId` entityId, `ItemDescriptor` items)

Adds the specified items to the specified container. Returns the leftover items after filling the container, `nil` if none are left over, or all items if the entity is not a container.

---

#### `Maybe<ItemDescriptor>` world.containerStackItems(`EntityId` entityId, `ItemDescriptor` items)

Similar to `world.containerAddItems` but will only combine items with existing stacks and will not fill empty slots.

---

#### `Maybe<ItemDescriptor>` world.containerPutItemsAt(`EntityId` entityId, `ItemDescriptor` items, `unsigned` offset)

Similar to `world.containerAddItems` but only considers the specified slot in the container.

---

#### `Maybe<ItemDescriptor>` world.containerItemApply(`EntityId` entityId, `ItemDescriptor` items, `unsigned` offset)

Attempts to combine the specified items with the current contents (if any) of the specified container slot and returns any items unable to be placed into the slot.

---

#### `Maybe<ItemDescriptor>` world.containerSwapItemsNoCombine(`EntityId` entityId, `ItemDescriptor` items, `unsigned` offset)

Places the specified items into the specified container slot and returns the previous contents of the slot if successful, or the original items if unsuccessful.

---

#### `ItemDescriptor` world.containerSwapItems(`EntityId` entityId, `ItemDescriptor` items, `unsigned` offset)

A combination of `world.containerItemApply` and `world.containerSwapItemsNoCombine` that attempts to combine items before swapping and returns the leftovers if stacking was successful or the previous contents of the container slot if the items did not stack.

---

#### `Json` world.callScriptedEntity(`EntityId` entityId, `String` functionName, [`Json...` args])

#### [Legacy / Non-xStarbound] `LuaValue` world.callScriptedEntity(`EntityId` entityId, `String` functionName, [`LuaValue...` args])

Attempts to call the specified function (or callback) name in the context of the specified scripted entity with any specified arguments and returns the result of that call. This binding is synchronous and thus can only be used on local master entities, i.e. scripts run on the server may only call scripted entities (on the same world) that are also server-side mastered, and scripts run on the client may only call scripted entities that are client-side mastered on that client.

On xStarbound with `"legacySmuggling"` disabled, all arguments must be valid JSON, and an error will be thrown after the script call if the returned result isn't convertible to valid JSON.

For more featureful entity messaging, use `world.sendEntityMessage`. To call a world script context, use `world.callScriptContext` server-side or set up an appropriate message handler in a server-side script and send an entity message that invokes it client-side.

> **Note:** On xStarbound v3.5.2.3+, this callback will return `nil` (and log a warning before v4.0.0) if the entity is not locally mastered or doesn't exist. On other servers and clients, an error will be thrown instead.

> **Warning:** When `"legacySmuggling"` is enabled on xStarbound v4.5+, any Lua binding references shared through this callback's `args` parameter will throw a Lua reference error upon invocation if they're overleased; check your log for this error. **On non-xStarbound servers and clients, invoking an overleased binding will cause a crash to desktop or memory corruption!** On such servers and clients, you should avoid passing Lua bindings or anything that can call them. Calling entity bindings after the entity has been removed from the game on a non-xStarbound client or server _will_ almost certainly cause segfaults or memory corruption!

---

#### `RpcPromise<Json>` world.sendEntityMessage(`Variant<EntityId, String>` entityId, `String` messageType, [`Json...` args])

Sends an asynchronous message to an entity with the specified entity ID or unique ID with the specified message type and arguments and returns an `RpcPromise` which can be used to receive the result of the message when available. See the message table for information on entity message handling. This function **should not be called in any entity's `init` function**, as the sending entity will not have been fully loaded, possibly causing the message to get lost in transit.

On xServer, sending a message to the unique ID `"server"` sends that message to world server script contexts running on the world the messaging entity is located on. There is no special client requirement to send `"server"` messages on xServer — it will work just fine when sending from retail and OpenStarbound clients.

See `message.md` for information on message handlers and `RpcPromise` objects.

---

#### `RpcPromise<Vec2F>` world.findUniqueEntity(`String` uniqueId)

Attempts to find an entity on the server by unique ID and returns an `RpcPromise` that can be used to get the position of that entity if successful.

See `message.md` for information on `RpcPromise` objects.

---

#### `bool` world.loungeableOccupied(`EntityId` entityId, `Maybe<int>` anchorIndex)

> _The `anchorIndex` parameter is only available on xStarbound v1.4.5.1+ and OpenStarbound v0.1.8+. On stock Starbound, an anchor index of 0 is always assumed._

Checks whether the specified anchor on the specified loungeable entity is currently occupied and returns `true` if it is occupied, `false` if it is unoccupied, or `nil` if it is not a loungeable entity or the anchor doesn't exist. Indexes start at `0`, not `1`.

---

#### `Maybe<List<EntityId>>` world.loungingEntities(`EntityId` entityId, `Maybe<int>` anchorIndex)

> **This callback is only available on xStarbound v1.4.5.1+ and OpenStarbound v0.1.8+.**

Returns a list of entities lounging in the specified anchor on the specified loungeable entity, or `nil` if it is not a loungeable entity or the anchor doesn't exist. Indexes start at `0`, not `1`.

---

#### `Maybe<int>` world.loungeableAnchorCount(`EntityId` entityId)

> **This callback is only available on xStarbound v1.4.5.1+ and OpenStarbound v0.1.8+.**

Returns the number of anchors on the specified loungeable entity, or `nil` if it is not a loungeable entity.

---

#### `bool` world.isMonster(`EntityId` entityId, [`bool` aggressive])

Returns `true` if the specified entity exists and is a monster and `false` otherwise. If aggressive is specified, will return `false` unless the monster's aggressive state matches the specified value.

---

#### `String` world.monsterType(`EntityId` entityId)

Returns the monster type of the specified monster, or `nil` if the entity is not a monster.

---

#### `bool` world.isNpc(`EntityId` entityId, [`int` damageTeam])

Returns `true` if the specified entity exists and is an NPC and `false` otherwise. If damageTeam is specified, will return `false` unless the NPC's damage team number matches the specified value.

---

#### `bool` world.isEntityInteractive(`EntityId` entityId)

Returns `true` if an entity with the specified ID is player interactive and `false` otherwise.

---

#### `String` world.npcType(`EntityId` entityId)

Returns the NPC type of the specified NPC, or `nil` if the entity is not an NPC.

---

#### `String` world.stagehandType(`EntityId` entityId)

Returns the stagehand type of the specified stagehand, or `nil` if the entity is not a stagehand.

---

#### `void` world.debugPoint(`Vec2F` position, `Color` color)

Displays a point visible in debug mode at the specified world position.

---

#### `void` world.debugLine(`Vec2F` startPosition, `Vec2F` endPosition, `Color` color)

Displayes a line visible in debug mode between the specified world positions.

---

#### `void` world.debugPoly(`PolyF` poly, `Color` color)

Displays a polygon consisting of the specified points that is visible in debug mode.

---

#### `void` world.debugText(`String` formatString, [`LuaValue` formatValues ...], `Vec2F` position, `Color` color)

Displays text visible in debug mode at the specified position using the specified format string and optional formatted values.

---

#### `void` world.wire(`Vec21` outputPosition, `size_t` outputIndex, `Vec2I` inputPosition, `size_t` inputIndex)

#### `void` world.addWire(`Vec21` outputPosition, `size_t` outputIndex, `Vec2I` inputPosition, `size_t` inputIndex)

> **`world.wire` is available only on xStarbound v4.1.1+ and OpenStarbound v0.1.15+. `world.addWire` is available only on xServer v4.1.1+.**

Attempts to add a wire connection from the specified output node index of any output object(s) occupying the specified output position to the specified input node index of any input object(s) occupying the specified input position. Does nothing if there are no wireable input or output objects at the given positions, and skips wiring any object if specified node index does not exist for that object.

> **Note:** On OpenStarbound, `world.wire` throws an error on any attempt to wire a nonexistent node on an object. If invoked client-side, this can throw a server-side exception that kicks you and everyone else off the world on non-xServer servers, so be careful!

This callback and its corollaries `world.removeWire` (server-side only, see below) and `world.disconnectWires` (client-side only, see below) are particularly useful to creators of build- or dungeon-related mods.

---

## Server-side bindings

The following `world` bindings are available only in server-side scripts.

---

#### `String` world.id()

> **Available only on xServer v4.0+.**

Returns the world's ID, a unique identifier for each world. No idea why this doesn't exist in vanilla Starbound.

#### `Json` world.metadata()

#### `Json` world.metadataPath(`String` jsonPath)

> **Available only on xServer v3.5.1+. `world.metadataPath` is only available on xServer v4.0+. More limited functionality is available via `world.template` (which returns the data under the `"worldTemplate"` object shown below) on Asterbound and OpenStarbound. World size changes are currently only fully supported on xServer.**

Returns the metadata for this world.

`world.metadataPath` returns any existing metadata value at the given JSON path, or `nil` if no such value exists. See _JSON paths_ in `root.md` for more information on JSON paths.

#### `void` world.setMetadata(`Json` newMetadata)

#### `void` world.setMetadataPath(`String` jsonPath, `Json` value)

> **Available only on xServer v3.5.1+. `world.setMetadataPath` is only available on xServer v4.0+. More limited functionality is available via `world.setTemplate` (which modifies the data under the `"worldTemplate"` object shown below) on Asterbound and OpenStarbound. World size changes are currently only fully supported on xServer.**

Merges the given world metadata with the world's existing metadata using a JSON merge. For this callback, explicit `null`s (see `$docs/lua/lua.md`) will override existing non-`null` object values. Most modifications take effect immediately; however, certain modifications to the `"worldTemplate"` and `"centralStructure"` (particularly changes to the world's size) will not take effect until the world is fully unloaded and reloaded.

If `world.setMetadataPath` is used, instead of doing a JSON merge, the existing metadata value at the given JSON path in the metadata, if it exists, is set to the specified JSON value. See _JSON paths_ in `root.md` for more information on JSON paths.

Here's an abridged sample metadata «descriptor» showing the more important and/or interesting bits:

```json
{
  "spawningEnabled": true, // Whether monster/NPC spawning is enabled.
  "centralStructure": {
    // Used on dungeon worlds.
    "config": null,
    "backgroundBlocks": [],
    "region": [0, 0, 0, 0],
    "flaggedBlocks": {},
    "foregroundBlocks": [],
    "foregroundOverlays": [],
    "anchorPosition": [0, 0],
    "backgroundOverlays": [],
    "objects": []
  },
  "adjustPlayerStart": true,
  "protectedDungeonIds": [1, 65524],
  "playerStart": [64, 685],
  "dungeonIdBreathable": [],
  "respawnInWorld": false, // Whether players respawn in the world.
  "worldTemplate": {
    // This is the big one.
    "size": [3000, 2000], // The world's size.
    "seed": 5421766494617969501, // The world generation seed.
    "celestialParameters": {
      // Stuff used for the navigation screen and the orbital background on
      // shipworlds orbiting this world.
      /* ... */
    },
    "skyParameters": {
      "skyColoring": {
        "dayColors": [
          [115, 224, 255],
          [255, 255, 255]
        ],
        "mainColor": [255, 255, 255],
        "morningLightColor": [140, 71, 0],
        "eveningColors": [
          [125, 17, 158],
          [210, 52, 50]
        ],
        "morningColors": [
          [242, 120, 0],
          [255, 230, 176]
        ],
        "nightLightColor": [40, 20, 60],
        "nightColors": [
          [24, 38, 53, 80],
          [58, 42, 70, 160]
        ],
        "dayLightColor": [200, 200, 200],
        "eveningLightColor": [160, 120, 180]
      },
      "ambientLightLevel": null, // May be a `Vec3B` colour.
      "surfaceLevel": 1100,
      // The height where the world's underground backgrounds transition to and from the sky.
      "horizonImages": [
        /* ... */
      ], // The images used for this world when a ship is orbiting it.
      // The images used for displaying this world's moons
      // and/or parent planet in the sky.
      "satellites": [
        /* ... */
      ]
      /* ... */
    },
    "worldParameters": {
      "worldSize": [3000, 2000], // Redundant world size parameter.
      // This world's tech overrides. Used in the tech challenge instance worlds.
      // Either null or an array of named techs to force on players. If it's an empty array,
      // all player techs are disabled.
      "overrideTech": null,
      // All sorts of world parameters.
      "airless": false, // Whether the world is breathable.
      "gravity": 80, // The world's gravity level.
      "beamUpRule": "Surface", // Any one of "Nowhere", "Surface", "Anywhere" or "AnywhereWithWarning".
      "dayLength": 766.78564453125, // The length of the planet's day in seconds.
      "weatherPool": [
        // The world's pool of possible weather types.
        {
          "weight": 0.05,
          "item": "rain"
        },
        {
          "weight": 0.025,
          "item": "storm"
        },
        {
          "weight": 0.0125,
          "item": "glowingrain"
        },
        {
          "weight": 0.0625,
          "item": "drizzle"
        },
        {
          "weight": 0.85,
          "item": "clear"
        }
      ]
      /* ... */
    },
    "regionData": {
      // Tons of tidbits for world biome regions. The most important values are these:
      "worldSize": [3000, 2000], // Redundant world size parameter.
      "biomes": [
        // Each biome has its own parallax.
        {
          "parallax": {
            "parallaxTreeVariant": null,
            "seed": 2303973848620045286,
            "hueShift": 0,
            "imageDirectory": "/parallax/images/",
            "layers": [
              {
                "verticalOrigin": 50,
                "parallaxOffset": [143, 0],
                "unlit": false,
                // Can be "nightVisible", "dayVisible", "nightCloudVisible" or "dayCloudVisible".
                // Other correlations can be added in `$assets/parallax/timeOfDayCorrelation.functions`.
                // An empty string means this parallax layer is always visible.
                "timeOfDayCorrelation": "",
                "parallaxValue": [1.2000000476837158, 1.2000000476837158],
                "zLevel": 2.4000000953674316,
                "textures": ["/parallax/images/tile/magmarock/base/1.png"],
                "speed": 0,
                "tileLimitTop": null,
                "repeat": [1, 1],
                "tileLimitBottom": null,
                "fadePercent": 0,
                "speedY": 0,
                "lightMapped": true,
                "directives": ""
              }
            ],
            "verticalOrigin": 50
          },
          "ambientNoises": {
            // Ambient background noises.
            "day": {
              "tracks": ["/sfx/environmental/magma_underground.ogg"]
            },
            "night": {
              "tracks": ["/sfx/environmental/magma_underground.ogg"]
            }
          },
          "musicTrack": {
            // Background music tracks.
            "day": {
              "tracks": [
                "/music/epsilon-indi.ogg"
                /* ... */
              ]
            },
            "night": {
              "tracks": [
                "/music/jupiter.ogg"
                /* ... */
              ]
            }
          }
          /* ... */
        },
        {
          "parallax": {
            /* ... */
          },
          "ambientNoises": {
            /* ... */
          },
          "musicTrack": {
            /* ... */
          }
          /* ... */
        },
        {
          "parallax": null, // A null parallax is basically no parallax.
          "ambientNoises": null, // Null means no ambient noises.
          "musicTrack": null // Null means no music tracks play.
          /* ... */
        }
        /* ... */
      ]
      /* ... */
    }
  },
  "worldProperties": {
    /*... */
  }, // World properties set by scripts.
  "dungeonIdGravity": [
    // An array of dungeon ID / gravity level combinations.
    // Use this to set a different gravity level for certain dungeon IDs.
    [65524, 0],
    [65525, 0]
  ]
}
```

> **Caution:** xServer will try to recover worlds if invalid values are specified, but even so, invalid values in the `"worldTemplate"` and `"centralStructure"` objects _may render the world file unloadable_! It's recommended to back up any important worlds before playing around with their metadata.

> **Note:** Changing the `"worldTemplate"` → `"size"` value in a way that «truncates» parts of the existing world will retain the truncated chunks — they'll just be invisible. Although no data is technically lost, if the world file you're modifying is at all important to you, it is _highly recommended to back up the world before making any world size changes_.

> **WARNING: Very small world widths — below about 1000 tiles — _CAN_ crash and softlock non-xClient/Asterbound clients on that world! Be careful with small world sizes if non-xClient/Asterbound clients are going to be allowed on the world!**

#### `Json` world.callScriptContext(`String` contextName, `String` functionName, [`Json...` args])

#### [Legacy / Non-xStarbound] `LuaValue` world.callScriptContext(`String` contextName, `String` functionName, [`LuaValue...` args])

> **Available only on xStarbound, Asterbound and OpenStarbound.**

Attempts to call the specified function (or callback) name in the specified world script context (on the same world as the context or entity calling this binding) with any specified arguments and returns the result of that call.

On xStarbound with `"legacySmuggling"` disabled, all arguments must be valid JSON, and an error will be thrown after the script call if the returned result isn't convertible to valid JSON.

To message _other_ worlds, use `universe.sendWorldMessage` in a world context script (see `universeserver.md`). If you need to message another world from a server-side entity, use `world.callScriptContext` to "pass through" to a `universe.sendWorldMessage` call. Both client- and server-side entities may also use `world.sendEntityMessage` for "passthrough".

> **Warning:** When `"legacySmuggling"` is enabled on xStarbound v4.5+, any Lua binding references shared through this callback's `args` parameter or return value will throw a Lua reference error upon invocation if they're overleased; check your log for this error. **On non-xStarbound servers and clients, invoking an overleased binding will cause a crash to desktop or memory corruption!** On such servers and clients, you should avoid passing Lua bindings or anything that can call them. Calling entity bindings after the entity has been removed from the game on a non-xStarbound client or server _will_ almost certainly cause segfaults or memory corruption!

---

#### `Json` world.callCommandScript(`String` functionName, `Json...` args)

> **Available only on xStarbound.**

Attempts to call the specified function (or callback) name in the command processor / universe server script context with any specified arguments and returns the result of that call.

All arguments must be valid JSON, and an error will be thrown after the script call if the returned result isn't convertible to valid JSON.

To message other worlds rather than the universe server, use `universe.sendWorldMessage` in a world context script (see `universeserver.md`). If you need to message another world from a server-side entity, use `world.callScriptContext` to "pass through" to a `universe.sendWorldMessage` call. Both client- and server-side entities may also use `world.sendEntityMessage` for "passthrough".

---

#### `bool` world.breakObject(`EntityId` entityId, `bool` smash)

Breaks the specified object and returns `true` if successful and `false` otherwise. If smash is `true` the object will not (by default) drop any items.

---

#### `bool` world.isVisibleToPlayer(`RectF` region)

Returns `true` if any part of the specified region overlaps any player's screen area and `false` otherwise.

---

#### `bool` world.loadRegion(`RectF` region)

Attempts to load all sectors overlapping the specified region and returns `true` if all sectors are fully loaded and `false` otherwise.

---

#### `bool` world.regionActive(`RectF` region)

Returns `true` if all sectors overlapping the specified region are fully loaded and `false` otherwise.

---

#### `void` world.setTileProtection(`DungeonId` dungeonId, `bool` protected)

Enables or disables tile protection for the specified dungeon ID.

---

#### `DungeonId` world.dungeonId(`Vec2F` position)

Returns the dungeon ID at the specified world position.

---

#### `DungeonId` world.setDungeonId(`RectI` tileArea, `DungeonId` dungeonId)

Sets the dungeon ID of all tiles within the specified area.

---

#### `Maybe<bool>` world.hasBuildPermission(`ClientId` clientId, [`String` containerOrDespawnPermission])

Returns `true` if the specified connected client is allowed to place or remove tiles, tile mods or objects, or spawn server-side entities other than item drops on this world, or `false` if the client is not allowed to do so or is not currently present on the world.

If the optional `containerOrDespawnPermission` argument is `"open"`, this callback returns `true` if the specified client is allowed to open containers to see their contents; if `containerOrDespawnPermission` is `"modify"`, this callback returns `true` if the specified client is allowed to modify the contents of containers (and to open them, as `"modify"` implies `"open"`); if `containerOrDespawnPermission` is `"despawn"`, this callback returns `true` if the specified client is allowed to use `EntityDestroy` packets to despawn entities it isn't the master of (i.e., entities controlled by the server or by other clients).

See `$docs/permissions.md` for more on xStarbound v4.0+'s build permission system.

---

#### `RpcPromise<Vec2I>` world.enqueuePlacement(`List<Json>` distributionConfigs, [`DungeonId` id])

Enqueues a biome distribution config for placement through world generation. The returned promise is fulfilled with the position of the placement, once it has been placed.

See `message.md` for information on `RpcPromise` objects.

---

#### `bool` world.isPlayerModified(`RectI` region)

Returns `true` if any tile within the specified region has been modified (placed or broken) by a player and `false` otherwise.

---

#### `LiquidLevel` world.forceDestroyLiquid(`Vec2F` position)

Identical to `world.destroyLiquid`, but ignores tile protection.

**Note:** There is currently no equivalent server-side callback for forcibly destroying tiles. Instead, disable tile protection first, destroy the tiles in question with `world.damageTiles` or `world.damageTileArea`, then re-enable it.

---

#### `EntityId` world.loadUniqueEntity(`String` uniqueId)

Forces (synchronous) loading of the specified unique entity, and returns its non-unique entity ID, or `0` if no such unique entity exists.

---

#### `void` world.setUniqueId(`EntityId` entityId, [`String` uniqueId])

Sets the unique ID of the specified entity to the specified unique ID, or clears it if no unique ID is specified.

---

#### `ItemDescriptor` world.takeItemDrop(`EntityId` targetEntityId, [`EntityId` sourceEntityId])

Takes the specified item drop and returns an `ItemDescriptor` of its contents or `nil` if the operation fails. If a source entity ID is specified, the item drop will briefly animate toward that entity.

---

#### `void` world.setPlayerStart(`Vec2F` position, [`bool` respawnInWorld])

Sets the world's default beam-down point to the specified position. If respawnInWorld is set to `true` then players who die in that world will respawn at the specified start position rather than being returned to their ships.

---

#### `List<EntityId>` world.players()

Returns a list of the entity IDs of all players currently in the world.

---

#### `String` world.fidelity()

Returns the name of the fidelity level at which the world is currently running. See worldserver.config for fidelity configuration.

---

#### `String` world.flyingType()

Returns the current flight status of a ship world.

---

#### `String` world.warpPhase()

Returns the current warp phase of a ship world.

---

#### `void` world.setUniverseFlag(`String` flagName)

Sets the specified universe flag on the current universe.

---

#### `List<String>` world.universeFlags()

Returns a list of all universe flags set on the current universe.

---

#### `bool` world.universeFlagSet(`String` flagName)

Returns `true` if the specified universe flag is set and `false` otherwise.

---

#### `double` world.skyTime()

Returns the current time for the world's sky.

---

#### `void` world.setSkyTime(`double` time)

Sets the current time for the world's sky to the specified value. If `math.huge` is specified, disables the pegging of the world's clock to the universe clock _without_ setting the time; if `-math.huge` is specified, re-enables the clock pegging, which will change the world's sky time to conform with the universe clock on the same tick if there's a mismatch. Clock pegging is automatically (re-)enabled whenever a world is unloaded and reloaded; i.e., it's _not_ saved to the world file automatically, so find a way to save what the world's time should be if you wish to do so.

**Note:** This callback is buggy to the point of uselessness on the stock Starbound server and various other servers — any newly set time would just get reverted on the same world tick. xServer fixes this bug by keeping track of whether the world's clock is actually overridden and assigning special meanings to the infinity values.

---

#### `void` world.setExpiryTime(`float` expiryTime)

> **Available only on xStarbound/xServer and OpenStarbound.**

Sets the amount of time remaining on the world's expiration/unloading timer in seconds. This timer starts ticking down when there are no longer any players on the world. To immediately cause this world to be unloaded while players aren't present, pass a value of `0` to this callback.

If a negative timer value is passed to the callback, the world will never be unloaded, barring a server shutdown, another change to this timer by a script, or a fatal world error.

---

#### `void` world.expiryTime(`float` expiryTime)

> **Available only on xStarbound/xServer v4.3+ and OpenStarbound v0.1.15+.**

Returns the amount of time remaining on the world's expiration/unloading timer, when there are no players on it, in seconds. The timer does not tick and is continually reset back to the last initial value set via `world.setExpiryTime` while any players remain on the world. If a player warps to this world while the world's expiry time is still ticking down to zero, the timer is immediately reset to its last initial value (and the world is obviously kept loaded due to the player's presence).

If a negative timer value is set via `world.setExpiryTime` on this world, this callback returns whatever negative value was set _minus_ the number of seconds since the last player left the world, or just the set negative value if any players are present. In any case, a negative value means the world will never be unloaded, barring a server shutdown, another change to this timer by a script, or a fatal world error.

---

#### `void` world.placeDungeon(`String` dungeonName, `Vec2I` position, [`DungeonId` dungeonId])

Generates the specified dungeon in the world at the specified position, ignoring normal dungeon anchoring rules. If a dungeon ID is specified, it will be assigned to the dungeon.

---

#### `void` world.placeDungeon(`String` dungeonName, `Vec2I` position, [`DungeonId` dungeonId])

Generates the specified dungeon in the world at the specified position. Does not ignore anchoring rules, will fail if the dungeon can't be placed. If a dungeon ID is specified, it will be assigned to the dungeon.

---

#### `void` world.addBiomeRegion(`Vec2I` position, `String` biomeName, `String` subBlockSelector, `int` width)

Adds a biome region to the world, centered on `position`, `width` blocks wide.

---

#### `void` world.expandBiomeRegion(`Vec2I` position, `int` width)

Expands the biome region currently at `position` by `width` blocks.

---

#### `void` world.pregenerateAddBiome(`Vec2I` position, `int` width)

Signals a region for asynchronous generation. The region signaled is the region that needs to be generated to add a biome region of `width` tiles to `position`.

---

#### `void` world.pregenerateExpandBiome(`Vec2I` position, `int` width)

Signals a region for asynchronous generation. The region signaled is the region that needs to be generated to expand the biome at `position` by `width` blocks.

---

#### `void` world.setLayerEnvironmentBiome(`Vec2I` position)

Sets the environment biome for a layer to the biome at `position`.

---

#### `void` world.setPlanetType(`String` planetType, `String`, primaryBiomeName)

Sets the planet type of the current world to `planetType` with primary biome `primaryBiomeName`.

---

#### `void` world.setDungeonGravity(`DungeonId` dungeonId, `Maybe<float>` gravity)

Sets the overriding gravity for the specified dungeon ID, or returns it to the world default if unspecified.

---

#### `void` world.setDungeonBreathable(`DungeonId` dungeonId, `Maybe<bool>` breathable)

Sets the overriding breathability for the specified dungeon ID, or returns it to the world default if unspecified.

---

#### `StringList` world.weatherList()

> **Available only on xServer (and server-side on xClient).**

Lists the possible weather types for this world as configured in its metadata, in the order they are indexed internally.

---

#### `void` world.setWeather(`String` weatherType, [`bool` force])

#### `void` world.setWeather(`size_t` weatherIndex, [`bool` force])

> **Available only on xServer (and server-side on xClient).**

Sets the world's weather to the given type. The weather change takes effect immediately and resets the world's random weather change timer to the maximum configured duration for the specified weather type, so your newly set weather will persist for a while.

If `force` is `true`, the specified weather is «held» permanently on the world until `world.setWeather` or `world.setWeatherIndex` is invoked again or the world is unloaded. This is particularly useful for roleplay hubs!

If an out-of-range index or any string (such as an empty string) that does not correspond to a valid configured weather type is specified, the current weather is «held» indefinitely (until it's unloaded or these callbacks are invoked again) if `force` is true, or the world's normal random weather cycle is immediately resumed otherwise.

If a valid weather is specified, setting `force` to false on an invocation of `world.setWeather` or `world.setWeatherIndex` after a «weather hold» was forced with a previous invocation allows the world's weather to cycle normally again after the timer for the newly specified weather expires.

---

#### `void` world.removeWire(`Vec21` outputPosition, `size_t` outputIndex, `Vec2I` inputPosition, `size_t` inputIndex)

> **`world.removeWire` is available only on xStarbound v4.1.1+.**

Attempts to remove any wire connection from the specified output node index of any output object(s) occupying the specified output position to the specified input node index of any input object(s) occupying the specified input position. Does nothing if there are no wireable input or output objects at the given positions.

This callback and its corollary `world.wire` / `world.addWire` are particularly useful to creators of build- or dungeon-related mods. The equivalent client-side callback is `world.disconnectWires` (see below).

---

## Client-side bindings

The following `world` bindings are available only in client-side scripts.

---

#### `RectI` world.inWorld()

> **This binding is available only on xStarbound, Asterbound and OpenStarbound.**

Returns whether the client is in a loaded world.

> **Note:** On xStarbound, this binding returns `false` instead of throwing a Lua dereference error if invoked beyond the lease of this and any other `world` bindings «smuggled» from the same client world instance. On Asterbound, a typical dereference error is thrown if this binding is overleased. _On OpenStarbound, this binding may return `true` when other world bindings smuggled from the same instance are unsafe to use without crashes!_ It's thus **not** recommended to use this binding to check the validity of other `world` bindings in scripts intended to run on OpenStarbound.

---

#### `void` world.resendEntity(`EntityId` entityId)

> **Available only on xStarbound v4.7+, Asterbound and OpenStarbound.**

Re-networks the specified entity mastered by this client «from scratch», which can be useful if the entity was de-rendered by the server due to an error or its visual state is somehow screwed up. If the specified entity ID does not refer to an existing entity or refers to an entity not mastered by this client, this binding does nothing.

---

#### `RectI` world.clientWindow()

Returns the bounds of what is visible in the client window in world tiles.

---

#### `void` world.setLightMultiplier(`RgbColorMultiplier` colour)

> **Available only on xStarbound.**

Multiplies the RGB colour of all rendered light sources in the world is (client-sidedly) multiplied by the respective value in the given colour multiplier array (red multiplies red, and so on). This is reset every tick, so you should invoke it every tick.

The `colour` parameter is an array of three floats — one each for red, green and blue, respectively. Example:

```lua
world.setLightMultiplier({5.0, 2.5, 4.5})
```

The callback allows techs and status effects to grant the player "night vision" (or make the player nearly blind, as the case may be).

---

#### `void` world.setShaderParameters(`Maybe<Vec3F>` param1, `Maybe<Vec3F>` param2, `Maybe<Vec3F>` param3, `Maybe<Vec3F>` param4, `Maybe<Vec3F>` param5, `Maybe<Vec3F>` param6)

> **Available only on xStarbound.**

Sets the corresponding scriptable shader parameters to the given values. Any `nil` or unspecified parameter is left unchanged.

The parameters are used in the GLSL shader file `$assets/rendering/effects/world.frag` (see `$src/assets/xSBscripts/rendering/effects/world.frag` for a usage example). Feel free to come up with your own uses for these parameters!

> **Shader compilation:** A full client restart is required to recompile and reload shader files — `/reload` isn't enough — and the client will shut down immediately if any compilation errors come up; check `xclient.log`.

---

#### `void` world.resetShaderParameters()

> **Available only on xStarbound.**

Resets all scriptable shader parameters to `{0.0, 0.0, 0.0}` (in GLSL, `vec3(0.0, 0.0, 0.0)`).

Note that these parameters are automatically reset whenever the player is warped to a new world (including upon player death) or "warp-reset" to the same world (where the world is unloaded and then reloaded on the client).

---

#### `Vec3F, Vec3F, Vec3F, Vec3F, Vec3F, Vec3F` world.getShaderParameters()

> **Available only on xStarbound.**

Returns the current values of the scriptable shader parameters. Consider using `table.pack` on the returned values.

---

#### `void` world.setEntityDirectives(`EntityId` entityId, `Maybe<Directives>` directives, `Maybe<Directives>` underlayDirectives, `Maybe<Directives>` overlayDirectives)

> **Available only on xStarbound v3.6+. Parameters changed in v3.6.1.**

Adds or sets client-side rendering directives to all image drawables associated with the specified rendered entity; to remove rendering directives from an entity, pass `nil` or `null` as all three directive arguments. Any directives specified with this callback will be removed (and therefore have to be re-added) when the specified entity is derendered or despawned, or when the rendering client leaves the world. If a nonexistent (or non-rendered) entity is specified, the callback will not do anything. Note that any specified overlay or underlay directives will «overwrite» the directives used to render entity inspection/interaction highlight effects.

---

#### `void` world.setDefaultEntityDirectives(`Maybe<Directives>` directives, `Maybe<Directives>` overlayDirectives, `Maybe<Directives>` underlayDirectives)

> **Available only on xStarbound v3.6.1+.**

Adds or sets client-side rendering directives to all image drawables associated with rendered entities which don't have entity-specific rendering directives specified (via `world.setEntityDirectives` above); to remove any default directives, pass `nil` or `null` as all three directive arguments. Note that any specified overlay or underlay directives will «overwrite» the directives used to render entity inspection/interaction highlight effects.

---

#### `Maybe<Directives>, Maybe<Directives>, Maybe<Directives>` world.entityDirectives(`EntityId` entityId)

> **Available only on xStarbound v3.6+.**

Returns any client-side entity-specific rendering directives associated with the specified entity. If a nonexistent (or non-rendered) entity is specified, the callback will always return an empty string. These directives are reset upon returning to the main menu or exiting the client. Returns any directives in «primary, underlay, overlay» order.

---

#### `Maybe<Directives>, Maybe<Directives>, Maybe<Directives>` world.defaultEntityDirectives()

> **Available only on xStarbound v3.6+.**

Returns any client-side default rendering directives for each «slot», or `nil` if none are specified for that slot. Slots are in «primary, underlay, overlay» order.

---

#### `JsonObject` world.entityRenderStatus()

Returns which entity types are currently being rendered by the client. By default, all entity types are rendered. The return value is in the following format:

```lua
jobject{
  plant = true, -- Plants, including vines. Crop plants, certain bushes, and various other plant-like things are objects though!
  object = true, -- Objects.
  vehicle = true, -- Vehicles.
  itemdrop = true, -- Item drops.
  plantdrop = true, -- Plant drops. Mostly falling trees and vines.
  projectile = true, -- Projectiles.
  stagehand = true, -- Stagehands. Only here for completeness, since stagehands don't have anything to render.
  monster = true, -- Monsters.
  npc = true, -- NPCs.
  player = true -- Players.
}
```

Note that some projectile-like entities are actually particles. Use `renderer.setEnabledLayers` to toggle the rendering of particles (see `$doc/lua/renderer.md`).

---

#### `void` world.setEntityRenderStatus(`Json` newStatus)

Sets which entity types should be rendered by the client. If a JSON object is passed, the object is expected to be in a format similar to that of `world.entityRenderStatus`, but any missing keys or `null` values are left as is. For instance, `jobject{ player = false }` disables rendering players while leaving the rendering status of all other entity types as it currently is. If no argument is specified, or `nil` or `null` is passed, the default — where all entity types are rendered — is restored.

---

#### `void` world.clearEntityDirectives()

> **Available only on xStarbound v3.6+.**

Clears and resets all client-side entity-specific rendering directives.

---

#### `int64_t` world.latency()

> **Available on xStarbound v4.1.1+, Asterbound, OpenStarbound v0.1.15+.**

Returns the latency of the client's connection to the server in milliseconds.

---

#### `List<EntityId>` world.players()

> **Available only on xStarbound, Asterbound and OpenStarbound.**

Returns a list of entity IDs for all player entities currently loaded/rendered by the client.

---

#### `List<EntityId>` world.ownPlayers()

> **Available only on xStarbound. The Asterbound equivalent is pulling entity IDs from `client.characters`, filtered for `inWorld` characters; see [Asterbound's documentation](https://github.com/ErodeesFleurs/Asterbound/blob/main/doc/lua/openstarbound/client.md).**

Returns a list of entity IDs for all player entities currently mastered by the client (and loaded into the world).

---

#### `EntityId` world.primaryPlayer()

#### `EntityId` world.mainPlayer()

> **`world.primaryPlayer` is available only on xStarbound. `world.mainPlayer` is available on OpenStarbound, Asterbound, and xStarbound v4.1.2+.**

Returns the entity ID of the client's primary player — i.e., the one to and from which client input and output are currently being passed.

---

#### `List<Uuid>` world.ownPlayerUuids()

> **Available only on xStarbound. The Asterbound equivalent is pulling UUIDs from `client.characters`, filtered for `inWorld` characters; see [Asterbound's documentation](https://github.com/ErodeesFleurs/Asterbound/blob/main/doc/lua/openstarbound/client.md).**

Returns a list of UUIDs for all player entities currently mastered by the client. Includes players not currently loaded in the world (e.g., currently dead players).

---

#### `List<Uuid>` world.primaryPlayerUuid()

> **Available only on xStarbound. The Asterbound equivalent is iterating through `client.characters` for `controlled` and using that character's UUID; see [Asterbound's documentation](https://github.com/ErodeesFleurs/Asterbound/blob/main/doc/lua/openstarbound/client.md).**

Returns the UUID of the client's primary player — i.e., the one to and from which client input and output are currently being passed.

---

#### `bool` world.swapPlayer(`Uuid` playerUuid)

> **Available only on xStarbound v3.1+. The Asterbound equivalent is `client.replaceCharacter`.**

Attempts to swap the primary player to the player with the specified UUID, as if `/swapuuid` had been used; does not log a chat message. Returns `true` if the swap was successful, or `false` otherwise. The actual swap does not happen until the next game tick.

---

#### `bool` world.addPlayer(`Uuid` playerUuid)

> **Available only on xStarbound v3.1+. The Asterbound equivalent is `client.addCharacter`.**

Attempts to add a secondary player with the specified UUID, as if `/adduuid` had been used; does not log a chat message. Returns `true` if the swap was successful, or `false` otherwise.

---

#### `bool` world.removePlayer(`Uuid` playerUuid)

> **Available only on xStarbound v3.1+. The Asterbound equivalent is `client.removeCharacter`.**

Attempts to remove a secondary player with the specified UUID, as if `/removeuuid` had been used; does not log a chat message. Returns `true` if the swap was successful, or `false` otherwise.

---

#### `JsonObject` world.ownPlayerNames()

> **Available only on xStarbound v3.1+. The Asterbound equivalent is pulling names from `client.characters`; see [Asterbound's documentation](https://github.com/ErodeesFleurs/Asterbound/blob/main/doc/lua/openstarbound/client.md).**

Returns a map of player UUIDs to player names in the client's saves. Only saves that have been validated during pre-loading (and thus are successfully loadable) will be listed.

---

#### `JsonObject` world.ownPlayerSaves()

> **Available only on xStarbound v3.1+. On Asterbound, use `player.save` and, if needing to check multiple saves, entity messages or Lua smuggling.**

Returns a map of player UUIDs to player save data objects (`JsonObject`) in the client's saves. Only saves that have been validated during pre-loading (and thus are successfully loadable) will be listed.

> **Note:** This callback returns a _lot_ of data and may cause a frame spike when invoked. Consider using `world.ownPlayerSave` (in the singular) instead if you only want to load a specific save.

---

#### `Maybe<JsonObject>` world.ownPlayerSave(`Uuid` playerUuid)

> **Available only on xStarbound v3.1+. On Asterbound, use `player.save` and, if needing to access the save data from a different player, entity messages or Lua smuggling.**

Returns the player save data for the player with the specified UUID, or `nil` if the player save does not exist on the client or is invalid.

> **Note:** This callback may return a _lot_ of data and cause a frame spike when invoked. Try to avoid invoking it every tick.

---

#### `Maybe<bool>` world.playerDead(`Uuid` playerUuid)

> **Available only on xStarbound v3.1+. On Asterbound, invoke `client.characters` and check the `dead` parameter for a given character; see [Asterbound's documentation](https://github.com/ErodeesFleurs/Asterbound/blob/main/doc/lua/openstarbound/client.md).**

Returns whether the player with the specified UUID is currently dead — `true` if dead, `false` if alive. A dead player will not respawn unless the current world allows for dead players to respawn or the dead player has `"alwaysRespawnOnWorld"` active.

Note that permadead players will only respawn if the _primary_ player is an admin and any other respawning conditions are met for the permadead player as a _secondary_.

Will return `nil` if the player doesn't exist, the player save failed validation (and thus is not loadable) or the specified UUID is invalid.

---

#### `Maybe<bool>` world.playerLoaded(`Uuid` playerUuid)

> **Available only on xStarbound v3.1+. On Asterbound, invoke `client.characters` and check the `inWorld` parameter for a given character; see [Asterbound's documentation](https://github.com/ErodeesFleurs/Asterbound/blob/main/doc/lua/openstarbound/client.md).**

Returns whether the player with the specified UUID is currently loaded and active. Note that this callback will return `false` instead of throwing an error if the specified UUID is invalid.

---

#### `void` world.disconnectWires(`Vec21` nodePosition, `String` wireDirection, `size_t` nodeIndex)

> **`world.disconnectWires` is available only on xClient v4.1.1+.**

Attempts to remove all wires connected to the specified object wire node. Does nothing if the object or node doesn't exist, or if there are no wires to remove. The `wireDirection` may be either `"input"` or `"output"`; the callback does nothing if any other string is specified.

> **Note:** This can throw a server-side exception on non-xServer servers that kicks you and everyone else off the world if you specify a node that doesn't exist. Be careful!

This callback and its corollary `world.wire` / `world.addWire` are particularly useful to creators of build- or dungeon-related mods. The server-side equivalent of this callback is `world.removeWire` (see above).

---

## `Entity` userdata

> **Available only on xStarbound v4.7+, Asterbound, OpenStarbound v0.1.15+ and oSBM.**

These objects may be returned by `world.entity` above. An `Entity` userdata object only needs to be acquired once per entity; it updates with the entity. It even continues to function after the entity is destroyed, keeping the entity in memory for as long as any reference to the associated userdata object is kept by any script context. As such, it is recommended to destroy references to entity userdata objects in your scripts after they are no longer needed. Some methods may throw errors if used on dead entities.

---

#### `bool` `Entity`:exists()

Returns `true` if this entity exists in a world, or `false` otherwise.

---

#### `EntityId` `Entity`:id()

Returns the entity's current ID. If the entity is not in the world, the returned ID is 0.

---

#### `DamageTeam` `Entity`:damageTeam()

Returns the current damage team (team type and team number) of this entity.

---

#### `bool` `Entity`:canDamage(`EntityId` targetId)

Returns `true` if this entity can damage the specified target entity using their current damage teams and `false` otherwise.

---

#### `bool` `Entity`:aggressive()

Returns `true` if this entity is an aggressive monster or NPC, or `false` otherwise.

---

#### `String` `Entity`:type()

Returns the entity type name of this entity.

---

#### `Vec2F` `Entity`:aimPosition()

Returns the aim position of this entity.

---

#### `Vec2F` `Entity`:position()

Returns the current world position of this entity.

---

#### `Maybe<Vec2F>` `Entity`:mouthPosition()

Returns the current world mouth position of the entity if it is a player, monster, NPC, or object, or `nil` if the entity doesn't exist or isn't a valid type.

---

#### `Maybe<Vec2F>` `Entity`:velocity()

Returns the current velocity of the entity if it is a vehicle, monster, NPC, player, or projectile and `nil` otherwise.

---

#### `Vec2F` `Entity`:metaBoundBox()

Returns the meta bound box of this entity, if any.

---

#### `Maybe<unsigned>` `Entity`:currency(`String` currencyType)

Returns this entity's stock of the specified currency type, or `nil` if the entity is not a player.

---

#### `Maybe<unsigned>` `Entity`:hasCountOfItem(`Json` itemDescriptor, [`bool` exactMatch])

Returns the total count (sum of the stack counts of all matching items) of the specified item in this entity's inventory, `0` if no matching items (or stacks) are found, or `nil` if the entity is not a player. If `exactMatch` is `true`, both the item name and parameters in the specified descriptor must match a given item stack in order for that stack to be counted; if `false`, only the item name needs to match for a given item stack to be counted, and any parameters are permissible.

> **Note:** If the specified player has any inventory slots or bags that aren't networked, any matching items in these «hidden» slots will _not_ be counted.

---

#### `Maybe<Vec2F>` `Entity`:health()

Returns a `Vec2F` containing the entity's current and maximum health if the entity is a player, monster or NPC, or `nil` otherwise.

---

#### `Maybe<String>` `Entity`:species()

Returns the name of the specified entity's species if it is a player or NPC, or `nil` otherwise.

---

#### `Maybe<String>` `Entity`:gender()

Returns the entity's gender if it is a player or NPC — either `"male"` or `"female"` — or `nil` otherwise.

---

#### `Maybe<String>` `Entity`:name()

Returns a `String` name of the entity which has different behavior for different entity types. For players, monsters and NPCs, this will be the configured name of the specific entity. For objects or vehicles, this will be the name of the object or vehicle type. For item drops, this will be the name of the contained item.

---

#### `Maybe<JsonObject>` `Entity`:nametag()

Returns data on the name tag of the entity, if the entity is able to have a name tag (i.e., it is a player, NPC or monster). The returned JSON object looks like this:

```lua
jobject{
  nametag = "Fezzy", -- The entity's current name tag.
  displayed = "Fezzy", -- Same as `"nametag"` on xStarbound. Only here for OpenStarbound/Asterbound mod compatibility.
  color = jarray{0, 255, 0}, -- The colour of the name tag. An array of either three (RGB) or four (RGBA) integers.
  origin = jarray{455.243, 123.4547}, -- The world position of the name tag.
  status = nil -- If the entity has any status text, is a string containing that text. Otherwise `nil`.
  -- Only NPCs can have status text in their name tags.
}
```

---

#### `String` `Entity`:typeName()

Similar to `Entity`:name but returns the names of configured types for NPCs and monsters.

---

#### `String` `Entity`:description([`String` species])

Returns the configured description for this inspectable entity (i.e., a player, object or plant). Will return a species-specific description if a species name is specified, or a generic description otherwise. If this entity is not inspectable, a generic description is returned. Note that player descriptions are never species-specific.

---

#### `JsonArray` `Entity`:portrait(`String` portraitMode)

Generates a portrait of this entity in the specified portrait mode and returns a list of drawables, or `nil` if the entity is not a portrait entity (i.e., a monster, NPC or player). `portraitMode` only affects portraits of players and NPCs; for monsters, a full portrait is always returned. The available modes are as follows:

- `"head"`: Just the entity's head and a sliver of the entity's upper body. `?crop` directives will be added to the portrait drawables.
- `"bust"`: The entity's head and the upper part of the entity's body. `?crop` directives will be added to the portrait drawables.
- `"full"`: The entity's full body.
- `"fullneutral"`: The entity's full body, posed «neutrally» in the species' first configured personality (normally `idle.1`).
- `"fullnude"`: The entity's full body, without any armour or clothing. Note that any «clothing» in the form of modified humanoid directives is still rendered.
- `"fullneutralnude"`: The entity's full body, posed «neutrally» _and_ without clothing (as above).

> **Note:** On xStarbound, OpenStarbound and oSBM, a portrait of an NPC or player wearing items with `"flipDirectives"` will show those items with their `"flipDirectives"` applied if the NPC or player is facing left when this method is invoked.

---

#### `Maybe<String>` `Entity`:handItem(`String` handName)

Returns the name of the item held in the specified hand of this player or NPC, or `nil` if this entity is not holding an item or is not a player or NPC. Hand name should be specified as `"primary"` (left hand; two-handed items also go here) or `"alt"` (right hand).

---

#### `Maybe<ItemDescriptor>` `Entity`:handItemDescriptor(`String` handName)

Similar to `Entity:handItem`, but returns the full descriptor of the item rather than the name.

---

#### `Maybe<String>` `Entity`:uniqueId(`EntityId` entityId)

Returns the unique ID or UUID of the entity, or `nil` if the entity does not have a unique ID or UUID. Will return a vanity UUID if the entity uses such.

---

#### `Json` `Entity`:statusProperty(`String` name, [`Json` default])

Returns the value of the specified status property on this entity, or the specified default value or `nil` if the parameter is not set. Also returns `nil` if the entity is not an «actor entity» (i.e., a player, NPC or monster).

---

#### `Maybe<float>` `Entity`:stat(`String` name)

Returns the value of the specified stat on this entity or `nil` if the entity is not an actor entity.

---

#### `Maybe<bool>` `Entity`:statPositive(`String` name)

Returns whether the specified stat on this entity is positive or not, or `nil` if the entity is not an actor entity.

---

#### `Maybe<StringList>` `Entity`:resourceNames()

Returns the names of all this entity's resources or `nil` if the entity is not an actor entity.

---

#### `Maybe<float>` `Entity`:resource(`String` name)

Returns the value of the specified status resource on this entity or `nil` if the entity is not an actor entity.

---

#### `Maybe<bool>` `Entity`:isResource(`String` name)

Returns whether the specified status resource exists on this entity, or `nil` if the entity is not an actor entity.

---

#### `Maybe<bool>` `Entity`:resourcePositive(`String` name)

Returns whether the specified status resource on this entity is positive or not, or `nil` if the entity is not an actor entity.

---

#### `Maybe<bool>` `Entity`:resourceLocked(`String` name)

Returns whether the specified status resource on this entity is locked or not, or `nil` if the entity is not an actor entity.

---

#### `Maybe<float>` `Entity`:resourceMax(`String` name)

Returns the maximum value of the specified resource on this entity or `nil` if the entity is not an actor entity.

---

#### `Maybe<float>` `Entity`:resourcePercentage(`String` name)

Returns the current percentage of max of the specified status resource on this entity or `nil` if the entity is not an actor entity.

---

#### `Maybe<JsonArray>` `Entity`:getPersistentEffects(`String` name)

Returns the entity's active persistent effects under the given category or `nil` if the entity is not an actor entity.

---

#### `Maybe<List<JsonArray>>` `Entity`:activeUniqueStatusEffectSummary()

Returns the active unique status effects of the entity or `nil` if the entity is not an actor entity.

---

#### `Maybe<bool>` `Entity`:uniqueStatusEffectActive(`String` name)

Returns if the specified status effect is active on the entity or `nil` if the entity is not an actor entity.

---

#### `Maybe<float>` `Entity`:mass()

Returns the entity's mass or `nil` if the entity is not a mobile entity.
Mobile entities are actor entities as well as vehicles, projectiles, item drops, and plant drops (falling trees/vines)

---

#### `Maybe<RectF>` `Entity`:boundBox()

Returns the entity's collision poly bound box or `nil` if the entity is not a mobile entity.

---

#### `Maybe<PolyF>` `Entity`:collisionPoly()

Returns the entity's collision poly or `nil` if the entity is not a mobile entity.

---

#### `Maybe<PolyF>` `Entity`:collisionBody()

Returns the entity's collision body or `nil` if the entity is not a mobile entity.

---

#### `Maybe<RectF>` `Entity`:collisionBoundBox()

Returns the entity's collision poly bound box in world space coordinates or `nil` if the entity is not a mobile entity.

---

#### `Maybe<RectF>` `Entity`:localBoundBox()

Returns the entity's movement controller local bound box or `nil` if the entity is not a mobile entity.

---

#### `Maybe<float>` `Entity`:rotation()

Returns the entity's rotation or `nil` if the entity is not a mobile entity.

---

#### `Maybe<bool>` `Entity`:isColliding()

Returns if the entity is colliding or `nil` if the entity is not a mobile entity.

---

#### `Maybe<bool>` `Entity`:isNullColliding()

Returns if the entity is colliding with null collision or `nil` if the entity is not a mobile entity.

---

#### `Maybe<bool>` `Entity`:isCollisionStuck()

Returns if the entity is sticking or `nil` if the entity is not a mobile entity.

---

#### `Maybe<float>` `Entity`:stickingDirection()

Returns the direction the entity is sticking at or `nil` if the entity is not a mobile entity or isn't stuck.

---

#### `Maybe<float>` `Entity`:liquidPercentage()

Returns the entity's percentage of being submerged in liquid or `nil` if the entity is not a mobile entity.

---

#### `Maybe<LiquidId>` `Entity`:liquidId()

Returns the liquid the entity is submerged in or `nil` if the entity is not a mobile entity.

---

#### `Maybe<bool>` `Entity`:onGround()

Returns if the entity is on the ground or `nil` if the entity is not a mobile entity.

---

#### `Maybe<bool>` `Entity`:zeroG()

Returns if the entity is in zero-G movement or `nil` if the entity is not a mobile entity.

---

#### `Maybe<bool>` `Entity`:atWorldLimit()

Returns if the entity is at the world limit or `nil` if the entity is not a mobile entity.

---

#### `Maybe<Json>` `Entity`:baseMovementParameters()

Returns the entity's base movement parameters or `nil` if the entity is not an actor entity.

---

#### `Maybe<Json>` `Entity`:movementParameters()

Returns the entity's current movement parameters or `nil` if the entity is not a mobile entity.

---

#### `Maybe<bool>` `Entity`:walking()

Returns if the entity is walking or `nil` if the entity is not an actor entity.

---

#### `Maybe<bool>` `Entity`:running()

Returns if the entity is running or `nil` if the entity is not an actor entity.

---

#### `Maybe<int>` `Entity`:facingDirection()

Returns the entity's facing direction or `nil` if the entity is not an actor entity.

---

#### `Maybe<int>` `Entity`:movingDirection()

Returns the entity's moving direction or `nil` if the entity is not an actor entity.

---

#### `Maybe<bool>` `Entity`:crouching()

Returns if the entity is crouching or `nil` if the entity is not an actor entity.

---

#### `Maybe<bool>` `Entity`:flying()

Returns if the entity is flying or `nil` if the entity is not an actor entity.

---

#### `Maybe<bool>` `Entity`:falling()

Returns if the entity is falling or `nil` if the entity is not an actor entity.

---

#### `Maybe<bool>` `Entity`:canJump()

Returns if the entity can jump or `nil` if the entity is not an actor entity.

---

#### `Maybe<bool>` `Entity`:jumping()

Returns if the entity is jumping or `nil` if the entity is not an actor entity.

---

#### `Maybe<bool>` `Entity`:groundMovement()

Returns if the entity is in ground movement or `nil` if the entity is not an actor entity.

---

#### `Maybe<bool>` `Entity`:liquidMovement()

Returns if the entity is in liquid movement or `nil` if the entity is not an actor entity.

---

#### `Json` `Entity`:getParameter(`String` parameterName, [`Json` defaultValue])

Returns the value of the specified config parameter on the entity, or the default value or `nil` if the parameter is not set. Also returns `nil` if the entity is not an entity that config parameters can be read from. Parameters can only be read from NPCs, objects, projectiles, and stagehands.

---

#### `Maybe<List<Vec2I>>` `Entity`:objectSpaces()

Returns a list of tile positions that the entity occupies, or `nil` if the entity is not an object.

---

#### `Maybe<int>` `Entity`:farmableStage()

Returns the current growth stage of the specified farmable object, or `nil` if the entity is not a farmable object.

---

#### `Maybe<int>` `Entity`:containerSize()

Returns the total capacity of the entity, or `nil` if the entity is not a container.

---

#### `bool` `Entity`:containerClose()

Visually closes the entity. Returns `true` if the entity is a container or `false` otherwise.

---

#### `bool` `Entity`:containerOpen()

Visually opens the entity. Returns `true` if the entity is a container or `false` otherwise.

---

#### `Maybe<JsonArray>` `Entity`:containerItems()

Returns a list of array pairs of item descriptors (or `nil`s for empty slots) and container positions of all items in the entity, or `nil` if the entity is not a container.

---

#### `Maybe<ItemDescriptor>` `Entity`:containerItemAt(`unsigned` offset)

Returns an item descriptor of the item at the specified slot in the entity, or `nil` if the entity is not a container, the offset is out of range or there no item in that slot.

---

#### `Maybe<bool>` `Entity`:containerConsume(`ItemDescriptor` item)

Attempts to consume items from the entity that match the specified item descriptor and returns `true` if successful, `false` if unsuccessful, or `nil` if the entity is not a container. Only succeeds if the full count of the specified item can be consumed.

---

#### `Maybe<bool>` `Entity`:containerConsumeAt(`unsigned` offset, `unsigned` count)

Similar to `Entity:containerConsume` but only considers the specified slot within the entity.

---

#### `unsigned` `Entity`:containerAvailable(`ItemDescriptor` item)

Returns the total count (sum of all stack counts) of the specified item that is currently available to consume in the specified container, `0` if no matching items are found, or `nil` if the entity is not a container. Both the item name and parameters must match in order for a given item stack to be counted.

If the specified descriptor's count is not 0 or 1, the returned total stack count is divided by the count size specified in the descriptor and then rounded down. This allows querying how many "full stacks of X" of a given item are present in the container.

---

#### `Maybe<JsonArray>` `Entity`:containerTakeAll()

Similar to `Entity:containerItems` but consumes all items in the entity.

---

#### `Maybe<ItemDescriptor>` `Entity`:containerTakeAt(`unsigned` offset)

Similar to `Entity:containerItemAt`, but consumes all items in the specified slot of the entity.

---

#### `Maybe<ItemDescriptor>` `Entity`:containerTakeNumItemsAt(`unsigned` offset, `unsigned` count)

Similar to `Entity:containerTakeAt`, but consumes up to (but not necessarily equal to) the specified count of items from the specified slot of the entity and returns only the items consumed.

---

#### `Maybe<unsigned>` `Entity`:containerItemsCanFit(`ItemDescriptor` item)

Returns the number of times the specified item can fit in the entity, or `nil` if the entity is not a container.

---

#### `Json` `Entity`:containerItemsFitWhere(`ItemDescriptor` items)

Returns a `JsonObject` containing a list of `"slots"` where the specified item would fit and the count of `"leftover"` items that would remain after attempting to add the items. Returns `nil` if the entity is not a container.

---

#### `Maybe<ItemDescriptor>` `Entity`:containerAddItems(`ItemDescriptor` items)

Adds the specified items to the entity. Returns the leftover items after filling the entity, or all items if the entity is not a container.

---

#### `Maybe<ItemDescriptor>` `Entity`:containerStackItems(`ItemDescriptor` items)

Similar to `Entity:containerAddItems` but will only combine items with existing stacks and will not fill empty slots.

---

#### `Maybe<ItemDescriptor>` `Entity`:containerPutItemsAt(`ItemDescriptor` items, `unsigned` offset)

Similar to `Entity:containerAddItems` but only considers the specified slot in the entity.

---

#### `Maybe<ItemDescriptor>` `Entity`:containerItemApply(`ItemDescriptor` items, `unsigned` offset)

Attempts to combine the specified items with the current contents (if any) of the container slot and returns any items unable to be placed into the slot.

---

#### `Maybe<ItemDescriptor>` `Entity`:containerSwapItems(`ItemDescriptor` items, `unsigned` offset, [`bool` noCombine])

If `noCombine` is true, attempts to combine items before swapping and returns the leftovers if stacking was successful or the previous contents of the container slot if the items did not stack. Otherwise, places the specified items into the entity slot and returns the previous contents of the slot if successful, or the original items if unsuccessful.

---

#### `Json` `Entity`:callScript(`String` functionName, [`Json` args ...])

#### [Legacy / Non-xStarbound] `LuaValue` `Entity`:callScript(`String` functionName, [`LuaValue...` args])

Attempts to call the specified function (or callback) name in the context of this scripted entity with any specified arguments and returns the result of that call. This method is synchronous and thus can only be used on local master entities, i.e. scripts run on the server may only call scripted entities (on the same world) that are also server-side mastered, and scripts run on the client may only call scripted entities that are client-side mastered on that client.

On xStarbound with `"legacySmuggling"` disabled, all arguments must be valid JSON, and an error will be thrown after the script call if the returned result isn't convertible to valid JSON.

> **Note:** On xStarbound v3.5.2.3+, this callback will return `nil` (and log a warning before v4.0.0) if the entity is not locally mastered or doesn't exist. On other servers and clients, an error will be thrown instead.

> **Warning:** When `"legacySmuggling"` is enabled on xStarbound v4.5+, any Lua binding references shared through this callback's `args` parameter will throw a Lua reference error upon invocation if they're overleased; check your log for this error. **On non-xStarbound servers and clients, invoking an overleased binding will cause a crash to desktop or memory corruption!** On such servers and clients, you should avoid passing Lua bindings or anything that can call them. Calling entity bindings after the entity has been removed from the game on a non-xStarbound client or server _will_ almost certainly cause segfaults or memory corruption!

---

#### `RpcPromise<Json>` `Entity`:sendMessage(`String` messageType, [`LuaValue` args ...])

Sends an asynchronous message to the entity on which this method is invoked, with the specified message type and arguments and returns an `RpcPromise` which can be used to receive the result of the message when available. If the entity does not exist, returns an automatically failed promise.

See `$docs/lua/message.md` for more on entity message handling. This function **should not be called in any sending entity's `init` function** as the sending entity will not have been fully loaded, possibly causing the message to get lost in transit.

---

#### `List<EntityId>` `Entity`:loungingEntities()

Returns a list of IDs for all entities lounging on this entity, or `nil` if this is not a loungeable entity.

---

#### `Maybe<bool>` `Entity`:loungeableOccupied()

Checks whether this loungeable entity is currently occupied and returns `true` if it is occupied, `false` if it is unoccupied, or `nil` if it is not a loungeable entity.

---

#### `Maybe<unsigned>` `Entity`:loungeableAnchorCount()

Returns the amount of anchors on the entity or `nil` if it is not a loungeable entity.

---

#### `Maybe<bool>` `Entity`:isInteractive()

Returns `true` if the entity is player interactive, `false` if it is a non-interactive entity but of a potentially interactive type (i.e., a player, monster, NPC, vehicle, object or plant), or `nil` if the entity is not of an interactive type.

---

#### `Maybe<unsigned>` `Entity`:movingCollisionCount()

Returns the amount of moving collisions in the entity.

---

#### `Maybe<LuaTable>` `Entity`:movingCollision(`int` index)

Returns the entity's moving collision data at the given index, or `nil` if it is disabled or does not exist. The returned data looks like this:

```lua
{
  position = {554.22, 126.565}, -- The collision position.
  collision = { { -1.2, -1.2 }, { 1.2, -1.2 }, { 2.5, 1.2 } }, -- The collision poly in question.
  collisionKind = "Platform", -- The collision kind. Can be any of `"Null"`, `"None"`, `"Platform"`, `"Dynamic"`, `"Slippery"` or `"Block"`.
  categoryFilter = {
    categoryWhitelist = { "ghostish", "platformish" }, -- A list of arbitrary category specifier strings to whitelist.
    categoryBlacklist = { "solid" } -- This list is empty. Nothing to blacklist here.
    -- Entities with movement controllers have their own configured categories.
  }
}
```
