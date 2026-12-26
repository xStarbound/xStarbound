#ifndef STAR_WORLD_PAINTER_HPP
#define STAR_WORLD_PAINTER_HPP

#include "StarDirectives.hpp"
#include "StarDrawablePainter.hpp"
#include "StarEnvironmentPainter.hpp"
#include "StarRenderer.hpp"
#include "StarTextPainter.hpp"
#include "StarTilePainter.hpp"
#include "StarWorldRenderData.hpp"

namespace Star {

STAR_CLASS(WorldPainter);

// Will update client rendering window internally
class WorldPainter {
public:
  struct EnabledLayers {
    bool stars = true;
    bool debrisFields = true;
    bool backOrbiters = true;
    bool planetHorizon = true;
    bool sky = true;
    bool frontOrbiters = true;
    bool parallax = true;
    bool entities = true;
    bool backgroundOverlays = true;
    bool backgroundTiles = true;
    bool midgroundTiles = true;
    bool particles = true;
    bool liquids = true;
    bool foregroundTiles = true;
    bool overlays = true;
    bool nametags = true;
    bool bars = true;
  };

  WorldPainter();

  void renderInit(RendererPtr renderer);

  void setEnabledRenderLayers(Json const& renderLayerChanges);
  JsonObject enabledRenderLayers() const;
  void fullbrightOverride(bool override);
  bool isFullbright() const;
  void setTileRenderDirectives(Json const& newDirectives);
  JsonObject tileRenderDirectives() const;

  void setCameraPosition(WorldGeometry const& worldGeometry, Vec2F const& position);

  WorldCamera& camera();
  // Extra tiles around the screen that the render data needs for the background cache.
  unsigned backgroundCacheMarginTiles() const;
  void invalidateBackgroundCache();

  void update(float dt);
  void render(WorldRenderData& renderData, function<void()> lightWaiter, Maybe<Vec3F> const& lightMultiplier = {},
      Array<Vec3F, 6> const& shaderParameters = Array<Vec3F, 6>::filled(Vec3F::filled(0.0f)),
      function<void(RenderStage)> stageCallback = {});
  void adjustLighting(WorldRenderData& renderData, Maybe<Vec3F> const& lightMultiplier = {});

  // Allow skipping sky, orbiters and rays under opaque parallax pixels. Turn off while a shader that reads the
  // sky runs (the "preWorld" stage).
  void setSkyOcclusion(bool allowed) { m_skyOcclusionAllowed = allowed; }

private:
  bool m_skyOcclusionAllowed = true;
  void renderParticles(WorldRenderData& renderData, Particle::Layer layer, Directives const& renderDirectives = Directives());
  void renderBars(WorldRenderData& renderData, Directives const& renderDirectives = Directives());

  void drawEntityLayer(List<Drawable> drawables, EntityHighlightEffect highlightEffect = EntityHighlightEffect());

  void drawDrawable(Drawable drawable, Directives const& renderDirectives = Directives(), float screenScale = 1.0f);
  void drawDrawableSet(List<Drawable>& drawable, Directives const& renderDirectives = Directives());

  WorldCamera m_camera;

  RendererPtr m_renderer;

  EnabledLayers m_enabledLayers;

  bool m_fullbrightOverride;

  TilePainter::TilePainterDirectives m_tileRenderDirectives;
  struct OverlayRenderDirectives {
    Directives backgroundOverlays;
    Directives foregroundOverlays;
    Directives nametags;
    Directives particles;
    Directives bars;
  } m_overlayRenderDirectives;

  TextPainterPtr m_textPainter;
  DrawablePainterPtr m_drawablePainter;
  EnvironmentPainterPtr m_environmentPainter;
  TilePainterPtr m_tilePainter;
  // Whether the world shader is the stock one. Checked again after the renderer is reloaded.
  bool stockWorldShader();
  Maybe<bool> m_stockWorldShader;

  Json m_highlightConfig;
  Map<EntityHighlightEffectType, pair<Directives, Directives>> m_highlightDirectives;

  Vec2F m_entityBarOffset;
  Vec2F m_entityBarSpacing;
  Vec2F m_entityBarSize;
  Vec2F m_entityBarIconOffset;

  // Updated every frame

  AssetsConstPtr m_assets;
  RectF m_worldScreenRect;

  Vec2F m_previousCameraCenter;
  Vec2F m_parallaxWorldPosition;

  Vec2F m_previousShaderCameraPos;
  Vec2F m_prevWorldScreenSize;
  Vec2I m_prevTileGridOrigin;
  bool m_hasPreviousShaderFrame = false;
  int m_shaderFrameIndex = 0;
  uint64_t m_lastStaticParamsHash = 0;
  bool m_hasLastStaticParamsHash = false;

  float m_preloadTextureChance;

  // Soft particle pass: large soft images (fog, dust, glows) are drawn into a small frame buffer and
  // blended over the world in one pass per particle layer, which cuts their fill cost.
  // softParticlesDiv is the buffer divisor: 4 (default, quarter size) or 2 (half size).
  // softParticlesMinScreens skips the pass when the layer has less soft area than that.
  // Set softParticles to false to disable.
  bool m_softParticlesAllowed = false;
  int m_softParticleDiv = 4;
  float m_softParticleMinScreens = 0.5f;
  float m_softParticleMinPixels = 24.0f;
  bool m_currentFullbright = false;
};

} // namespace Star

#endif
