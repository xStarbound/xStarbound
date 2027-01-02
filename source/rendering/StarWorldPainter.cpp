#include "StarWorldPainter.hpp"
#include "StarAnimation.hpp"
#include "StarAssets.hpp"
#include "StarConfiguration.hpp"
#include "StarJson.hpp"
#include "StarJsonExtra.hpp"
#include "StarRoot.hpp"

namespace Star {

WorldPainter::WorldPainter() {
  m_assets = Root::singleton().assets();

  m_camera.setScreenSize({800, 600});
  m_camera.setCenterWorldPosition(Vec2F());
  m_camera.setPixelRatio(clamp(Root::singleton().configuration()->get("zoomLevel").toFloat(), 0.25f, 100.0f));

  m_enabledLayers = WorldPainter::EnabledLayers();
  m_fullbrightOverride = false;
  m_tileRenderDirectives = TilePainter::TilePainterDirectives();
  m_overlayRenderDirectives = {Directives(), Directives(), Directives()};

  m_highlightConfig = m_assets->json("/highlights.config");
  for (auto p : m_highlightConfig.get("highlightDirectives").iterateObject())
    m_highlightDirectives.set(EntityHighlightEffectTypeNames.getLeft(p.first), {p.second.getString("underlay", ""), p.second.getString("overlay", "")});

  m_entityBarOffset = jsonToVec2F(m_assets->json("/rendering.config:entityBarOffset"));
  m_entityBarSpacing = jsonToVec2F(m_assets->json("/rendering.config:entityBarSpacing"));
  m_entityBarSize = jsonToVec2F(m_assets->json("/rendering.config:entityBarSize"));
  m_entityBarIconOffset = jsonToVec2F(m_assets->json("/rendering.config:entityBarIconOffset"));
  m_preloadTextureChance = m_assets->json("/rendering.config:preloadTextureChance").toFloat();
}

void WorldPainter::renderInit(RendererPtr renderer) {
  m_assets = Root::singleton().assets();

  m_enabledLayers = WorldPainter::EnabledLayers();
  m_fullbrightOverride = false;
  m_tileRenderDirectives = TilePainter::TilePainterDirectives();
  m_overlayRenderDirectives = {Directives(), Directives(), Directives()};

  m_renderer = std::move(renderer);
  auto textureGroup = m_renderer->createTextureGroup(TextureGroupSize::Large);
  m_textPainter = make_shared<TextPainter>(m_renderer, textureGroup);
  m_tilePainter = make_shared<TilePainter>(m_renderer);
  m_drawablePainter = make_shared<DrawablePainter>(m_renderer, make_shared<AssetTextureGroup>(textureGroup));
  m_environmentPainter = make_shared<EnvironmentPainter>(m_renderer);
}

void WorldPainter::setCameraPosition(WorldGeometry const& geometry, Vec2F const& position) {
  m_camera.setWorldGeometry(geometry);
  m_camera.setCenterWorldPosition(position);
}

WorldCamera& WorldPainter::camera() {
  return m_camera;
}

unsigned WorldPainter::backgroundCacheMarginTiles() const {
  return m_tilePainter && m_tileRenderDirectives.terrainLayers.background.empty() ? m_tilePainter->backgroundCacheMarginTiles(m_camera) : 0;
}

bool WorldPainter::stockWorldShader() {
  if (!m_stockWorldShader) {
    // The background cache and the parallax use their own versions of the world shader, so a mod that
    // replaces or patches that shader would not show on them.
    String const reference = "/rendering/effects/world_tile_cache.config";
    m_stockWorldShader = m_assets->assetExists(reference);
    if (!*m_stockWorldShader)
      return false;
    String stockSource = m_assets->assetSource(reference);
    for (String const path : {"/rendering/effects/world.config", "/rendering/effects/world.vert", "/rendering/effects/world.frag"}) {
      if (m_assets->assetSource(path) != stockSource || !m_assets->assetPatchSources(path).empty()) {
        Logger::info("Background tile cache and parallax shader: off, a mod changes '{}'", path);
        m_stockWorldShader = false;
        break;
      }
    }
  }
  return *m_stockWorldShader;
}

void WorldPainter::invalidateBackgroundCache() {
  m_stockWorldShader.reset();
  if (m_tilePainter)
    m_tilePainter->invalidateBackgroundCache();
}

void WorldPainter::update(float dt) {
  m_environmentPainter->update(dt);
}

void WorldPainter::setEnabledRenderLayers(Json const& renderLayerChanges) {
  auto& el = m_enabledLayers;
  if (renderLayerChanges.isType(Json::Type::Object)) {
    el.stars = renderLayerChanges.optBool("stars").value(el.stars);
    el.debrisFields = renderLayerChanges.optBool("debrisFields").value(el.debrisFields);
    el.backOrbiters = renderLayerChanges.optBool("backOrbiters").value(el.backOrbiters);
    el.planetHorizon = renderLayerChanges.optBool("planetHorizon").value(el.planetHorizon);
    el.sky = renderLayerChanges.optBool("sky").value(el.sky);
    el.frontOrbiters = renderLayerChanges.optBool("frontOrbiters").value(el.frontOrbiters);
    el.parallax = renderLayerChanges.optBool("parallax").value(el.parallax);
    el.entities = renderLayerChanges.optBool("entities").value(el.entities);
    el.backgroundOverlays = renderLayerChanges.optBool("backgroundOverlays").value(el.backgroundOverlays);
    el.backgroundTiles = renderLayerChanges.optBool("backgroundTiles").value(el.backgroundTiles);
    el.midgroundTiles = renderLayerChanges.optBool("midgroundTiles").value(el.midgroundTiles);
    el.particles = renderLayerChanges.optBool("particles").value(el.particles);
    el.liquids = renderLayerChanges.optBool("liquids").value(el.liquids);
    el.foregroundTiles = renderLayerChanges.optBool("foregroundTiles").value(el.foregroundTiles);
    el.overlays = renderLayerChanges.optBool("overlays").value(el.overlays);
    el.nametags = renderLayerChanges.optBool("nametags").value(el.nametags);
    el.bars = renderLayerChanges.optBool("bars").value(el.bars);
  } else if (renderLayerChanges.isNull()) {
    el = EnabledLayers(); // FezzedOne: Should set everything back to defaults.
  }
}

JsonObject WorldPainter::enabledRenderLayers() const {
  return JsonObject{
      {"stars", m_enabledLayers.stars},
      {"debrisFields", m_enabledLayers.debrisFields},
      {"backOrbiters", m_enabledLayers.backOrbiters},
      {"planetHorizon", m_enabledLayers.planetHorizon},
      {"sky", m_enabledLayers.sky},
      {"frontOrbiters", m_enabledLayers.frontOrbiters},
      {"parallax", m_enabledLayers.parallax},
      {"entities", m_enabledLayers.entities},
      {"backgroundOverlays", m_enabledLayers.backgroundOverlays},
      {"backgroundTiles", m_enabledLayers.backgroundTiles},
      {"midgroundTiles", m_enabledLayers.midgroundTiles},
      {"particles", m_enabledLayers.particles},
      {"liquids", m_enabledLayers.liquids},
      {"foregroundTiles", m_enabledLayers.foregroundTiles},
      {"overlays", m_enabledLayers.overlays},
      {"nametags", m_enabledLayers.nametags},
      {"bars", m_enabledLayers.bars},
  };
}

void WorldPainter::fullbrightOverride(bool override) {
  m_fullbrightOverride = override;
}

bool WorldPainter::isFullbright() const {
  return m_fullbrightOverride;
}

void WorldPainter::setTileRenderDirectives(Json const& newDirectives) {
  if (newDirectives.isType(Json::Type::Object)) {
    bool shouldFlush = false;
    String liquids = newDirectives.optString("liquids").value(m_tileRenderDirectives.liquids);
    shouldFlush |= liquids != m_tileRenderDirectives.liquids;
    m_tileRenderDirectives.liquids = std::move(liquids);
    String backgroundOverlays = newDirectives.optString("backgroundOverlays").value(m_overlayRenderDirectives.backgroundOverlays.string());
    m_overlayRenderDirectives.backgroundOverlays = std::move(Directives(backgroundOverlays));
    String background = newDirectives.optString("background").value(m_tileRenderDirectives.terrainLayers.background);
    shouldFlush |= background != m_tileRenderDirectives.terrainLayers.background;
    m_tileRenderDirectives.terrainLayers.background = std::move(background);
    String midground = newDirectives.optString("midground").value(m_tileRenderDirectives.terrainLayers.midground);
    shouldFlush |= midground != m_tileRenderDirectives.terrainLayers.midground;
    m_tileRenderDirectives.terrainLayers.midground = std::move(midground);
    String foreground = newDirectives.optString("foreground").value(m_tileRenderDirectives.terrainLayers.foreground);
    shouldFlush |= foreground != m_tileRenderDirectives.terrainLayers.foreground;
    m_tileRenderDirectives.terrainLayers.foreground = std::move(foreground);
    String foregroundOverlays = newDirectives.optString("foregroundOverlays").value(m_overlayRenderDirectives.foregroundOverlays.string());
    m_overlayRenderDirectives.foregroundOverlays = std::move(Directives(foregroundOverlays));
    String bars = newDirectives.optString("bars").value(m_overlayRenderDirectives.bars.string());
    m_overlayRenderDirectives.bars = std::move(Directives(bars));
    String particles = newDirectives.optString("particles").value(m_overlayRenderDirectives.particles.string());
    m_overlayRenderDirectives.particles = std::move(Directives(particles));
    if (m_tilePainter && shouldFlush)
      m_tilePainter->flushCaches(m_tileRenderDirectives.liquids);
  } else if (newDirectives.isNull()) {
    m_tileRenderDirectives = TilePainter::TilePainterDirectives();
    m_overlayRenderDirectives = {Directives(), Directives(), Directives(), Directives(), Directives()};
    if (m_tilePainter) m_tilePainter->flushCaches(m_tileRenderDirectives.liquids);
  }
}

JsonObject WorldPainter::tileRenderDirectives() const {
  return JsonObject{
      {"liquids", m_tileRenderDirectives.liquids},
      {"backgroundOverlays", m_overlayRenderDirectives.backgroundOverlays.string()},
      {"background", m_tileRenderDirectives.terrainLayers.background},
      {"midground", m_tileRenderDirectives.terrainLayers.midground},
      {"foreground", m_tileRenderDirectives.terrainLayers.foreground},
      {"foregroundOverlays", m_overlayRenderDirectives.foregroundOverlays.string()},
      {"bars", m_overlayRenderDirectives.bars.string()},
      {"particles", m_overlayRenderDirectives.particles.string()},
  };
}

void WorldPainter::render(WorldRenderData& renderData, function<void()> lightWaiter, Maybe<Vec3F> const& lightMultiplier, Array<Vec3F, 6> const& shaderParameters, function<void(RenderStage)> stageCallback) {
  auto& el = m_enabledLayers;

  m_camera.setScreenSize(m_renderer->screenSize());
  m_camera.setTargetPixelRatio(clamp(Root::singleton().configuration()->get("zoomLevel").toFloat(), 0.25f, 100.0f));

  m_assets = Root::singleton().assets();
  auto configuration = Root::singleton().configuration();
  bool fancyLighting = configuration->get("pathTracedLighting").optBool().value(false);
  bool monochromeLighting = configuration->get("monochromeLighting").optBool().value(false);

  // Large soft particle images (weather dust, fog, glows) cover the screen many times and cost a lot of
  // fill rate. Draw them into a smaller buffer and blend it over the world in one pass per layer.
  // Quarter resolution is the default: at a sixteenth of the area the fill cost is minimal and the
  // soft images still look the same. Set softParticlesDiv to 2 to use half resolution instead.
  m_softParticlesAllowed = configuration->get("softParticles").optBool().value(true) && !fancyLighting;
  m_softParticleDiv = configuration->get("softParticlesDiv").optInt().value(4) == 2 ? 2 : 4;
  m_softParticleMinScreens = configuration->get("softParticlesMinScreens").optFloat().value(0.5f);
  m_softParticleMinPixels = configuration->get("softParticlesMinPixels").optFloat().value(24.0f);
  if (m_drawablePainter)
    m_drawablePainter->setSoftImageCriteria(configuration->get("softParticlesSharpThreshold").optInt().value(64),
        configuration->get("softParticlesMaxHardPercent").optFloat().value(3.0f));

  // Only xShade needs the 16-bit float world buffer. Classic lighting looks the same on an 8-bit one,
  // and that halves the bandwidth spent on blending the many full-screen background layers.
  // Set "hdrWorldBuffer" to true or false in the config to override this.
  m_renderer->setFrameBufferHdr("world", configuration->get("hdrWorldBuffer").optBool().value(fancyLighting));

  bool isFullbright = renderData.isFullbright || m_fullbrightOverride;
  m_currentFullbright = isFullbright;

  // Sync built-in world-space uniforms and world data textures for all shaders
  RectF worldScreen = m_camera.worldScreenRect();
  Vec2F worldScreenMin = worldScreen.min();
  Vec2F worldScreenSize = worldScreen.size();
  Vec2F worldSize = Vec2F(renderData.geometry.size());
  Vec2F cameraPos = m_camera.centerWorldPosition();

  Vec2F cameraDelta = m_hasPreviousShaderFrame
                          ? renderData.geometry.diff(cameraPos, m_previousShaderCameraPos)
                          : Vec2F(0.0f, 0.0f);
  Vec2F prevWorldScreenSize = m_hasPreviousShaderFrame ? m_prevWorldScreenSize : worldScreenSize;
  Vec2F prevWorldScreenMin = cameraPos - cameraDelta - prevWorldScreenSize * 0.5f;

  auto const& sd = renderData.shaderData;
  Vec2F tileGridOriginDelta = (m_hasPreviousShaderFrame && sd.valid)
                                  ? Vec2F(
                                        (float)renderData.geometry.diff(sd.tileGridOrigin[0], m_prevTileGridOrigin[0]),
                                        (float)(sd.tileGridOrigin[1] - m_prevTileGridOrigin[1]))
                                  : Vec2F(0.0f, 0.0f);

  m_renderer->setGlobalEffectParameter("cameraWorldPosition", cameraPos);
  m_renderer->setGlobalEffectParameter("cameraWorldDelta", cameraDelta);
  m_renderer->setGlobalEffectParameter("cameraPixelRatio", m_camera.pixelRatio());
  m_renderer->setGlobalEffectParameter("tilePixels", (float)TilePixels);
  m_renderer->setGlobalEffectParameter("worldScreenMin", worldScreenMin);
  m_renderer->setGlobalEffectParameter("worldScreenSize", worldScreenSize);
  m_renderer->setGlobalEffectParameter("prevWorldScreenMin", prevWorldScreenMin);
  m_renderer->setGlobalEffectParameter("prevWorldScreenSize", prevWorldScreenSize);
  m_renderer->setGlobalEffectParameter("worldSize", worldSize);
  m_renderer->setGlobalEffectParameter("frameIndex", m_shaderFrameIndex);
  m_renderer->setGlobalEffectParameter("fancyLightingEnabled", fancyLighting && !isFullbright && sd.valid);
  m_renderer->setGlobalEffectParameter("monochromeLighting", monochromeLighting);
  m_renderer->setGlobalEffectParameter("worldFullbright", isFullbright);
  m_renderer->setGlobalEffectParameter("renderLayer", 0);
  m_renderer->setGlobalEffectParameter("tileRenderLayer", 0);

  if (sd.valid) {
    m_renderer->setGlobalEffectParameter("worldTime", sd.worldTime);
    m_renderer->setGlobalEffectParameter("time", sd.worldTime);
    m_renderer->setGlobalEffectParameter("timeOfDay", sd.timeOfDay);
    m_renderer->setGlobalEffectParameter("dayCycle", sd.dayCycle);
    m_renderer->setGlobalEffectParameter("dayLevel", sd.dayLevel);
    m_renderer->setGlobalEffectParameter("skyAlpha", sd.skyAlpha);
    m_renderer->setGlobalEffectParameter("inSpace", sd.inSpace);
    m_renderer->setGlobalEffectParameter("undergroundLevel", sd.undergroundLevel);
    m_renderer->setGlobalEffectParameter("environmentLight", sd.environmentLight);
    m_renderer->setGlobalEffectParameter("sunDirection", sd.sunDirection);
    m_renderer->setGlobalEffectParameter("sunColor", sd.sunColor);
    m_renderer->setGlobalEffectParameter("tileGridOrigin", Vec2F(sd.tileGridOrigin));
    m_renderer->setGlobalEffectParameter("tileGridSize", Vec2F(sd.tileGridSize));
    m_renderer->setGlobalEffectParameter("tileGridOriginDelta", tileGridOriginDelta);
    m_renderer->setGlobalEffectParameter("lightCount", (int)sd.lightCount);
    m_renderer->setGlobalEffectParameter("lightGridSize", Vec2F(sd.lightGridSize));
    m_renderer->setGlobalEffectParameter("staticLightCount", (int)sd.staticLightCount);

    // Detect if any shader slider affecting static direct lighting changed on GPU
    bool staticDirty = sd.staticCacheDirty || !m_hasPreviousShaderFrame;
    {
      auto paramFloat = [&](char const* name, float def) -> float {
        if (auto p = m_renderer->getEffectScriptableParameter("pt_static", name)) {
          if (auto f = p->ptr<float>()) return *f;
          if (auto i = p->ptr<int>()) return (float)*i;
          if (auto b = p->ptr<bool>()) return *b ? 1.0f : 0.0f;
        }
        return def;
      };
      float sp[5] = {
          paramFloat("ptSpectralDispersion", 1.0f),
          paramFloat("ptPenetrationScale", 1.0f),
          paramFloat("ptSoftShadowScale", 1.0f),
          paramFloat("ptSimplifiedStaticLighting", 0.0f),
          paramFloat("ptPreventOverlighting", 0.0f)};
      XXHash64 ph;
      ph.push((char const*)sp, sizeof(sp));
      uint64_t pd = ph.digest();
      if (!m_hasLastStaticParamsHash || pd != m_lastStaticParamsHash) {
        staticDirty = true;
        m_lastStaticParamsHash = pd;
        m_hasLastStaticParamsHash = true;
      }
    }
    m_renderer->setGlobalEffectParameter("staticCacheDirty", staticDirty);

    m_renderer->setTileGridSize(sd.tileGridSize);
    m_renderer->setTexture("worldTileOptical", sd.tileOptical);
    m_renderer->setTexture("worldTileAlbedo", sd.tileAlbedo);
    m_renderer->setTexture("worldTileBackground", sd.tileBackground);
    m_renderer->setTexture("worldTileEmission", sd.tileEmission);
    m_renderer->setTexture("worldTileShape", sd.tileShape);
    m_renderer->setGlobalEffectParameter("hasTilePreview", sd.hasTilePreview);
    if (sd.hasTilePreview)
      m_renderer->setTexture("worldTilePreview", sd.tilePreview);
    m_renderer->setTexture("worldLights", sd.lightData);
    m_renderer->setTexture("worldLightGrid", sd.lightGrid);
    if (sd.staticCacheDirty && !sd.staticLightData.empty())
      m_renderer->setTexture("worldStaticLights", sd.staticLightData);
  } else {
    m_renderer->setGlobalEffectParameter("hasTilePreview", false);
    m_renderer->setGlobalEffectParameter("staticCacheDirty", false);
  }

  if (stageCallback && !isFullbright && sd.valid)
    stageCallback(RenderStage::Lighting);

  // Opaque background walls in cells where the classic light map is zero always draw black. When nothing
  // else changes that black (colour adjustments, tile light preview, xShade), they can be replaced by
  // opaque black cells instead of drawing the wall quads, and parallax behind them can be skipped.
  bool colourAdjusted = shaderParameters[0][0] != 0.0f || shaderParameters[0][1] != 0.0f || shaderParameters[0][2] != 0.0f
      || shaderParameters[2][0] != 0.0f;
  bool darkTrimAllowed = configuration->get("darkTrim").optBool().value(true) && !fancyLighting && !isFullbright && !colourAdjusted
      && m_assets->json("/rendering.config:lightMapMultiplier").toFloat() > 0.0f
      && renderData.tileLightMap.width() <= 1
      && renderData.lightMap.pixelFormat() == PixelFormat::RGB24 && !renderData.lightMap.empty();

  m_environmentPainter->setDebrisSharpThreshold(configuration->get("debrisSharpThreshold").optInt().value(64));
  m_environmentPainter->setParallaxTrim(configuration->get("parallaxTrim").optBool().value(true));
  m_environmentPainter->setParallaxFastShader(configuration->get("parallaxFastShader").optBool().value(true)
      && !fancyLighting && stockWorldShader());
  m_tilePainter->setOpaqueSplit(configuration->get("tileOpaqueSplit").optBool().value(true));
  m_tilePainter->setTileTrim(configuration->get("tileTrim").optBool().value(true));
  m_tilePainter->setDarkTrim(configuration->get("darkTrim").optBool().value(true));
  // Off by default for now; set "tileBackgroundCache" to true in the config to enable it.
  m_tilePainter->setBackgroundCache(configuration->get("tileBackgroundCache").optBool().value(false) && !fancyLighting
      && !isFullbright && !colourAdjusted && m_assets->json("/rendering.config:lightMapMultiplier").toFloat() > 0.0f
      && m_assets->assetExists("/rendering/effects/world_tile_cache.config") && stockWorldShader());
  m_environmentPainter->setOrbiterClip(configuration->get("orbiterClip").optBool().value(true));

  m_tilePainter->setup(m_camera, renderData, m_tileRenderDirectives);
  m_environmentPainter->clearParallaxPlan();

  // Tiles are drawn on top of everything drawn in this section. Find the screen areas not covered by an
  // opaque tile (or a dark background wall cell) so hidden environment and parallax pixels are skipped.
  bool fullTileCover = false;
  List<RectI> parallaxVisible;
  bool parallaxTileOcclusion = false;
  if (configuration->get("parallaxTrim").optBool().value(true))
    parallaxTileOcclusion = m_tilePainter->parallaxVisibleRects(m_camera, parallaxVisible, &fullTileCover,
        darkTrimAllowed ? &renderData : nullptr);

  // Stars, Debris Fields, Sky, and Orbiters

  // Use a fixed pixel ratio for certain things.
  Vec2F screenSizeF = Vec2F(m_camera.screenSize());
  float pixelRatioBasis = screenSizeF[1] / 1080.0f;
  float starAndDebrisRatio = lerp(0.0625f, pixelRatioBasis * 2.0f, m_camera.pixelRatio());
  float orbiterAndPlanetRatio = lerp(0.125f, pixelRatioBasis * 3.0f, m_camera.pixelRatio());

  // Compute exact screen-space UV of Starbound's rendered Sun & primary Moon orbiters
  {
    Vec2F orbiterViewSize = screenSizeF / orbiterAndPlanetRatio;
    Vec2F sunScreenUv(0.5f, -1.0f);
    float sunVisible = 0.0f;
    auto const& sky = renderData.skyRenderData;
    if (sky.settings && (sky.type == SkyType::Atmospheric || sky.type == SkyType::Atmosphereless)) {
      float sunRadius = sky.settings.queryFloat("sun.radius", 200.0f);
      Vec2F sunPosView = Vec2F::withAngle(sky.orbitAngle, sunRadius) + orbiterViewSize * 0.5f;
      Vec2F sunPosScreen = sunPosView * orbiterAndPlanetRatio;
      sunScreenUv = Vec2F(
          sunPosScreen[0] / max(screenSizeF[0], 1.0f),
          sunPosScreen[1] / max(screenSizeF[1], 1.0f));
      float sunElev = sin(sky.orbitAngle);
      sunVisible = clamp((sunElev + 0.30f) / 0.40f, 0.0f, 1.0f);
    }

    Vec2F moonScreenUv(0.5f, -1.0f);
    float moonVisible = 0.0f;
    if (sky.settings && sky.type != SkyType::Orbital && sky.type != SkyType::Warp) {
      auto backOrbiters = sky.backOrbiters(orbiterViewSize);
      float bestScale = -1.0f;
      const Vec2F correctionOrigin = {320.0f, 180.0f};
      for (auto const& orb : backOrbiters) {
        if (orb.type != SkyOrbiterType::Moon)
          continue;
        Vec2F pos = (screenSizeF * 0.5f) + (orb.position - correctionOrigin) * orbiterAndPlanetRatio;
        Vec2F uv(pos[0] / max(screenSizeF[0], 1.0f), pos[1] / max(screenSizeF[1], 1.0f));
        if (uv[0] > -0.15f && uv[0] < 1.15f && uv[1] > -0.15f && uv[1] < 1.15f && orb.scale > bestScale) {
          bestScale = orb.scale;
          moonScreenUv = uv;
          moonVisible = 1.0f;
        }
      }
    }

    m_renderer->setGlobalEffectParameter("sunScreenUv", sunScreenUv);
    m_renderer->setGlobalEffectParameter("sunVisible", sunVisible);
    m_renderer->setGlobalEffectParameter("moonScreenUv", moonScreenUv);
    m_renderer->setGlobalEffectParameter("moonVisible", moonVisible);
  }

  // Plan the parallax layers first: the screen areas covered by an opaque parallax pixel hide everything
  // drawn before it (sky, orbiters and rays), so those are only drawn where they stay visible.
  if (el.parallax) {
    auto parallaxDelta = m_camera.worldGeometry().diff(m_camera.centerWorldPosition(), m_previousCameraCenter);
    if (parallaxDelta.magnitude() > 10)
      m_parallaxWorldPosition = m_camera.centerWorldPosition();
    else
      m_parallaxWorldPosition += parallaxDelta;
    m_parallaxWorldPosition[1] = m_camera.centerWorldPosition()[1];
  }
  m_previousCameraCenter = m_camera.centerWorldPosition();

  bool parallaxPlanned = el.parallax && !renderData.parallaxLayers.empty() && !fullTileCover;
  if (parallaxPlanned)
    m_environmentPainter->planParallaxLayers(m_parallaxWorldPosition, m_camera, renderData.parallaxLayers, renderData.skyRenderData,
        parallaxTileOcclusion ? &parallaxVisible : nullptr);

  // Screen areas where the sky can still be seen: not under an opaque tile and not under an opaque parallax pixel.
  List<RectI> skyVisible;
  bool skyRectsActive = parallaxTileOcclusion;
  bool skyHidden = false;
  if (parallaxPlanned && m_skyOcclusionAllowed && !fancyLighting && !m_environmentPainter->parallaxOpaqueRects().empty() && configuration->get("skyParallaxOcclusion").optBool().value(true)) {
    Vec2U camScreen = m_camera.screenSize();
    List<RectI> pieces;
    if (parallaxTileOcclusion)
      pieces = parallaxVisible;
    else
      pieces.append(RectI(0, 0, (int)camScreen[0], (int)camScreen[1]));

    constexpr size_t MaxSkyPieces = 512;
    bool ok = true;
    List<RectI> visible = m_environmentPainter->visibleRectsOutsideOpaqueParallax(
        pieces, (int)camScreen[0], (int)camScreen[1], MaxSkyPieces, ok);
    if (ok) {
      if (visible.empty()) {
        skyHidden = true;
      } else {
        skyVisible = std::move(visible);
        skyRectsActive = true;
      }
    }
  }
  List<RectI> const* skyRects = nullptr;
  if (skyRectsActive)
    skyRects = skyVisible.empty() ? &parallaxVisible : &skyVisible;

  if (!fullTileCover && !skyHidden) {
    if (el.stars) {
      m_environmentPainter->renderStars(starAndDebrisRatio, screenSizeF, renderData.skyRenderData, skyRects);
    }
    if (el.debrisFields) {
      m_environmentPainter->renderDebrisFields(starAndDebrisRatio, screenSizeF, renderData.skyRenderData);
    }
    if (el.backOrbiters) {
      m_environmentPainter->renderBackOrbiters(orbiterAndPlanetRatio, screenSizeF, renderData.skyRenderData, skyRects);
    }
    if (el.planetHorizon) {
      m_environmentPainter->renderPlanetHorizon(orbiterAndPlanetRatio, screenSizeF, renderData.skyRenderData);
    }
    if (el.sky) {
      m_environmentPainter->renderSky(screenSizeF, renderData.skyRenderData, skyRects);
    }
    if (el.frontOrbiters) {
      m_environmentPainter->renderFrontOrbiters(orbiterAndPlanetRatio, screenSizeF, renderData.skyRenderData, skyRects);
    }
  }

  m_renderer->flush();

  if (stageCallback)
    stageCallback(RenderStage::PreWorld);

  if (!fancyLighting && lightWaiter) {
    auto start = Time::monotonicMicroseconds();
    lightWaiter();
    LogMap::set("async_light_wait", strf(u8"{:05d}\u00b5s", Time::monotonicMicroseconds() - start));
  }

  {
    m_renderer->setEffectParameter("param1", shaderParameters[0]);
    m_renderer->setEffectParameter("param2", shaderParameters[1]);
    m_renderer->setEffectParameter("param3", shaderParameters[2]);
    m_renderer->setEffectParameter("param4", shaderParameters[3]);
    m_renderer->setEffectParameter("param5", shaderParameters[4]);
    m_renderer->setEffectParameter("param6", shaderParameters[5]);
  }

  if (isFullbright) {
    m_renderer->setEffectTexture("lightMap", Image::filled(Vec2U(1, 1), {255, 255, 255, 255}, PixelFormat::RGB24));
    m_renderer->setEffectTexture("tileLightMap", Image::filled(Vec2U(1, 1), {0, 0, 0, 0}, PixelFormat::RGBA32));
    m_renderer->setEffectParameter("hasTileLightMap", false);
    m_renderer->setEffectParameter("lightMapEnabled", false);
    m_renderer->setEffectParameter("lightMapMultiplier", 1.0f);
  } else {
    m_renderer->setEffectParameter("lightMapEnabled", true);
    if (!fancyLighting) {
      adjustLighting(renderData, lightMultiplier);
      m_renderer->setEffectTexture("lightMap", renderData.lightMap);
      m_renderer->setEffectTexture("tileLightMap", renderData.tileLightMap);
      m_renderer->setEffectParameter("hasTileLightMap", renderData.tileLightMap.size()[0] > 1);
    }
    m_renderer->setEffectParameter("lightMapMultiplier", m_assets->json("/rendering.config:lightMapMultiplier").toFloat());
    m_renderer->setEffectParameter("lightMapScale", Vec2F::filled(TilePixels * m_camera.pixelRatio()));
    m_renderer->setEffectParameter("lightMapOffset", m_camera.worldToScreen(Vec2F(renderData.lightMinPosition)));
  }

  WorldRenderData const* darkTileSource = darkTrimAllowed ? &renderData : nullptr;

  // Parallax layers
  m_renderer->setGlobalEffectParameter("renderLayer", 1);

  // Debris is drawn at reduced resolution when zoomed in. The view ratio already scales with the screen
  // size, so the eighth-resolution level is enabled by default from a view ratio of 1.0 and works the
  // same at every resolution; quarter covers lower ratios. Set debrisEighthRes to false to stop at
  // quarter resolution, or raise the MinRatio keys to require more zoom. Not used with xShade, which
  // has its own pipeline.
  m_environmentPainter->setDebrisHalfRes(!fancyLighting && configuration->get("debrisHalfRes").optBool().value(true),
      configuration->get("debrisHalfResMinRatio").optFloat().value(1.0f),
      configuration->get("debrisQuarterRes").optBool().value(true),
      configuration->get("debrisQuarterResMinRatio").optFloat().value(1.0f),
      configuration->get("debrisEighthRes").optBool().value(true),
      configuration->get("debrisEighthResMinRatio").optFloat().value(1.0f));
  if (parallaxPlanned)
    m_environmentPainter->renderParallaxLayers(m_parallaxWorldPosition, m_camera, renderData.parallaxLayers, renderData.skyRenderData,
        parallaxTileOcclusion ? &parallaxVisible : nullptr);

  m_renderer->flush();
  if (stageCallback)
    stageCallback(RenderStage::PostParallax);

  // Main world layers

  Map<EntityRenderLayer, List<pair<EntityHighlightEffect, List<Drawable>>>> entityDrawables;
  for (auto& ed : renderData.entityDrawables) {
    for (auto& p : ed.layers)
      entityDrawables[p.first].append({ed.highlightEffect, std::move(p.second)});
  }

  auto entityDrawableIterator = entityDrawables.begin();
  auto renderEntitiesUntil = [this, &entityDrawables, &entityDrawableIterator](Maybe<EntityRenderLayer> until) {
    while (true) {
      if (!m_enabledLayers.entities)
        break;
      if (entityDrawableIterator == entityDrawables.end())
        break;
      if (until && entityDrawableIterator->first >= *until)
        break;
      for (auto& edl : entityDrawableIterator->second)
        drawEntityLayer(std::move(edl.second), edl.first);
      ++entityDrawableIterator;
    }

    m_renderer->flush();
  };

  m_renderer->setGlobalEffectParameter("renderLayer", 2);
  renderEntitiesUntil(RenderLayerBackgroundOverlay);
  if (el.backgroundOverlays) drawDrawableSet(renderData.backgroundOverlays, m_overlayRenderDirectives.backgroundOverlays);
  renderEntitiesUntil(RenderLayerBackgroundTile);
  m_renderer->setGlobalEffectParameter("renderLayer", 3);
  m_renderer->setGlobalEffectParameter("tileRenderLayer", 1);
  if (el.backgroundTiles) m_tilePainter->renderBackground(m_camera, darkTileSource);
  m_renderer->setGlobalEffectParameter("tileRenderLayer", 0);
  if (stageCallback)
    stageCallback(RenderStage::PostBackground);

  m_renderer->setGlobalEffectParameter("renderLayer", 4);
  renderEntitiesUntil(RenderLayerPlatform);
  m_renderer->setGlobalEffectParameter("tileRenderLayer", 2);
  if (el.midgroundTiles) m_tilePainter->renderMidground(m_camera);
  m_renderer->setGlobalEffectParameter("tileRenderLayer", 0);
  renderEntitiesUntil(RenderLayerBackParticle);
  if (el.particles) renderParticles(renderData, Particle::Layer::Back, m_overlayRenderDirectives.particles);
  renderEntitiesUntil(RenderLayerLiquid);
  m_renderer->setGlobalEffectParameter("renderLayer", 5);
  if (el.liquids) m_tilePainter->renderLiquid(m_camera);
  if (stageCallback)
    stageCallback(RenderStage::PostLiquid);

  m_renderer->setGlobalEffectParameter("renderLayer", 6);
  renderEntitiesUntil(RenderLayerMiddleParticle);
  if (el.particles) renderParticles(renderData, Particle::Layer::Middle, m_overlayRenderDirectives.particles);
  renderEntitiesUntil(RenderLayerForegroundTile);
  m_renderer->setGlobalEffectParameter("tileRenderLayer", 2);
  if (el.foregroundTiles) m_tilePainter->renderForeground(m_camera);
  m_renderer->setGlobalEffectParameter("tileRenderLayer", 0);
  m_renderer->setGlobalEffectParameter("renderLayer", 7);
  renderEntitiesUntil(RenderLayerForegroundOverlay);
  if (el.overlays) drawDrawableSet(renderData.foregroundOverlays, m_overlayRenderDirectives.foregroundOverlays);
  renderEntitiesUntil(RenderLayerFrontParticle);
  if (el.particles) renderParticles(renderData, Particle::Layer::Front, m_overlayRenderDirectives.particles);
  if (stageCallback)
    stageCallback(RenderStage::PostForeground);

  m_renderer->setGlobalEffectParameter("renderLayer", 8);
  renderEntitiesUntil(RenderLayerOverlay);
  if (el.nametags) drawDrawableSet(renderData.nametags, m_overlayRenderDirectives.nametags);
  if (el.bars) renderBars(renderData, m_overlayRenderDirectives.bars);
  renderEntitiesUntil({});

  auto dimLevel = round(renderData.dimLevel * 255);
  if (dimLevel != 0)
    m_renderer->render(renderFlatRect(RectF::withSize({}, Vec2F(m_camera.screenSize())), Vec4B(renderData.dimColor, dimLevel), 0.0f));


  m_previousShaderCameraPos = cameraPos;
  m_prevWorldScreenSize = worldScreenSize;
  if (sd.valid)
    m_prevTileGridOrigin = sd.tileGridOrigin;
  m_hasPreviousShaderFrame = true;
  ++m_shaderFrameIndex;

  int64_t textureTimeout = m_assets->json("/rendering.config:textureTimeout").toInt();
  m_textPainter->cleanup(textureTimeout);
  m_drawablePainter->cleanup(textureTimeout);
  m_environmentPainter->cleanup(textureTimeout);
  m_tilePainter->cleanup();
}

void WorldPainter::adjustLighting(WorldRenderData& renderData, Maybe<Vec3F> const& lightMultiplier) {
  m_tilePainter->adjustLighting(renderData, lightMultiplier);
}

void WorldPainter::renderParticles(WorldRenderData& renderData, Particle::Layer layer, Directives const& renderDirectives) {
  const int textParticleFontSize = m_assets->json("/rendering.config:textParticleFontSize").toInt();
  const RectF particleRenderWindow = RectF::withSize(Vec2F(), Vec2F(m_camera.screenSize())).padded(m_assets->json("/rendering.config:particleRenderWindowPadding").toInt());

  if (!renderData.particles)
    return;

  Vec2F const screenSizeF = Vec2F(m_camera.screenSize());
  double const screenArea = (double)screenSizeF[0] * (double)screenSizeF[1];

  // A soft particle pass needs the world effect, whose state (light map, colour adjustments) is copied
  // into the reduced-resolution variant just before drawing.
  bool const canBuffer = m_softParticlesAllowed && m_softParticleDiv > 1;
  String softEffect = m_softParticleDiv == 4 ? "world_particles_quarter" : "world_particles_half";
  String compositeEffect = m_softParticleDiv == 4 ? "particles_quarter_composite" : "particles_half_composite";
  String softFrameBuffer = m_softParticleDiv == 4 ? "particlesQuarter" : "particlesHalf";

  // Every particle of the layer is collected first so all soft ones can share a single
  // reduced-resolution pass, no matter how soft and sharp particles are interleaved in the list.
  struct ParticleItem {
    Drawable drawable;
    RenderQuad quad;
    String text;
    Vec2F textPosition;
    Color textColor;
    int textSize = 0;
    double area = 0.0;
    bool isQuad = false;
    bool isText = false;
    bool soft = false;
  };
  List<ParticleItem> items;
  double softArea = 0.0;
  size_t firstSoft = NPos;

  auto beginSoftPass = [&]() -> bool {
    if (!canBuffer || m_renderer->currentEffectName() != "world")
      return false;
    if (!m_renderer->copyEffectState("world", softEffect))
      return false;
    if (!m_renderer->clearFrameBuffer(softFrameBuffer))
      return false;
    if (!m_renderer->switchEffectConfig(softEffect))
      return false;
    if (!m_currentFullbright) {
      // The reduced buffer has the screen size divided by the buffer scale, so the light map
      // coordinates need the same scale to sample the same light.
      float div = (float)m_softParticleDiv;
      float lightScale = TilePixels * m_camera.pixelRatio();
      Vec2F lightOffset = m_camera.worldToScreen(Vec2F(renderData.lightMinPosition));
      m_renderer->setEffectParameter("lightMapScale", Vec2F(lightScale / div, lightScale / div));
      m_renderer->setEffectParameter("lightMapOffset", Vec2F(lightOffset[0] / div, lightOffset[1] / div));
    }
    return true;
  };

  auto endSoftPass = [&]() {
    m_renderer->flush();
    if (m_renderer->switchEffectConfig(compositeEffect)) {
      RenderQuad quad(
          TexturePtr{},
          RenderVertex{Vec2F(-1.0f, -1.0f), Vec2F(0.0f, 0.0f), Vec4B::filled(255), 0.0f},
          RenderVertex{Vec2F(1.0f, -1.0f), Vec2F(1.0f, 0.0f), Vec4B::filled(255), 0.0f},
          RenderVertex{Vec2F(1.0f, 1.0f), Vec2F(1.0f, 1.0f), Vec4B::filled(255), 0.0f},
          RenderVertex{Vec2F(-1.0f, 1.0f), Vec2F(0.0f, 1.0f), Vec4B::filled(255), 0.0f});
      m_renderer->render(quad);
      m_renderer->flush();
    }
    m_renderer->switchEffectConfig("world");
  };

  auto drawItem = [&](ParticleItem& item, float scale) {
    if (item.isText) {
      if (item.textSize > 0) {
        m_textPainter->setFontSize(item.textSize);
        m_textPainter->setFontColor(item.textColor.toRgba());
        m_textPainter->setProcessingDirectives("");
        m_textPainter->setFont("");
        m_textPainter->renderText(item.text, {item.textPosition, HorizontalAnchor::HMidAnchor, VerticalAnchor::VMidAnchor});
      }
    } else if (item.isQuad) {
      if (scale != 1.0f) {
        item.quad.a.screenCoordinate *= scale;
        item.quad.b.screenCoordinate *= scale;
        item.quad.c.screenCoordinate *= scale;
        item.quad.d.screenCoordinate *= scale;
      }
      m_renderer->immediatePrimitives().emplace_back(std::in_place_type_t<RenderQuad>(), std::move(item.quad));
    } else {
      drawDrawable(std::move(item.drawable), Directives(), scale);
    }
  };

  for (Particle const& particle : *renderData.particles) {
    if (layer != particle.layer)
      continue;

    Vec2F position = m_camera.worldToScreen(particle.position);

    if (!particleRenderWindow.contains(position))
      continue;

    Vec2F size = Vec2F::filled(particle.size * m_camera.pixelRatio());

    if (particle.type == Particle::Type::Ember) {
      double sidePx = (double)size[0];
      double areaPx = sidePx * sidePx;
      RenderQuad quad(RectF(position - size / 2, position + size / 2),
          particle.color.toRgba(),
          particle.fullbright ? 0.0f : 1.0f);
      // Large flat colour quads (weather dust, snow, fog) cover the screen many times, so they go
      // into the same reduced-resolution buffer as soft images.
      ParticleItem item;
      item.isQuad = true;
      item.quad = std::move(quad);
      if (canBuffer && sidePx >= (double)m_softParticleMinPixels) {
        item.soft = true;
        item.area = areaPx;
        if (firstSoft == NPos)
          firstSoft = items.size();
        softArea += areaPx;
      }
      items.append(std::move(item));

    } else if (particle.type == Particle::Type::Streak) {
      // Draw a rotated quad streaking in the direction the particle is coming from.
      // Sadly this looks awful.
      Vec2F dir = particle.velocity.normalized();
      Vec2F sideHalf = dir.rot90() * m_camera.pixelRatio() * particle.size / 2;
      float length = particle.length * m_camera.pixelRatio();
      double widthPx = (double)particle.size * (double)m_camera.pixelRatio();
      double areaPx = widthPx * std::abs((double)length);
      RenderQuad quad(position - sideHalf,
          position + sideHalf,
          position - dir * length + sideHalf,
          position - dir * length - sideHalf,
          particle.color.toRgba(),
          particle.fullbright ? 0.0f : 1.0f);
      ParticleItem item;
      item.isQuad = true;
      item.quad = std::move(quad);
      if (canBuffer && widthPx >= (double)(2 * m_softParticleDiv) && std::abs((double)length) >= (double)m_softParticleMinPixels) {
        item.soft = true;
        item.area = areaPx;
        if (firstSoft == NPos)
          firstSoft = items.size();
        softArea += areaPx;
      }
      items.append(std::move(item));

    } else if (particle.type == Particle::Type::Textured || particle.type == Particle::Type::Animated) {
      Drawable drawable;
      if (particle.type == Particle::Type::Textured)
        drawable = Drawable::makeImage(particle.image, 1.0f / TilePixels, true, Vec2F(0, 0));
      else
        drawable = particle.animation->drawable(1.0f / TilePixels);

      if (particle.flip && particle.flippable)
        drawable.scale(Vec2F(-1, 1));
      if (drawable.isImage()) {
        drawable.imagePart().addDirectivesGroup(particle.directives, true);
        drawable.imagePart().addDirectives(renderDirectives, true);
      }
      drawable.fullbright = particle.fullbright;
      drawable.color = particle.color;
      drawable.rotate(particle.rotation);
      drawable.scale(particle.size);
      drawable.translate(particle.position);

      bool soft = false;
      double screenAreaPx = 0.0;
      if (drawable.isImage() && canBuffer) {
        AssetPath const& imagePath = drawable.imagePart().image;
        ImageSoftness info = m_drawablePainter->imageSoftness(imagePath);
        if (info.valid) {
          auto const& transformation = drawable.imagePart().transformation;
          Vec2F origin = transformation.transformVec2(Vec2F(0, 0));
          Vec2F axisX = transformation.transformVec2(Vec2F(info.size[0], 0)) - origin;
          Vec2F axisY = transformation.transformVec2(Vec2F(0, info.size[1])) - origin;
          float zoom = m_camera.pixelRatio() * TilePixels;
          double width = axisX.magnitude() * zoom;
          double height = axisY.magnitude() * zoom;
          screenAreaPx = width * height;
          if (canBuffer && info.soft && std::min(width, height) >= (double)m_softParticleMinPixels)
            soft = true;
        }
      }

      ParticleItem item;
      item.drawable = std::move(drawable);
      if (soft) {
        item.soft = true;
        item.area = screenAreaPx;
        if (firstSoft == NPos)
          firstSoft = items.size();
        softArea += screenAreaPx;
      }
      items.append(std::move(item));

    } else if (particle.type == Particle::Type::Text) {
      ParticleItem item;
      item.isText = true;
      item.text = particle.string;
      item.textPosition = position;
      item.textColor = particle.color;
      item.textSize = min(128.0f, round((float)textParticleFontSize * m_camera.pixelRatio() * particle.size));
      items.append(std::move(item));
    }
  }

  // Items before the first soft one are drawn in place. Then all soft items go into one
  // reduced-resolution pass and are blended over the world with a single composite. Sharp items
  // that came after the first soft one are drawn after the composite, so they keep full
  // resolution. If the pass cannot start, everything after the prefix is drawn at full resolution.
  bool const wantSoft = canBuffer && firstSoft != NPos
      && softArea >= (double)m_softParticleMinScreens * screenArea;
  bool buffered = false;
  if (wantSoft) {
    for (size_t i = 0; i < firstSoft; ++i)
      drawItem(items[i], 1.0f);
    if (beginSoftPass()) {
      float scale = 1.0f / (float)m_softParticleDiv;
      for (auto& item : items) {
        if (!item.soft)
          continue;
        drawItem(item, scale);
      }
      endSoftPass();
      buffered = true;
    }
  }
  if (buffered) {
    for (size_t i = firstSoft; i < items.size(); ++i)
      if (!items[i].soft)
        drawItem(items[i], 1.0f);
  } else {
    for (size_t i = (wantSoft ? firstSoft : 0); i < items.size(); ++i)
      drawItem(items[i], 1.0f);
  }
  m_renderer->flush();
}

void WorldPainter::renderBars(WorldRenderData& renderData, Directives const& renderDirectives) {
  auto offset = m_entityBarOffset;
  for (auto const& bar : renderData.overheadBars) {
    auto position = bar.entityPosition + offset;
    offset += m_entityBarSpacing;
    if (bar.icon) {
      auto iconDrawPosition = position - (m_entityBarSize / 2).round() + m_entityBarIconOffset;
      auto drawable = Drawable::makeImage(*bar.icon, 1.0f / TilePixels, true, iconDrawPosition);
      if (!renderDirectives.empty())
        drawable.imagePart().addDirectives(renderDirectives, true);
      drawDrawable(std::move(drawable));
    }

    if (!bar.detailOnly) {
      auto fullBar = RectF({}, {m_entityBarSize.x() * bar.percentage, m_entityBarSize.y()});
      auto emptyBar = RectF({m_entityBarSize.x() * bar.percentage, 0.0f}, m_entityBarSize);
      auto fullColor = bar.color;
      auto emptyColor = Color::Black;

      drawDrawable(Drawable::makePoly(PolyF(emptyBar), emptyColor, position));
      drawDrawable(Drawable::makePoly(PolyF(fullBar), fullColor, position));
    }
  }

  m_renderer->flush();
}

void WorldPainter::drawEntityLayer(List<Drawable> drawables, EntityHighlightEffect highlightEffect) {
  highlightEffect.level *= m_highlightConfig.getFloat("maxHighlightLevel", 1.0);
  if (highlightEffect.overrideOverlayDirectives || highlightEffect.overrideUnderlayDirectives) {
    auto underlayDirectives = highlightEffect.overrideUnderlayDirectives ? *(highlightEffect.overrideUnderlayDirectives) : Directives();
    if (!underlayDirectives.empty()) {
      for (auto& d : drawables) {
        if (d.isImage()) {
          auto underlayDrawable = Drawable(d);
          underlayDrawable.imagePart().addDirectives(underlayDirectives, true);
          drawDrawable(std::move(underlayDrawable));
        }
      }
    }

    // second pass, draw main drawables and overlays
    auto overlayDirectives = highlightEffect.overrideOverlayDirectives ? *(highlightEffect.overrideOverlayDirectives) : Directives();
    for (auto& d : drawables) {
      drawDrawable(d);
      if (!overlayDirectives.empty() && d.isImage()) {
        auto overlayDrawable = Drawable(d);
        overlayDrawable.imagePart().addDirectives(overlayDirectives, true);
        drawDrawable(std::move(overlayDrawable));
      }
    }
  } else if (m_highlightDirectives.contains(highlightEffect.type) && highlightEffect.level > 0) {
    // first pass, draw underlay
    auto underlayDirectives = m_highlightDirectives[highlightEffect.type].first;
    if (!underlayDirectives.empty()) {
      for (auto& d : drawables) {
        if (d.isImage()) {
          auto underlayDrawable = Drawable(d);
          underlayDrawable.fullbright = true;
          underlayDrawable.color = Color::rgbaf(1, 1, 1, highlightEffect.level);
          underlayDrawable.imagePart().addDirectives(underlayDirectives, true);
          drawDrawable(std::move(underlayDrawable));
        }
      }
    }

    // second pass, draw main drawables and overlays
    auto overlayDirectives = m_highlightDirectives[highlightEffect.type].second;
    for (auto& d : drawables) {
      drawDrawable(d);
      if (!overlayDirectives.empty() && d.isImage()) {
        auto overlayDrawable = Drawable(d);
        overlayDrawable.fullbright = true;
        overlayDrawable.color = Color::rgbaf(1, 1, 1, highlightEffect.level);
        overlayDrawable.imagePart().addDirectives(overlayDirectives, true);
        drawDrawable(std::move(overlayDrawable));
      }
    }
  } else {
    for (auto& d : drawables)
      drawDrawable(std::move(d));
  }
}

void WorldPainter::drawDrawable(Drawable drawable, Directives const& renderDirectives, float screenScale) {
  drawable.position = m_camera.worldToScreen(drawable.position);
  drawable.scale(m_camera.pixelRatio() * TilePixels, drawable.position);

  if (drawable.isLine())
    drawable.linePart().width *= m_camera.pixelRatio();
  else if (drawable.isImage() && !renderDirectives.empty())
    drawable.imagePart().addDirectives(renderDirectives, true);

  // draw the drawable if it's on screen
  // if it's not on screen, there's a random chance to pre-load
  // pre-load is not done on every tick because it's expensive to look up images with long paths
  if (RectF::withSize(Vec2F(), Vec2F(m_camera.screenSize())).intersects(drawable.boundBox(false)))
    m_drawablePainter->drawDrawable(drawable, screenScale, RectF::withSize(Vec2F(), Vec2F(m_camera.screenSize())));
  else if (drawable.isImage() && Random::randf() < m_preloadTextureChance) {
    // FezzedOne: Exception handling required here.
    try {
      m_assets->tryImage(drawable.imagePart().image);
    } catch (AssetException const& e) {
      // FezzedOne: Do nothing. This image has an invalid asset path, so just skip loading it.
    }
  }
}

void WorldPainter::drawDrawableSet(List<Drawable>& drawables, Directives const& renderDirectives) {
  for (Drawable& drawable : drawables)
    drawDrawable(std::move(drawable), renderDirectives);

  m_renderer->flush();
}

} // namespace Star
