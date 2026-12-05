# Modular shaders on xStarbound

xStarbound's rebuilt shader engine adds compatibility with existing OpenStarbound post-process shader mods and extends the renderer beyond screen-space post-processing with **world-space shading**, **multi-stage render hooks**, **GPU world tile & light buffers**, **custom framebuffer formats/sizing/MRT**, **GLSL `#include` preprocessing**, and a **built-in path-traced global illumination pipeline** by Rebta. This documentation currently covers only the xStarbound-specific additions; see `$xSBassets/client.config.patch` for sample shader configs. Any parameters not explained below are OpenStarbound/Asterbound-style parameters.

---

## Available shader pipeline stages (`stage`)

Every entry in `/client.config:postProcessLayers` can declare an optional `"stage"` field (default: `"postWorld"`):

| Stage              | Execution Point                                                             | Typical Use Cases                                                |
| ------------------ | --------------------------------------------------------------------------- | ---------------------------------------------------------------- |
| `"lighting"`       | After world tile/light GPU buffers upload, before world geometry renders    | Custom path-traced GI, shadow maps, volumetric light fields      |
| `"preWorld"`       | After sky, stars, horizon, and orbiters; before parallax & tiles            | Sky atmosphere, sunsets, custom celestial/cloud shaders          |
| `"postParallax"`   | After distant parallax layers; before background props & background tiles   | Distant parallax depth-of-field blur, aerial perspective haze    |
| `"postBackground"` | After background tiles; before midground, entities, and liquids             | Cave depth haze, background wall atmospheric fog                 |
| `"postLiquid"`     | After liquids; before foreground tiles                                      | Water reflections, ripples, underwater caustics, refraction      |
| `"postForeground"` | After foreground tiles, entities, and front particles; before nametags/bars | Volumetric god-rays, world-space distortion, weather collisions  |
| `"postWorld"`      | After all world rendering; before UI (default)                              | fake HDR bloom, tone-mapping, CRT, color grading, screen effects |

In-world stages automatically restore the `"world"` shader and `"world"` framebuffer after executing. Each layer entry also supports two optional conditional execution keys:

- `"configFlag"`: Name of a boolean key in `xclient.config` (defaults to `true` if absent); the layer is skipped when `false`.
- `"onlyWhenGlobalTrue"`: Name of a global shader parameter (such as `"staticCacheDirty"`); the layer only runs on frames where that parameter evaluates to true/non-zero.

### OpenStarbound/Asterbound shader mod compatibility

Existing OpenStarbound/Asterbound post-process shader mods (such as Bott's Bloom or AR's Shaders Pack) work out of the box on xStarbound v5.0+:

- **`/rendering/opengl.config` patching**: Patches targeting `/rendering/opengl.config` are automatically merged into `/rendering/opengl20.config` at shader load time.
- **`"main"` framebuffer aliasing**: References to `"main"` in `frameBuffer`, `frameBufferTextures`, `blitFrameBuffer`, or `/rendering/opengl.config` patches automatically alias to `"world"`.
- **`"hdr"` framebuffer modes**: `"hdr": "FromSetting"`, `"Enabled"`, `"Disabled"`, and boolean values are supported natively on framebuffers (allocating `RGBA16F` when HDR is active and no explicit `"format"` is specified). This is only basic HDR framebuffer support; don't expect extra niceties.
- **Lazy double-buffering**: Effects that read from and write to the same framebuffer automatically allocate an alt attachment if `"double": true` wasn't declared.
- **Minimal `basic.vert`**: `/rendering/effects/basic.vert` is kept identical to OpenStarbound's minimal vertex shader (`gl_Position = vec4(vertexPosition, 0.0, 1.0);`) so existing screen-space shaders have zero overhead or varying mismatches.
- **Per-effect error isolation**: If an individual post-process effect fails to load or compile, xClient logs a warning and skips it instead of crashing startup.

---

## 2. Built-in world-space uniforms

Any shader (vertex or fragment) that declares any of the uniforms below receives them automatically every frame without listing them in `effectParameters`:

```glsl
uniform vec2 screenSize;            // Active render target size in pixels
uniform vec2 renderTargetSize;      // Same as active FBO size
uniform vec2 fullScreenSize;        // Full window size in pixels

uniform vec2 cameraWorldPosition;   // Camera center in world tile coordinates
uniform vec2 cameraWorldDelta;      // Wrapped camera displacement since previous frame
uniform float cameraPixelRatio;     // Current zoom level
uniform float tilePixels;           // Always 8.0

uniform vec2 worldScreenMin;        // Bottom-left viewport corner in world tiles
uniform vec2 worldScreenSize;       // Viewport width/height in world tiles
uniform vec2 prevWorldScreenMin;    // Previous frame bottom-left (unwrapped relative to current frame)
uniform vec2 prevWorldScreenSize;   // Previous frame viewport size in world tiles
uniform vec2 worldSize;             // World dimensions in tiles (X wraps horizontally)

uniform float worldTime;            // Continuous world time in seconds
uniform float time;                 // Alias of worldTime for OpenStarbound shader compatibility
uniform float timeOfDay;            // Normalized time of day [0, 1)
uniform float dayCycle;             // Sky cycle phase: 0=dawn, 1=noon, 2=dusk, 3=midnight
uniform float dayLevel;             // Daylight factor [0=midnight, 1=midday]
uniform float skyAlpha;             // Atmospheric sky opacity [0, 1]
uniform bool inSpace;               // True in orbit, warp, or atmosphereless worlds
uniform int frameIndex;             // Monotonically increasing frame counter
uniform float undergroundLevel;     // Surface/underground Y boundary in tiles
uniform vec3 environmentLight;      // Current sky ambient light RGB
uniform vec2 sunDirection;          // Normalized 2D vector pointing toward sun/moon
uniform vec3 sunColor;              // Directional sun/moon light color
uniform vec2 sunScreenUv;           // Exact screen-space UV of Starbound's rendered Sun orbiter
uniform float sunVisible;           // Smooth visibility of the Sun above/near horizon [0, 1]
uniform vec2 moonScreenUv;          // Exact screen-space UV of the primary visible Moon orbiter
uniform float moonVisible;          // 1.0 when a Moon orbiter is visible on screen, else 0.0

uniform vec2 tileGridOrigin;        // World tile coordinate of texel (0,0) in tile buffers
uniform vec2 tileGridSize;          // Size in tiles of the GPU tile buffers (viewport + 32-tile border)
uniform vec2 tileGridOriginDelta;   // Integer tile shift of tileGridOrigin since previous frame
uniform vec2 lightGridSize;         // Cluster grid dimensions (ceil(tileGridSize / 4)) for worldLightGrid
uniform int lightCount;             // Active dynamic lights uploaded to worldLights (0..128)
uniform int staticLightCount;       // Active static object lights uploaded to worldStaticLights (0..256)
uniform bool staticCacheDirty;      // True on frames when ptStaticDirect must be rebuilt

uniform bool fancyLightingEnabled;  // True when path-traced lighting is active
uniform bool hasTilePreview;        // True when Matter Manipulator / Paint Tool / placement tile previews are active
uniform bool monochromeLighting;    // True when monochrome lighting is enabled
uniform bool worldFullbright;       // True when world fullbright is enabled
uniform int renderLayer;            // Current world render layer ID
uniform int tileRenderLayer;        // 0 = non-tile/entities, 1 = background tiles, 2 = foreground/midground tiles
```

Fullscreen effects that only need screen coordinates should use `basic.vert` (kept minimal and compatible with existing OpenStarbound post-process shaders). Fullscreen effects that want world-space UVs and tile coordinates should use `worldspace.vert`, which provides:

```glsl
in vec2 fragmentUv;            // Normalized [0, 1] viewport UV
in vec2 fragmentWorldPosition; // Continuous world position in tile coordinates
```

And `world.vert` passes both `fragmentScreenUv` and `fragmentWorldPosition` into `world.frag`.

---

## GPU world-space data textures

Declared in `/rendering/opengl20.config` and updated every frame:

- **`worldTileOptical`** (`RGBA32F`, `tileGridSize`):
  - `RGB`: Per-wavelength Beer-Lambert absorption `sigma = (sigmaR, sigmaG, sigmaB)` per tile.
  - `A`: Optical class:
    - `0.0` = empty air
    - `(0.0, 0.25]` = liquid (water, poison, lava, slime liquid, etc.)
    - `(0.25, 0.70]` = translucent/semi-transparent solid (glass, stained glass, slime, jelly, ice, crystal, windows, bars)
    - `[0.70, 1.0]` = opaque solid block
- **`worldTileAlbedo`** (`RGBA8`, `tileGridSize`):
  - `RGB`: Foreground tile (or liquid) surface albedo, including biome `hueShift` and paint tool `colorVariant`.
  - `A`: Surface bounce reflectivity / scatter factor `[0, 1]`.
- **`worldTileBackground`** (`RGBA8`, `tileGridSize`):
  - `RGB`: Background wall albedo (hue-shifted & painted).
  - `A`: Background wall opacity (`0.0` = open sky, `0.35` = tinted glass window, `1.0` = solid wall).
- **`worldTileEmission`** (`RGBA32F`, `tileGridSize`):
  - `RGB`: Tile & liquid radiant light emission.
  - `A`: Liquid fill level `[0, 1]`.
- **`worldTileShape`** (`RGBA8`, `tileGridSize`):
  - `R`: Foreground 8-bit sloped corner cut bitmask (`slopeUL/UR/LL/LR` + `outerCornerUL/UR/LL/LR`).
  - `G`: Background 8-bit sloped corner cut bitmask.
  - `B`: Per-tile surface specularity `[0, 1]` (used by per-pixel normal relief & specular shading).
  - `A`: 8-bit 4-way same-material tile connectivity bitmask (bits 0..3 = foreground L/R/D/U, bits 4..7 = background L/R/D/U; used for seamless connected-tile normal mapping).
- **`worldTilePreview`** (`RGBA8`, `tileGridSize`, linear-filtered, uploaded only when `hasTilePreview == true`):
  - `RGB`: Tool preview highlight tint color (Matter Manipulator, Paint Tool, background block placement).
  - `A`: `1.0` on highlighted preview tiles, `0.0` elsewhere.
- **`worldLights`** (`RGBA32F`, `4 x max(1, lightCount)`):
  - Dynamic lights (moving entities, flickering torches, particles, and active lights not promoted to the static cache):
  - `texelFetch(worldLights, ivec2(0, i), 0)`: `(gridPos.x, gridPos.y, radius, flags)` (`0=Spread, 1=Point, 2=PointAsSpread, 3=Particle`)
  - `texelFetch(worldLights, ivec2(1, i), 0)`: `(color.r, color.g, color.b, maxIntensity)`
  - `texelFetch(worldLights, ivec2(2, i), 0)`: `(beamDir.x, beamDir.y, pointBeam, beamAmbience)`
  - `texelFetch(worldLights, ivec2(3, i), 0)`: `(emitterRadius, falloffPower, areaHalf.x, areaHalf.y)` (`areaHalf > 0` indicates a coalesced extended area emitter box centered at `gridPos`)
- **`worldStaticLights`** (`RGBA32F`, `4 x max(1, staticLightCount)`):
  - Static lights emitted by stationary world `Object` entities that have remained unchanged for at least 2 frames; uses the exact same 4-texel-per-light layout as `worldLights` and feeds the world-locked `ptStaticDirect` cache.
- **`worldLightGrid`** (`RGBA32F`, `(lightGridSize.x * 4) x lightGridSize.y`):
  - 4×4-tile spatial acceleration grid storing up to 16 dominant `worldLights` indices per cluster (`-1.0` sentinel for empty slots); bits `0..7` store the light index and bits `8..15` store an 8-neighbor open-air eviction mask (L, R, D, U, LL, LR, UL, UR) for seamless cluster-border fade-out:
  - `texelFetch(worldLightGrid, ivec2(cx * 4 + 0..3, cy), 0)`: packed light slots `0..15`

---

## GLSL `#include`, `#define`, Blend Modes, and framebuffer options

### `#include` and `defines`

Any shader loaded by `loadEffectConfig` supports recursive `#include "/path/to/file.glsl"` (or relative paths) and an optional `"defines"` object in the effect `.config`:

```glsl
#version 140
#include "/rendering/lib/worldspace.glsl"
```

```json
{
  "blendMode": "replace",
  "defines": { "MY_MODE": 2, "USE_CAUSTICS": true }
}
```

Supported `"blendMode"` values: `"alpha"` (default), `"additive"`, `"additiveRaw"`, `"multiply"`, `"replace"`.

### Framebuffer Options (`/rendering/opengl20.config`)

```json
"myWorldBuffer" : {
  "sizeMode" : "tileGrid",        // "screen" (default), "fixed", or "tileGrid"
  "sizeDiv" : 2,                  // used when sizeMode == "screen"
  "sizeMul" : 1,                  // used when sizeMode == "tileGrid"
  "format" : "RGBA16F",           // RGB8, RGBA8, R16F, RG16F, RGB16F, RGBA16F, R32F, RG32F, RGB32F, RGBA32F
  "double" : true,                // ping-pong double-buffering for temporal / multi-pass effects
  "clear" : false,                // preserve previous frame contents across frames
  "allowMultisample" : false,     // keep as sampler2D even when Super-Sampled AA is enabled
  "attachments" : [               // optional Multiple Render Targets (MRT)
    { "format" : "RGBA16F" },
    { "format" : "RG16F" }
  ]
}
```

When an effect samples an MSAA framebuffer (like `"world"`) via `frameBufferTextures`, the renderer automatically resolves MSAA to a `sampler2D` texture.

---

## Custom optical material properties for mods

Mods can customize how light penetrates, tints, and bounces off any block or liquid by:

1. Patching `/rendering/optical_materials.config` (`classes`, `materials`, `liquids`), **or**
2. Embedding `"opticalProperties"` directly inside any `.material` or `.liquid` asset:

```json
"opticalProperties" : {
  "absorption" : [0.75, 0.18, 0.88],
  "albedo" : [0.35, 0.90, 0.42],
  "opticalClass" : 0.48,
  "reflectivity" : 0.72,
  "specularity" : 0.65,
  "chromaticTransmission" : true
}
```

---

## Shader menu parameters (`/client.config:postProcessGroups`)

In addition to OpenStarbound's `"slider"` and `"select"` parameter types, xStarbound's **Shaders** menu supports:

- **`"checkbox"` / `"toggle"`**: Boolean toggle rendered as a standard checkbox (`0`/`1` or `false`/`true`).
- **`"configKey"`** (group-level): Optional `xclient.config` boolean key synchronized with the group's enabled toggle (used by `fancyLighting` → `"pathTracedLighting"`).

---

## Built-in path-traced lighting (via a spectral global illumination pipeline)

The new lighting system by @Rebta, using LLM-generated code. Controlled by `"pathTracedLighting"` (default `false`, synced with **Graphics → PATH-TRACED LIGHT** and **Shaders → Path-Traced GI**). Falls back to retail lighting when disabled. An overview of the rendering stages used by the new pipeline (especially for maintainers and modders):

1. **`lighting` stage**:
   - `pt_static` _(conditional via `"onlyWhenGlobalTrue": "staticCacheDirty"`)_: World-locked 4× tile-resolution static direct light cache (`ptStaticDirect`) for stationary `Object` lights; zero static DDA ray cost on steady frames, rebuilt only when the 16-tile snapped grid shifts, world tiles/static lights change, or relevant shader sliders change. Independently toggleable between full DDA and simplified occlusion (`ptSimplifiedStaticLighting`).
   - `pt_direct`: Tile-grid dynamic direct lighting + multi-bounce GI cache (`ptDirect` MRT) compositing cached `ptStaticDirect` with dynamic lights (configurable via `ptSimplifiedLighting`, plus optional soft-max `ptPreventOverlighting` to stop clustered light sources from blowing out) and far-field enclosure bounce (`ptGiReach`).
   - `pt_trace`: 1/3-res Beer-Lambert spectral path tracer with window diffusion, enclosure bounce reach (`ptGiReach`), and sloped tile geometry.
   - `pt_temporal`: World-space reprojection & YCoCg variance clamping.
   - `pt_denoise`: Edge-preserving cross-bilateral filter.
2. **`preWorld` stage**: `sky_atmo` (Rayleigh/Mie sunset & sunrise scattering, daytime fake HDR sky glow, and Moon halo locked onto Starbound's real orbiters).
3. **`postParallax` stage**: `bg_depth` (depth-of-field blur strictly on distant parallax & sky layers, keeping background props & wall tiles pixel-crisp).
4. **`world` shader**: Bicubic `ptLightMap` sampling + per-pixel normal-map relief & material-aware specular highlights.
5. **`postWorld` stage**: `pt_shafts` (1/3-res hybrid world-space window/cave/Snell-refracted underwater shafts with angle-independent calm dust drift, configurable `ptShaftLength`, and sky-gated solar crepuscular god rays) → `pt_post` (gentle peripheral edge blur, dual-ring fake HDR bloom, full-res masked light-shaft compositing, and soft filmic tone-mapping).
