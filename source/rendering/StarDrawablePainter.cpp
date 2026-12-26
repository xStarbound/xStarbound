#include "StarDrawablePainter.hpp"
#include <algorithm>
#include "StarAssets.hpp"
#include "StarImage.hpp"
#include "StarRoot.hpp"

namespace Star {

shared_ptr<List<RectF> const> imageCellRects(Image const& image, unsigned cell, unsigned margin, size_t maxRects) {
  if (image.pixelFormat() != PixelFormat::RGBA32 && image.pixelFormat() != PixelFormat::BGRA32)
    return {};
  unsigned width = image.width(), height = image.height();
  if (width == 0 || height == 0 || cell == 0)
    return {};
  unsigned cols = (width + cell - 1) / cell, rows = (height + cell - 1) / cell;
  List<uint8_t> used((size_t)cols * rows, 0);
  uint8_t const* data = image.data();
  for (unsigned y = 0; y < height; ++y) {
    uint8_t const* row = data + (size_t)y * width * 4;
    for (unsigned x = 0; x < width; ++x) {
      if (row[x * 4 + 3] == 0)
        continue;
      // Mark the cell of this texel and any neighbour cell within the filtering margin.
      unsigned cx0 = (x >= margin ? x - margin : 0) / cell, cx1 = std::min(width - 1, x + margin) / cell;
      unsigned cy0 = (y >= margin ? y - margin : 0) / cell, cy1 = std::min(height - 1, y + margin) / cell;
      for (unsigned cy = cy0; cy <= cy1; ++cy)
        for (unsigned cx = cx0; cx <= cx1; ++cx)
          used[(size_t)cy * cols + cx] = 1;
    }
  }

  // Merge horizontal runs, then runs with identical extents on consecutive rows.
  struct Run { unsigned x0, x1, y0, y1; };
  List<Run> open, finished;
  for (unsigned cy = 0; cy < rows; ++cy) {
    List<Run> current;
    for (unsigned cx = 0; cx < cols;) {
      if (!used[(size_t)cy * cols + cx]) { ++cx; continue; }
      unsigned start = cx;
      while (cx < cols && used[(size_t)cy * cols + cx]) ++cx;
      current.append({start, cx, cy, cy + 1});
    }
    List<Run> nextOpen;
    for (auto const& run : current) {
      bool merged = false;
      for (auto& o : open) {
        if (o.x0 == run.x0 && o.x1 == run.x1 && o.y1 == cy) {
          o.y1 = cy + 1;
          nextOpen.append(o);
          o.x0 = o.x1 = 0; // consumed
          merged = true;
          break;
        }
      }
      if (!merged)
        nextOpen.append(run);
    }
    for (auto const& o : open)
      if (o.x1 != 0)
        finished.append(o);
    open = std::move(nextOpen);
  }
  for (auto const& o : open)
    finished.append(o);

  if (finished.size() > maxRects)
    return {};

  auto rects = make_shared<List<RectF>>();
  for (auto const& run : finished)
    rects->append(RectF(Vec2F(run.x0 * cell, run.y0 * cell),
        Vec2F(std::min(width, run.x1 * cell), std::min(height, run.y1 * cell))));
  return rects;
}

shared_ptr<List<RectF> const> drawableImageCells(AssetPath const& path, Vec2U textureSize, bool& pending) {
  auto image = Root::singleton().assets()->tryImage(path);
  pending = !image;
  if (!image || image->size() != textureSize)
    return {};
  if (image->pixelFormat() != PixelFormat::RGBA32 && image->pixelFormat() != PixelFormat::BGRA32)
    return {};

  unsigned width = image->width(), height = image->height();
  uint8_t const* data = image->data();

  // Bounds of the texels that draw something.
  unsigned minX = width, maxX = 0, minY = height, maxY = 0;
  for (unsigned y = 0; y < height; ++y) {
    uint8_t const* row = data + (size_t)y * width * 4;
    for (unsigned x = 0; x < width; ++x) {
      if (row[x * 4 + 3] == 0)
        continue;
      if (x < minX) minX = x;
      if (x > maxX) maxX = x;
      if (y < minY) minY = y;
      maxY = y;
    }
  }
  if (minX > maxX || minY > maxY)
    return make_shared<List<RectF> const>();

  // Leave a margin so texture filtering at the edges gives the same result as the full quad.
  float const margin = 2.0f;
  RectF bounds(
      Vec2F(std::max(0.0f, (float)minX - margin), std::max(0.0f, (float)minY - margin)),
      Vec2F(std::min((float)width, (float)maxX + 1.0f + margin), std::min((float)height, (float)maxY + 1.0f + margin)));
  double bestArea = (double)bounds.width() * (double)bounds.height();
  List<RectF> best{bounds};

  // Large images: try grids from fine to coarse (the cell size doubles) and keep the finest one
  // that fits in the rectangle budget, when it skips a good part of the content bounds.
  if (width >= 64 && height >= 64) {
    for (unsigned cell = 16; cell <= std::max(width, height); cell *= 2) {
      auto rects = imageCellRects(*image, cell, 2, 128);
      if (!rects) // Too fragmented at this cell size; try a coarser one.
        continue;
      double area = 0;
      for (RectF const& r : *rects)
        area += (double)r.width() * (double)r.height();
      // More quads, or pieces that cover most of the bounds, cost more than they save.
      if (area > 0 && area * 4.0 <= bestArea * 3.0) {
        best = *rects;
        bestArea = area;
      }
      break;
    }
  }

  return make_shared<List<RectF> const>(best);
}

DrawablePainter::DrawablePainter(RendererPtr renderer, AssetTextureGroupPtr textureGroup) {
  m_renderer = std::move(renderer);
  m_textureGroup = std::move(textureGroup);
  m_reloadTracker = make_shared<TrackerListener>();
  Root::singleton().registerReloadListener(m_reloadTracker);
}

shared_ptr<List<RectF> const> DrawablePainter::visibleCells(AssetPath const& path, Vec2U textureSize) {
  if (auto found = m_visibleCells.ptr(path))
    return *found;

  bool pending = false;
  auto cells = drawableImageCells(path, textureSize, pending);
  // The texture can outlive the cached image, which is then reloaded in the background.
  if (pending)
    return cells;
  if (m_visibleCells.size() > 1024)
    m_visibleCells.clear();
  m_visibleCells.set(path, cells);
  return cells;
}

void DrawablePainter::setSoftImageCriteria(int sharpThreshold, float maxHardPercent) {
  sharpThreshold = std::max(1, std::min(255, sharpThreshold));
  if (sharpThreshold != m_softSharpThreshold || maxHardPercent != m_softMaxHardPercent) {
    m_softSharpThreshold = sharpThreshold;
    m_softMaxHardPercent = maxHardPercent;
    m_imageSoftness.clear();
  }
}

ImageSoftness DrawablePainter::imageSoftness(AssetPath const& path) {
  if (auto found = m_imageSoftness.ptr(path))
    return *found;

  ImageSoftness info;
  // Load synchronously: drawDrawable loads the same image in this frame anyway, while tryImage()
  // only queues it and returns null until a worker thread finishes. Frame paths such as
  // '/animations/name.png:3' are resolved by Assets::image() to the cropped frame.
  ImageConstPtr image;
  try {
    image = Root::singleton().assets()->image(path);
  } catch (AssetException const& e) {
    image.reset();
  }
  if (!image) {
    info.format = "missing";
  } else {
    PixelFormat pf = image->pixelFormat();
    bool const hasAlpha = pf == PixelFormat::RGBA32 || pf == PixelFormat::BGRA32;
    // Particle textures are often saved without alpha (the particle colour fades them), so a 3-byte
    // image is treated as fully opaque instead of being skipped.
    bool const noAlpha = pf == PixelFormat::RGB24 || pf == PixelFormat::BGR24;
    if (hasAlpha)
      info.format = pf == PixelFormat::RGBA32 ? "RGBA32" : "BGRA32";
    else if (noAlpha)
      info.format = pf == PixelFormat::RGB24 ? "RGB24" : "BGR24";
    else {
      switch (pf) {
        case PixelFormat::RGB_F: info.format = "RGB_F"; break;
        case PixelFormat::RGBA_F: info.format = "RGBA_F"; break;
        case PixelFormat::BGR_F: info.format = "BGR_F"; break;
        case PixelFormat::BGRA_F: info.format = "BGRA_F"; break;
        default: info.format = "unknown"; break;
      }
    }
    if (hasAlpha || noAlpha) {
      info.valid = true;
      unsigned width = image->width(), height = image->height();
      info.size = Vec2F((float)width, (float)height);
      uint8_t const* data = image->data();
      size_t pixelBytes = hasAlpha ? 4 : 3;
      auto premul = [&](unsigned x, unsigned y, int out[4]) {
        uint8_t const* px = data + ((size_t)y * width + x) * pixelBytes;
        if (hasAlpha) {
          out[0] = px[0] * px[3] / 255;
          out[1] = px[1] * px[3] / 255;
          out[2] = px[2] * px[3] / 255;
          out[3] = px[3];
        } else {
          out[0] = px[0];
          out[1] = px[1];
          out[2] = px[2];
          out[3] = 255;
        }
      };
      size_t nonzero = 0, hardSteps = 0;
      for (unsigned y = 0; y < height; ++y) {
        uint8_t const* row = data + (size_t)y * width * pixelBytes;
        for (unsigned x = 0; x < width; ++x) {
          int a[4];
          premul(x, y, a);
          for (int dir = 0; dir < 2; ++dir) {
            unsigned nx = x + (dir == 0 ? 1 : 0), ny = y + (dir == 1 ? 1 : 0);
            if (nx >= width || ny >= height)
              continue;
            int b[4];
            premul(nx, ny, b);
            int diff = 0;
            for (int c = 0; c < 4; ++c)
              diff = std::max(diff, std::abs(a[c] - b[c]));
            if (diff > m_softSharpThreshold)
              ++hardSteps;
          }
          if (hasAlpha && row[x * 4 + 3] == 0)
            continue;
          ++nonzero;
        }
      }
      info.nonzeroTexels = nonzero;
      info.hardSteps = hardSteps;
      // Large images with almost no hard texel steps are soft gradients (fog, dust, glows).
      info.soft = width >= 64 && height >= 64 && nonzero > 0
          && (double)hardSteps * 100.0 <= (double)nonzero * (double)m_softMaxHardPercent;
    }
  }

  if (m_imageSoftness.size() > 512)
    m_imageSoftness.clear();
  m_imageSoftness.set(path, info);
  return info;
}

void DrawablePainter::drawDrawable(Drawable const& drawable, float screenScale, RectF const& clipRect) {
  Vec4B color = drawable.color.toRgba();
  auto& primitives = m_renderer->immediatePrimitives();
  bool const scaleCoords = screenScale != 1.0f;

  if (auto linePart = drawable.part.ptr<Drawable::LinePart>()) {
    auto line = linePart->line;
    line.translate(drawable.position);
    Vec2F left = Vec2F(vnorm(line.diff())).rot90() * linePart->width / 2.0f;
    Vec2F a = line.min() + left, b = line.min() - left, c = line.max() - left, d = line.max() + left;
    if (scaleCoords) {
      a *= screenScale; b *= screenScale; c *= screenScale; d *= screenScale;
    }

    float fullbright = drawable.fullbright ? 0.0f : 1.0f;
    auto& primitive = primitives.emplace_back(std::in_place_type_t<RenderQuad>(),
        a, b, c, d, color, fullbright);
    if (auto* endColor = linePart->endColor.ptr()) {
      RenderQuad& quad = primitive.get<RenderQuad>();
      quad.c.color = quad.d.color = endColor->toRgba();
    }
  } else if (auto polyPart = drawable.part.ptr<Drawable::PolyPart>()) {
    PolyF poly = polyPart->poly;
    poly.translate(drawable.position);
    if (scaleCoords) {
      List<Vec2F> vertexes = poly.vertexes();
      for (auto& v : vertexes)
        v *= screenScale;
      primitives.emplace_back(std::in_place_type_t<RenderPoly>(), vertexes, color, 0.0f);
    } else {
      primitives.emplace_back(std::in_place_type_t<RenderPoly>(), poly.vertexes(), color, 0.0f);
    }

  } else if (auto imagePart = drawable.part.ptr<Drawable::ImagePart>()) {
    TexturePtr texture = m_textureGroup->loadTexture(imagePart->image);
    if (!texture) return;

    Vec2F textureSize(texture->size());
    Mat3F transformation = Mat3F::translation(drawable.position) * imagePart->transformation;
    float param1 = drawable.fullbright ? 0.0f : 1.0f;

    auto appendQuad = [&](RectF const& texRect) {
      Vec2F lowerLeft = transformation.transformVec2(Vec2F(texRect.xMin(), texRect.yMin()));
      Vec2F lowerRight = transformation.transformVec2(Vec2F(texRect.xMax(), texRect.yMin()));
      Vec2F upperRight = transformation.transformVec2(Vec2F(texRect.xMax(), texRect.yMax()));
      Vec2F upperLeft = transformation.transformVec2(Vec2F(texRect.xMin(), texRect.yMax()));
      if (scaleCoords) {
        lowerLeft *= screenScale;
        lowerRight *= screenScale;
        upperRight *= screenScale;
        upperLeft *= screenScale;
      }

      // Skip quads that fall entirely outside the requested clip rectangle, so partially off-screen
      // entities do not waste fill rate on pixels the viewport will discard anyway.
      if (!clipRect.isNull()) {
        float minX = std::min(std::min(lowerLeft[0], lowerRight[0]), std::min(upperLeft[0], upperRight[0]));
        float maxX = std::max(std::max(lowerLeft[0], lowerRight[0]), std::max(upperLeft[0], upperRight[0]));
        float minY = std::min(std::min(lowerLeft[1], lowerRight[1]), std::min(upperLeft[1], upperRight[1]));
        float maxY = std::max(std::max(lowerLeft[1], lowerRight[1]), std::max(upperLeft[1], upperRight[1]));
        if (!clipRect.intersects(RectF(Vec2F(minX, minY), Vec2F(maxX, maxY))))
          return;
      }

      primitives.emplace_back(std::in_place_type_t<RenderQuad>(), texture,
          lowerLeft, Vec2F{texRect.xMin(), texRect.yMin()},
          lowerRight, Vec2F{texRect.xMax(), texRect.yMin()},
          upperRight, Vec2F{texRect.xMax(), texRect.yMax()},
          upperLeft, Vec2F{texRect.xMin(), texRect.yMax()},
          color, param1);
    };

    // Draw only the parts of the image that have something in them (same picture, less fill).
    if (auto cells = visibleCells(imagePart->image, texture->size())) {
      for (RectF const& cellRect : *cells)
        appendQuad(cellRect);
    } else {
      appendQuad(RectF(Vec2F(), textureSize));
    }
  }
}

void DrawablePainter::cleanup(int64_t textureTimeout) {
  m_textureGroup->cleanup(textureTimeout);
  if (m_reloadTracker->pullTriggered()) {
    m_visibleCells.clear();
    m_imageSoftness.clear();
  }
}

} // namespace Star
