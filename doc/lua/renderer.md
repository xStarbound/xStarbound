# `renderer`

> **This API table is only available on xStarbound, Asterbound and OpenStarbound. Some bindings are xStarbound-only.**

The `renderer` table contains bindings that pertain to the client's world renderer and is available in the following contexts:

- universe client scripts
- generic player scripts
- player companion scripts
- player deployment scripts
- tech scripts
- client-side NPC scripts
- client-side monster scripts
- client-side status effect and controller scripts
- client-side vehicle scripts
- client-side projectile scripts
- client-side active and fireable item scripts
- active item animation scripts
- monster and object animation scripts

---

#### `JsonObject` renderer.enabledLayers()

Returns the current status of all world rendering layers. The return value is as follows (showing defaults):

```lua
jobject{
  stars = true, -- The background stars.
  debrisFields = true, -- Includes asteroids rendered in the background. On non-shipworlds, these are specified in the world's metadata.
  backOrbiters = true, -- Includes any sun, planets or moons rendered in the background, but *not* the orbited planet or other object visible in the background on player ships. On non-shipworlds, these are specified in the world's metadata.
  planetHorizon = true, -- Includes the orbited planet or other object visible in the background on player ships.
  sky = true, -- Includes the sky colouring. Disabling this turns the sky black, but won't make the stars visible during daytime on a world.
  frontOrbiters = true, -- Includes clouds visible over an orbited planet.
  parallax = true, -- Includes the world's parallax layers as specified in its metadata's parallax config. Disabling this layer can significantly improve the client's framerate.
  entities = true, -- Includes all entities. This includes objects and plants, as well as local animator drawables. Placed here in order because this is the lowest layer at which entities *can* be rendered.
  backgroundOverlays = true, -- Includes ship sprites rendered behind background tiles. Yes, these aren't actually objects. They're specified in the world's metadata under `"centralStructure"` → `"backgroundOverlays"`.
  backgroundTiles = true, -- Background tiles.
  midgroundTiles = true, -- Miground tiles. Platforms are considered "midground".
  particles = true, -- Particles. Disabling this layer can improve the client's framerate.
  liquids = true, -- Liquids.
  foregroundTiles = true, -- Foreground tiles.
  overlays = true, -- Various foreground overlays. Does not include local animator drawables; those are considered part of the entity layer.
  nametags = true, -- Name tags rendered over entities.
  bars = true, -- Bars rendered over entities. In vanilla Starbound, this is used only for rendering the shield health bar.
}
```

---

#### `void` renderer.setEnabledLayers(`Json` layerConfig)

Sets the rendering status of specified rendering layers. If a JSON object is passed, the object is expected to be in a format similar to that of `renderer.enabledLayers`, but any missing keys or `null` values are left as is. For instance, `jobject{ parallax = false }` disables the parallax layer while leaving all other layers at their current status. If no argument is specified, or `nil` or `null` is passed, the default — where all layers are enabled — is restored.

---

#### `void` renderer.overrideFullbright(`bool` override)

Sets whether fullbright will be enabled regardless of the `/fullbright` command's status. Useful in scripts that alter client-side world rendering.

---

#### `bool` renderer.fullbrightOverridden()

Returns whether fullbright is enabled via the overriding callback above. Does _not_ return whether fullbright is enabled via the `/fullbright` command.

---

#### `JsonObject` renderer.tileDirectives()

Returns the current tile layer rendering directives. The return value is as follows (showing defaults):

```lua
jobject{
  liquids = "", -- Directives used when rendering liquids. Note that liquids are also tinted by their liquid colour after these directives.
  backgroundOverlays = "", -- Directives used when rendering background overlays, such as shipworld underlay sprites.
  background = "", -- Directives used when rendering background tiles.
  midground = "", -- Directives used when rendering midground tiles (e.g., platforms).
  foreground = "", -- Directives used when rendering foreground tiles.
  foregroundOverlays = "", -- Directives used when rendering foreground overlays.
  bars = "", -- Directives used when rendering bars above entities. Note that these directives only affect bar icons.
  particles = "", -- Directives used when rendering particles. Note that these directives only affect animated and textured particles.
}
```

---

#### `void` renderer.setTileDirectives(`Json` tileDirectives)

Sets tile layer rendering directives. If a JSON object is passed, it is expected to be in a format similar to what `renderer.tileDirectives` returns, but any unspecified keys will leave that layer's directives unmodified. If the argument is unspecified, or `nil` or `null` is passed, all tile layer rendering directives are removed.

**Note:** To apply directives to _entities_ (including objects and plants), use `world.setEntityDirectives` (see `world.md`). To change the appearance of the background behind tiles, consider hiding all rendering layers below the background tiles with `renderer.setEnabledLayers` and adding local animator drawables to the `"BackgroundOverlay"` layer.

---

## xStarbound / Asterbound / OpenStarbound bindings

The following bindings are available only on xStarbound, Asterbound and OpenStarbound. Some bindings are xStarbound-only.

#### `void` renderer.setPostProcessGroupEnabled(`String` group, `bool` enabled, [`bool` save])

Enables or disables a post process shader group. If save is true, this change is saved to configuration as well.

---

#### `bool` renderer.postProcessGroupEnabled(`String` group)

Returns true if the specified post process group is enabled.

---

#### `Json` renderer.postProcessGroups()

Returns every post process group. Identical to grabbing them from client.config with root.assetJson.

---

#### `Json` renderer.setEffectParameter(`String` effectName, `String` parameterName, `Json` value)

Sets the specified scriptable parameter for the specified shader effect to the provided value.
This is accessed from the shader as a uniform and must be defined in the effect's configuration.

A valid effect parameter may be of any one of the following types, as configured in the `$assets/client.config`:

- A boolean value (`bool`).
- A single 32-bit integer (`int` or `int32_t`).
- A single 32-bit floating-point value (`float`).
- An array of two 32-bit floating-point values (`Vec2F`).
- An array of three 32-bit floating-point values (`Vec3F`).
- An array of four 32-bit floating-point values (`Vec4F`).

Any value of a mismatched type is simply ignored.

---

#### `Json` renderer.getEffectParameter(`String` effectName, `String` parameterName)

Returns the specified scriptable parameter for the specified shader effect. Arrays are returned as JSON arrays.

---

#### `void` renderer.setTexture(`String` textureName, `Variant<Image, String>` value)

Sets the specified renderer texture to contain the specified image (either an `Image` userdata or an asset path string).

---

#### `void` renderer.setPostProcessLayerPasses(`String` layerName, `unsigned` passes)

Sets the number of passes for the specified post-process layer. This requires the layer to have a `"name"` key in `/client.config:postProcessLayers`.

---

#### `unsigned` renderer.framesSkipped()

> **This binding is available on xStarbound v4.8+ and OpenStarbound.**

Returns the number of frames skipped by the renderer since startup.

---

#### `void` renderer.setGlobalParameter(`String` parameterName, `Json` value)

> **This binding is only available on xStarbound v4.8+.**

Sets the specified scriptable global shader parameter to the provided value.
Unlike `renderer.setEffectParameter`, global parameters are automatically uploaded to **any** shader that declares a matching uniform without needing to list the parameter in the effect's `effectParameters`.

A valid global parameter may be of any one of the following types:

- A boolean value (`bool`).
- A single 32-bit integer (`int` or `int32_t`).
- A single 32-bit floating-point value (`float`).
- An array of two 32-bit floating-point values (`Vec2F`).
- An array of three 32-bit floating-point values (`Vec3F`).
- An array of four 32-bit floating-point values (`Vec4F`).

Any value of a mismatched type is simply ignored.

---

#### `Json` renderer.getGlobalParameter(`String` parameterName)

> **This binding is only available on xStarbound v4.8+.**

Returns the specified scriptable global shader parameter, or `nil` if unset. Vector values are returned as JSON arrays.

---

#### `void` renderer.reloadShaders()

> **This binding is only available on xStarbound v4.8+.**

Immediately reloads all renderer framebuffers, shader effects, and post-process layers from assets without reloading other game assets. Does not necessarily re-read changed shader configs or source files from disk if assets haven't been reloaded.

If you want to reload shaders from the chat box (say, while debugging them) and re-read modified files from disk, use `/reload` or `/hotreload`.

---

#### `String` renderer.currentEffect()

> **This binding is only available on xStarbound v4.8+.**

Returns the name of the shader effect currently bound for rendering (e.g., `"world"`, `"interface"`, or the name of an active post-process effect).

---

#### `Vec2U` renderer.screenSize()

> **This binding is only available on xStarbound v4.8+.**

Returns the current screen size used by the renderer in raw screen pixels.
