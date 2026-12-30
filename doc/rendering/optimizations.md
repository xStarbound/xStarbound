# Renderer optimizations on xStarbound

xStarbound includes a set of renderer changes aimed at reducing GPU fill rate, texture uploads, and framebuffer traffic, especially on low-end devices. They mostly change how the client submits rendering work.

Most changes are automatic and enabled by default, some of them are (currently) automatically disabled if using xShade. The only opt-in feature is the background tile cache (`tileBackgroundCache`). Every setting below is optional and read from `xclient.config`; omitted keys use the stated default. Keys can be edited in the file or changed in-game with `/setclientconfig <key> <value>`.

## Renderer and framebuffers

- **Lazy framebuffer clears**: Framebuffers are cleared the first time they are used in a frame, rather than all at once at frame start. Unused buffers, unused double-buffer attachments, and the default framebuffer when a fullscreen blit overwrites it are not cleared at all. Framebuffer definitions in `/rendering/opengl20.config` can also set `clearColor` and `sizeMargin` (extra pixels around a screen-sized buffer).
- **Direct-to-screen world rendering**: When no post-process layer is active, the world is rendered straight to the screen instead of into the `world` framebuffer and copied back. Opaque full-screen cinematics use the same path, and mark `world` as already presented so the interface pass does not copy a stale frame.
- **Runtime world precision reduction**: Plain `RGBA16F` framebuffers without attachments or an explicit `hdr` option can be switched to `RGBA8` when 16-bit output is not needed. By default the `world` buffer is 8-bit under classic lighting and 16-bit under xShade (`pathTracedLighting`), which roughly halves the bandwidth spent blending the many fullscreen layers in the classic path.
- **No blending for opaque layers**: `renderBuffer(..., replace)` and a temporary blend-mode override can draw fully opaque geometry without reading the destination. Tile quads, fully opaque sky gradients, and opaque fullscreen cinematic images use this. Two blend modes were added for internal effects: `alphaAccumulate` (premultiplied colour and coverage accumulation into a transparent buffer) and `preMultiplied`.
- **Effect state reuse and explicit clears**: The soft particle effects and the background tile cache copy parameters and textures from the active `world` effect with `copyEffectState`. The particle buffers and the tile cache are cleared with `clearFrameBuffer` because their framebuffer definitions turn automatic clears off. The debris effects are unlit and use their own minimal shaders, so they need neither.
- **Texture upload skipping**: Effect textures and shared textures are not re-uploaded when the image data is unchanged. Images larger than 256 pixels on either side bypass the shared texture atlas instead of being copied into it.
- **Image trimming**: World drawables outside the screen are culled, and drawables are drawn using only the non-empty bounds or grid cells of their images, with a filtering margin. The same image-cell trimming is used for cinematic drawables. Uninspectable or non-alpha images fall back to the full quad.
- **Classic light map shortcuts**: The classic world shader uses one hardware-bilinear light map tap instead of a four-tap bicubic lookup, skips the tile light map entirely unless a placement preview is active, skips light map sampling for pure black geometry, and skips colour-adjustment math when all adjustment parameters are neutral. The tile light map stays a 1x1 empty image unless a placement preview actually needs it.

| Key | Type | Default | Description |
| --- | --- | --- | --- |
| `hdrWorldBuffer` | bool | `pathTracedLighting` | Override whether the `world` framebuffer is allocated as 16-bit float. `true` forces HDR, `false` forces 8-bit. Only applies to the stock `world` framebuffer (plain `RGBA16F`, without attachments or an explicit `hdr` option). |

## Tiles and background walls

Several tile optimizations reduce overdraw and blending while producing the same picture:

- **`tileTrim`** crops each terrain tile quad to the non-transparent texels of its texture rectangle. Empty margins are removed, and large sparse pieces are split into cell rectangles, always keeping a margin so bilinear filtering looks the same. Toggling it clears cached terrain chunks.
- **`tileOpaqueSplit`** splits each z-level's tile quads into a fully opaque pass drawn without blending and a blended pass drawn afterwards. A quad only counts as opaque when its texels are fully opaque and its filtering border cannot sample partial alpha. Toggling it clears cached terrain chunks.
- **`darkTrim`** replaces fully opaque background walls in cells where the classic light map is completely zero with opaque black cells, without drawing the wall quads. This also lets parallax, sky, and orbiters skip those cells. It is disabled by xShade, fullbright, world colour adjustments, a non-positive `lightMapMultiplier`, an active tile placement light preview, or a non-classic/unavailable light map.
- Adjacent liquid quads of the same liquid are merged into larger rectangles, reducing primitive and draw-call count without changing the result.

### Background tile cache

`tileBackgroundCache` (disabled by default) draws the background wall layer once into a screen-sized offscreen buffer with a 128-pixel margin on every side, then reuses it on later frames.

- The cached buffer stores the unlit background walls in z-order using premultiplied alpha. Each frame it is composited over the world with the current classic light map and tile light map (used by placement previews), so lighting changes do not require a redraw.
- While the camera stays within the margin, moves in whole screen pixels, keeps the same chunks, scale, and screen size, the cached buffer is reused with a shifted sample. The world client also requests the extra margin in tiles so those offscreen chunks exist in the render data.
- A rebuild is needed after leaving the margin, changing chunks (tiles edited or streamed in), zooming, or resizing the screen. The larger buffer is not rebuilt every frame during rapid movement or continuous changes: if the view is not still, it waits until the same scale has been maintained for at least four frames without a rebuild; otherwise background walls are drawn directly until caching is worthwhile.
- It requires classic lighting (disabled with xShade or fullbright), no world colour adjustments, a positive `lightMapMultiplier`, the internal `world_tile_cache` and `tile_cache_composite` effects, and the stock world shader. If a cached background chunk contains fullbright texels, that frame falls back to drawing background walls directly.

| Key | Type | Default | Description |
| --- | --- | --- | --- |
| `tileBackgroundCache` | bool | `false` | Cache the background wall layer in an offscreen buffer. Enable with `/setclientconfig tileBackgroundCache true` or in `xclient.config`. |
| `tileOpaqueSplit` | bool | `true` | Draw fully opaque tile quads without blending. |
| `tileTrim` | bool | `true` | Crop terrain tile quads to their non-transparent texels. |
| `darkTrim` | bool | `true` | Replace opaque background walls in fully dark cells with opaque black cells. |

## Parallax, sky, and orbiters

- **`parallaxTrim`** crops parallax layers, planet horizon layers, orbiters, and debris sprites to their non-transparent bounds/cells, with a filtering margin. It also enables tile-coverage rectangles so parallax, sky, stars, orbiters, and sun rays only draw in screen areas not covered by opaque tiles or dark trimmed walls. Opaque texels in the frontmost texture of a parallax layer are used to clip parallax layers behind it and to skip sky pixels behind it. Disabling `parallaxTrim` turns off these trimming and occlusion shortcuts.
- **`skyParallaxOcclusion`** uses the planned opaque parallax areas to avoid drawing sky, stars, orbiters, and sun rays where parallax will cover them, and skips the whole sky block if opaque parallax covers the screen. It requires `parallaxTrim`, classic lighting, and no active `preWorld` post-process layer (such shaders read the sky pixels behind the parallax). Very fragmented visible areas fall back to not using parallax occlusion for the sky.
- **`parallaxFastShader`** draws parallax quads that do not use a light map with the lighter `world_parallax` effect instead of `world.frag`. If any visible parallax quad in the frame needs the light map, or the effect is unavailable, the frame falls back to `world`.
- **`orbiterClip`** limits non-Sun orbiter sprites to the screen areas where the sky remains visible when opaque tiles or parallax hide most of the sky (at most 75% of the screen visible, covered by up to 32 clip rectangles). Clipping is done by splitting the sprite quads, so orbiters stay in one batch and in their original order. The Sun and its rays use their own visibility clipping.
- Sun rays use a dedicated lighter `world_rays` effect when available, and rays/triangles that contribute nothing are skipped. Fully transparent sky gradients are not drawn, and a fully opaque sky gradient uses the replace blend mode.

| Key | Type | Default | Description |
| --- | --- | --- | --- |
| `parallaxTrim` | bool | `true` | Trim transparent image bounds/cells and enable tile/parallax occlusion shortcuts. Also applies to the title screen. |
| `parallaxFastShader` | bool | `true` | Draw unlit parallax with `world_parallax`. Requires classic lighting and the stock world shader. |
| `skyParallaxOcclusion` | bool | `true` | Skip sky/stars/orbiters/rays covered by opaque parallax. Requires `parallaxTrim` and classic lighting. |
| `orbiterClip` | bool | `true` | Clip non-Sun orbiter sprites to visible sky areas when most of the sky is hidden. |

## Space debris

Space debris is the pile of large, sometimes very soft sprites drawn in orbital skies. When magnified enough on screen, it is drawn into a smaller framebuffer and blended over the world in a single composite pass.

- **`debrisHalfRes`** is the master switch for reduced-resolution debris: setting it to `false` disables half-, quarter-, and eighth-resolution debris together. With it enabled, the renderer tries eighth, then quarter, then half resolution, choosing the first enabled level whose `MinRatio` is met. If none is met, or the needed effects fail to load, debris is drawn at full resolution.
- The minimum ratios compare against the debris view ratio, which already accounts for screen height and zoom. The defaults are all `1.0`, so eighth resolution is used from a view ratio of `1.0` upward unless it is disabled or given a higher ratio. `debrisHalfResMinRatio` only matters when it is the half-resolution level being considered.
- Debris images are inspected in 16x16 texel cells. Cells with a colour or alpha step larger than `debrisSharpThreshold` between neighboring texels are considered hard-edged and drawn in a second pass at full resolution after the reduced-resolution composite, avoiding shimmer in thin stars or pixel-art detail. Soft cells stay in the reduced pass. If sharp cells are too fragmented, the whole image is drawn at full resolution instead. Images that cannot be inspected are also drawn at full resolution when the reduced buffer is active.
- Reduced-resolution debris is disabled under xShade. The title screen applies the resolution switches and ratios too, but keeps the default `debrisSharpThreshold` of `64`.

| Key | Type | Default | Description |
| --- | --- | --- | --- |
| `debrisHalfRes` | bool | `true` | Master switch for all reduced-resolution debris levels. |
| `debrisHalfResMinRatio` | float | `1.0` | Minimum debris view ratio for half resolution. |
| `debrisQuarterRes` | bool | `true` | Allow quarter-resolution debris (when `debrisHalfRes` is enabled). |
| `debrisQuarterResMinRatio` | float | `1.0` | Minimum debris view ratio for quarter resolution. |
| `debrisEighthRes` | bool | `true` | Allow eighth-resolution debris (when `debrisHalfRes` is enabled). |
| `debrisEighthResMinRatio` | float | `1.0` | Minimum debris view ratio for eighth resolution. |
| `debrisSharpThreshold` | int | `64` | Per-texel colour/alpha step (1 to 255) above which debris cells are drawn at full resolution. |

## Soft particles

Large soft particle images (fog, dust, glows) and large flat ember/streak quads can cover the screen many times. Each particle layer (back, middle, front) collects its soft items and draws them into a reduced-resolution particle buffer, then blends the result over the world once. Items before the first soft particle are drawn normally, soft items go into the reduced pass, and sharp items after the first soft item are drawn afterwards at full resolution so they stay crisp.

An image is treated as soft when it is at least 64x64 pixels and the number of right/down texel transitions exceeding `softParticlesSharpThreshold` in any premultiplied colour or alpha channel is at most `softParticlesMaxHardPercent` percent of its non-transparent texel count. Flat ember quads and streaks are classified by their on-screen size. The reduced pass only starts when the layer's total soft area is at least `softParticlesMinScreens` of the screen area; otherwise everything is drawn at full resolution. If the effect/framebuffer or effect-state copy fails, the layer also falls back to full resolution.

`softParticlesDiv` selects quarter resolution with `4` (or any value other than `2`) and half resolution with `2`. Before drawing into the reduced buffer, the renderer copies the current `world` effect state, including the light map, colour adjustments, and fullbright state, and scales the light map coordinates for the smaller buffer. Soft particles are disabled under xShade.

| Key | Type | Default | Description |
| --- | --- | --- | --- |
| `softParticles` | bool | `true` | Draw large soft particle images and quads through reduced-resolution passes. |
| `softParticlesDiv` | int | `4` | Buffer divisor: `2` for half resolution, anything else for quarter resolution. |
| `softParticlesMinScreens` | float | `0.5` | Minimum total soft area in a particle layer, as a fraction of the screen area, before the reduced pass is used. |
| `softParticlesMinPixels` | float | `24.0` | Minimum on-screen size in pixels (minimum image dimension, ember side, or streak length) for a soft item to enter the reduced pass. Streaks must also be at least `2 * softParticlesDiv` pixels wide. |
| `softParticlesSharpThreshold` | int | `64` | Per-texel colour/alpha step (1 to 255) counted as hard when classifying soft images. |
| `softParticlesMaxHardPercent` | float | `3.0` | Maximum percentage of non-transparent texels whose neighboring texel transitions may exceed the sharp threshold for an image to be soft. |

## Cinematics and title screen

- Cinematic images are trimmed to their non-empty texels. A fully opaque cinematic image that covers the whole window is drawn with the replace blend mode instead of blending over whatever was behind it.
- **`cinematicSkipsWorld`** skips rendering the world and post-processing while a cinematic covers the whole screen opaquely (an opaque background color outside its fades, or an opaque image covering the window). The renderer leaves the same state as a direct-to-screen world frame so the interface pass does not copy a stale world buffer over the cinematic. Set it to `false` to keep rendering the world behind cinematics.
- The title screen has its own environment painter and applies `parallaxTrim` and the debris resolution switches/ratios to its backdrop, matching the in-world sky rendering. World-only options such as tile cache, dark trim, sky occlusion, fast parallax shader, soft particles, and `hdrWorldBuffer` do not apply to the title screen.

| Key | Type | Default | Description |
| --- | --- | --- | --- |
| `cinematicSkipsWorld` | bool | `true` | Skip world and post-processing frames hidden behind a fully opaque cinematic. |

## Automatic fallbacks

The renderer never forces an optimization when its assumptions do not hold:

| Condition | Effect |
| --- | --- |
| xShade (`pathTracedLighting: true`) | Disables `tileBackgroundCache`, `darkTrim`, `skyParallaxOcclusion`, `parallaxFastShader`, reduced-resolution debris, and `softParticles`. `hdrWorldBuffer` defaults to `true`. `tileTrim`, `tileOpaqueSplit`, `parallaxTrim`, `orbiterClip`, and cinematic optimizations still apply. |
| World fullbright or nonzero world colour adjustments | Disables `tileBackgroundCache` and `darkTrim`. |
| A mod overrides or patches `/rendering/effects/world.config`, `world.vert`, or `world.frag` | Disables `tileBackgroundCache` and `parallaxFastShader` and logs an informational message. |
| Missing or failed internal effect/framebuffer | Tile cache falls back to direct background drawing; debris and particles fall back to full resolution; parallax and sun rays fall back to the normal `world` shader. |
| Active `preWorld` post-process layer | Suspends `skyParallaxOcclusion` so the shader can still read the sky pixels. |
| Tile placement light preview active, light map unavailable or not classic, or non-positive `lightMapMultiplier` | Disables `darkTrim`; `tileBackgroundCache` also requires a positive `lightMapMultiplier`. |
| Cached background region contains fullbright texels | `tileBackgroundCache` draws background walls directly for that frame. |
