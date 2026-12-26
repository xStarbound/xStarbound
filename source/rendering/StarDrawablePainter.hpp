#ifndef STAR_DRAWABLE_PAINTER_HPP
#define STAR_DRAWABLE_PAINTER_HPP

#include "StarDrawable.hpp"
#include "StarImage.hpp"
#include "StarRenderer.hpp"
#include "StarAssetTextureGroup.hpp"
#include "StarListener.hpp"

namespace Star {

STAR_CLASS(DrawablePainter);

// Rectangles (in image pixels) that cover every non-transparent texel of an image on a grid of
// cell x cell texels, with margin texels around each used texel for texture filtering. The
// rectangles are merged into as few pieces as possible. Returns an empty list for an image that
// draws nothing, and null when more than maxRects rectangles would be needed.
shared_ptr<List<RectF> const> imageCellRects(Image const& image, unsigned cell, unsigned margin, size_t maxRects);

// Rectangles (in image pixels) that cover every non-transparent texel of an image: either the
// bounds of its content when that is smaller than the image, or, when that saves enough area, a
// grid of cells. Returns an empty list when the image draws nothing. Sets pending when the image is
// still being loaded, so the result must not be kept.
shared_ptr<List<RectF> const> drawableImageCells(AssetPath const& path, Vec2U textureSize, bool& pending);

// Whether an image is made of soft gradients (such as fog, dust or glows) rather than hard pixel-art
// edges, so it can be drawn at a lower resolution without visible change while it is large on screen.
struct ImageSoftness {
  bool valid = false;
  bool soft = false;
  Vec2F size;
  size_t nonzeroTexels = 0;
  size_t hardSteps = 0;
  // Pixel format of the loaded image, or why it could not be analysed.
  String format;
};

class DrawablePainter {
public:
  DrawablePainter(RendererPtr renderer, AssetTextureGroupPtr textureGroup);

  // screenScale multiplies every emitted screen coordinate, to draw into a smaller frame buffer that is
  // later stretched over the whole screen.
  void drawDrawable(Drawable const& drawable, float screenScale = 1.0f, RectF const& clipRect = RectF::null());

  ImageSoftness imageSoftness(AssetPath const& path);
  void setSoftImageCriteria(int sharpThreshold, float maxHardPercent);

  void cleanup(int64_t textureTimeout);

private:
  shared_ptr<List<RectF> const> visibleCells(AssetPath const& path, Vec2U textureSize);

  RendererPtr m_renderer;
  AssetTextureGroupPtr m_textureGroup;
  HashMap<AssetPath, shared_ptr<List<RectF> const>> m_visibleCells;
  HashMap<AssetPath, ImageSoftness> m_imageSoftness;
  int m_softSharpThreshold = 64;
  float m_softMaxHardPercent = 3.0f;
  TrackerListenerPtr m_reloadTracker;
};

}

#endif
