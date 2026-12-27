#ifndef STAR_ENVIRONMENT_PAINTER_HPP
#define STAR_ENVIRONMENT_PAINTER_HPP

#include "StarParallax.hpp"
#include "StarWorldRenderData.hpp"
#include "StarAssetTextureGroup.hpp"
#include "StarRenderer.hpp"
#include "StarWorldCamera.hpp"
#include "StarPerlin.hpp"
#include "StarRandomPoint.hpp"
#include "StarListener.hpp"

namespace Star {

STAR_CLASS(EnvironmentPainter);

class EnvironmentPainter {
public:
  EnvironmentPainter(RendererPtr renderer);

  void update(float dt);

  void renderStars(float pixelRatio, Vec2F const& screenSize, SkyRenderData const& sky, List<RectI> const* visibleScreenRects = nullptr);
  void renderDebrisFields(float pixelRatio, Vec2F const& screenSize, SkyRenderData const& sky);
  void renderBackOrbiters(float pixelRatio, Vec2F const& screenSize, SkyRenderData const& sky, List<RectI> const* visibleScreenRects = nullptr);
  void renderPlanetHorizon(float pixelRatio, Vec2F const& screenSize, SkyRenderData const& sky);
  void renderFrontOrbiters(float pixelRatio, Vec2F const& screenSize, SkyRenderData const& sky, List<RectI> const* visibleScreenRects = nullptr);
  void renderSky(Vec2F const& screenSize, SkyRenderData const& sky, List<RectI> const* visibleScreenRects = nullptr);

  // Optional first step of renderParallaxLayers: computes the visible quads so that parallaxOpaqueRects()
  // can be used to skip hidden sky. renderParallaxLayers then draws the plan. Call clearParallaxPlan() at
  // the start of a frame so a plan that was not drawn is never reused.
  void planParallaxLayers(Vec2F parallaxWorldPosition, WorldCamera const& camera, ParallaxLayers const& layers, SkyRenderData const& sky,
      List<RectI> const* visibleScreenRects = nullptr);
  void clearParallaxPlan();
  // Screen rects (x/y min inclusive, max exclusive) that the planned parallax layers cover with fully opaque pixels.
  List<RectI> const& parallaxOpaqueRects() const { return m_parallaxOccluders; }
  // Parts of the given visible rects not covered by parallaxOpaqueRects(). Sets ok to false and returns an
  // empty list when more than maxPieces rectangles would be needed to keep it exact.
  List<RectI> visibleRectsOutsideOpaqueParallax(List<RectI> const& visibleRects, int screenWidth, int screenHeight, size_t maxPieces, bool& ok) const;
  void renderParallaxLayers(Vec2F parallaxWorldPosition, WorldCamera const& camera, ParallaxLayers const& layers, SkyRenderData const& sky,
      List<RectI> const* visibleScreenRects = nullptr);

  void cleanup(int64_t textureTimeout);

  // Crop parallax quads to the non-transparent part of their images (same picture, less fill).
  void setParallaxTrim(bool trim);
  // Draw the parallax with a lighter shader than world.frag. Only valid with the stock world shader.
  void setParallaxFastShader(bool enabled);
  // Limit orbiter sprites (Sun excluded) to the screen areas where the sky stays visible.
  void setOrbiterClip(bool clip);
  // Largest per-texel colour step (0-255) a debris image may have to be drawn into the reduced-resolution
  // debris buffer; images with harder edges are drawn at full resolution instead.
  void setDebrisSharpThreshold(int threshold);
  void setDebrisHalfRes(bool enabled, float minRatio, bool quarterEnabled = false, float quarterMinRatio = 1.0f,
      bool eighthEnabled = false, float eighthMinRatio = 1.0f);

private:
  static float const SunriseTime;
  static float const SunsetTime;
  static float const SunFadeRate;
  static float const MaxFade;
  static float const RayPerlinFrequency;
  static float const RayPerlinAmplitude;
  static int const RayCount;
  static float const RayMinWidth;
  static float const RayWidthVariance;
  static float const RayAngleVariance;
  static float const SunRadius;
  static float const RayColorDependenceLevel;
  static float const RayColorDependenceScale;
  static float const RayUnscaledAlphaVariance;
  static float const RayMinUnscaledAlpha;
  static Vec3B const RayColor;

  void drawRays(float pixelRatio, SkyRenderData const& sky, Vec2F start, float length, double time, float alpha, Vec2F const& screenSize, List<RectI> const* visibleScreenRects = nullptr);
  void drawRay(float pixelRatio,
      SkyRenderData const& sky,
      Vec2F start,
      float width,
      float length,
      float angle,
      double time,
      Vec3B color,
      float alpha,
      Vec2F const& screenSize,
      List<RectI> const* visibleScreenRects = nullptr);
  void drawOrbiter(float pixelRatio, Vec2F const& screenSize, SkyRenderData const& sky, SkyOrbiter const& orbiter, List<RectI> const* visibleScreenRects = nullptr);
  void renderOrbiters(List<SkyOrbiter> const& orbiters, float pixelRatio, Vec2F const& screenSize, SkyRenderData const& sky, List<RectI> const* visibleScreenRects);
  // Rectangular cover of the visible screen areas used to clip orbiter quads. False when clipping is not useful.
  bool orbiterClipRects(List<RectI> const* visibleScreenRects, int screenWidth, int screenHeight, List<RectI>& out) const;
  // A rotated sprite quad: screen positions and texture coordinates of its four corners.
  struct OrbiterQuad {
    Vec2F pos[4];
    Vec2F uv[4];
  };
  struct OrbiterGeometry {
    TexturePtr texture;
    Vec4B color;
    List<OrbiterQuad> quads;
  };
  // Builds the sprite quads of an orbiter, cropped to the non-transparent bounds and cells of its image.
  // False when the orbiter draws nothing (Sun below the horizon, empty image, texture not loaded).
  bool orbiterGeometry(float pixelRatio, Vec2F const& screenSize, SkyRenderData const& sky, SkyOrbiter const& orbiter, OrbiterGeometry& out);

  // Non-transparent bounds of a parallax image, in texels. Cached per image path.
  struct ParallaxBounds {
    bool empty = false;
    RectF rect;
  };
  Maybe<ParallaxBounds> parallaxBounds(AssetPath const& path, Vec2U textureSize);

  // Rectangles (in texels) that cover every non-transparent part of a debris image, built from a
  // coarse grid. Large debris images are mostly empty. Cached per image string.
  typedef shared_ptr<List<RectF> const> DebrisCells;
  DebrisCells debrisCells(String const& image, Vec2U textureSize);
  // The used 16px cells of a debris image, split into soft ones (fine in a buffer much smaller than the screen)
  // and ones with fine hard-edged detail, which are lost and shimmer while moving unless drawn at full resolution.
  struct DebrisCellSplit {
    DebrisCells all;
    DebrisCells soft;
    DebrisCells sharp;
    bool wholeSharp = false; // sharp covers the whole image (not worth splitting, or the image can't be inspected)
  };
  DebrisCellSplit debrisCellSplit(String const& image, Vec2U textureSize);
  // Rectangles (in texels) that cover every non-transparent part of a parallax image, using the same
  // grid. Returns null when the image is opaque enough that one bounds-cropped quad is cheaper.
  typedef shared_ptr<List<RectF> const> ParallaxCells;
  ParallaxCells parallaxCells(AssetPath const& path, Vec2U textureSize);
  void checkReloaded();

  // Rectangles of fully opaque texels of a parallax image, each with a 1 texel margin for
  // filtering, in texels. Cached per image path.
  struct ParallaxOpaque {
    bool empty = true;
    List<RectF> rects;
  };
  Maybe<ParallaxOpaque> parallaxOpaque(AssetPath const& path, Vec2U textureSize);

  uint64_t starsHash(SkyRenderData const& sky, Vec2F const& viewSize) const;
  void setupStars(SkyRenderData const& sky);

  RendererPtr m_renderer;
  AssetTextureGroupPtr m_textureGroup;

  double m_timer;
  bool m_parallaxTrim = true;
  bool m_parallaxFastShader = false;
  bool m_orbiterClip = true;
  struct ParallaxPendingQuad {
    TexturePtr texture;
    RectF screen;
    RectF uv;
    Vec4B color;
    float lightMapMultiplier;
  };
  struct ParallaxPendingLayer {
    List<ParallaxPendingQuad> quads;
    List<ParallaxPendingQuad> visible;
    List<RectI> opaque; // Screen rects (xMin..xMax, yMin..yMax, exclusive) that are fully opaque.
  };
  List<ParallaxPendingLayer> m_parallaxPlan;
  List<RectI> m_parallaxOccluders;
  bool m_parallaxPlanned = false;
  int m_debrisSharpThreshold = 64;
  bool m_debrisHalfRes = false;
  float m_debrisHalfResMinRatio = 1.0f;
  bool m_debrisQuarterRes = false;
  float m_debrisQuarterResMinRatio = 2.0f;
  bool m_debrisEighthRes = false;
  float m_debrisEighthResMinRatio = 1.0f;
  HashMap<AssetPath, Maybe<ParallaxBounds>> m_parallaxBounds;
  HashMap<String, DebrisCellSplit> m_debrisSplit;
  HashMap<AssetPath, ParallaxCells> m_parallaxCells;
  HashMap<AssetPath, Maybe<ParallaxOpaque>> m_parallaxOpaque;
  TrackerListenerPtr m_reloadTracker;
  PerlinF m_rayPerlin;

  uint64_t m_starsHash;
  List<TexturePtr> m_starTextures;
  shared_ptr<Random2dPointGenerator<pair<size_t, float>>> m_starGenerator;
  List<shared_ptr<Random2dPointGenerator<pair<String, float>, double>>> m_debrisGenerators;
};

}

#endif
