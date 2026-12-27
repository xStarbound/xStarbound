#include "StarEnvironmentPainter.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include "StarDrawablePainter.hpp"
#include "StarJsonExtra.hpp"
#include "StarLexicalCast.hpp"
#include "StarLogging.hpp"
#include "StarMathCommon.hpp"
#include "StarRoot.hpp"
#include "StarAssets.hpp"
#include "StarTime.hpp"
#include "StarXXHash.hpp"

namespace Star {

namespace {

struct RayClipVertex {
  Vec2F position;
  float alpha;
};

// Clips a ray triangle to the screen rectangle, interpolating alpha across clipped edges.
// The on-screen picture is the same as drawing the uncropped triangle.
double appendClippedRayTriangle(RendererPtr const& renderer, Vec2F const& screenSize, Vec3B const& color,
    Vec2F const& p0, int a0, Vec2F const& p1, int a1, Vec2F const& p2, int a2) {
  RayClipVertex poly[12];
  RayClipVertex next[12];
  int count = 3;
  poly[0] = {p0, (float)a0};
  poly[1] = {p1, (float)a1};
  poly[2] = {p2, (float)a2};

  auto distance = [&](RayClipVertex const& v, int edge) -> float {
    switch (edge) {
      case 0: return v.position[0];
      case 1: return screenSize[0] - v.position[0];
      case 2: return v.position[1];
      default: return screenSize[1] - v.position[1];
    }
  };

  for (int edge = 0; edge < 4 && count > 0; ++edge) {
    int nextCount = 0;
    for (int i = 0; i < count; ++i) {
      RayClipVertex const& cur = poly[i];
      RayClipVertex const& prev = poly[(i + count - 1) % count];
      float dCur = distance(cur, edge);
      float dPrev = distance(prev, edge);
      bool curInside = dCur >= 0.0f;
      bool prevInside = dPrev >= 0.0f;
      if (curInside != prevInside) {
        float t = dPrev / (dPrev - dCur);
        next[nextCount++] = {prev.position + (cur.position - prev.position) * t, prev.alpha + (cur.alpha - prev.alpha) * t};
      }
      if (curInside)
        next[nextCount++] = cur;
    }
    count = nextCount;
    for (int i = 0; i < count; ++i)
      poly[i] = next[i];
  }
  if (count < 3)
    return -1.0;

  RenderPoly clipped;
  clipped.vertexes.reserve(count);
  for (int i = 0; i < count; ++i) {
    int alpha = (int)(poly[i].alpha + 0.5f);
    alpha = std::max(0, std::min(255, alpha));
    clipped.vertexes.append(RenderVertex{poly[i].position, Vec2F(), Vec4B(color, alpha), 0.0f});
  }
  renderer->immediatePrimitives().emplace_back(std::in_place_type_t<RenderPoly>(), std::move(clipped));
  double area2 = 0.0;
  for (int i = 0; i < count; ++i) {
    Vec2F const& a = poly[i].position;
    Vec2F const& b = poly[(i + 1) % count].position;
    area2 += (double)a[0] * (double)b[1] - (double)b[0] * (double)a[1];
  }
  return std::abs(area2) * 0.5;
}

// Same as appendClippedRayTriangle, but clips against an arbitrary screen rectangle (origin, size)
// and translates the result back by origin. Used to restrict sun rays to the areas tiles leave visible.
double appendClippedRayTriangleRect(RendererPtr const& renderer, Vec2F const& origin, Vec2F const& size, Vec3B const& color,
    Vec2F const& p0, int a0, Vec2F const& p1, int a1, Vec2F const& p2, int a2) {
  RayClipVertex poly[12];
  RayClipVertex next[12];
  int count = 3;
  poly[0] = {p0, (float)a0};
  poly[1] = {p1, (float)a1};
  poly[2] = {p2, (float)a2};

  auto distance = [&](RayClipVertex const& v, int edge) -> float {
    switch (edge) {
      case 0: return v.position[0];
      case 1: return size[0] - v.position[0];
      case 2: return v.position[1];
      default: return size[1] - v.position[1];
    }
  };

  for (int edge = 0; edge < 4 && count > 0; ++edge) {
    int nextCount = 0;
    for (int i = 0; i < count; ++i) {
      RayClipVertex const& cur = poly[i];
      RayClipVertex const& prev = poly[(i + count - 1) % count];
      float dCur = distance(cur, edge);
      float dPrev = distance(prev, edge);
      bool curInside = dCur >= 0.0f;
      bool prevInside = dPrev >= 0.0f;
      if (curInside != prevInside) {
        float t = dPrev / (dPrev - dCur);
        next[nextCount++] = {prev.position + (cur.position - prev.position) * t, prev.alpha + (cur.alpha - prev.alpha) * t};
      }
      if (curInside)
        next[nextCount++] = cur;
    }
    count = nextCount;
    for (int i = 0; i < count; ++i)
      poly[i] = next[i];
  }
  if (count < 3)
    return -1.0;

  RenderPoly clipped;
  clipped.vertexes.reserve(count);
  for (int i = 0; i < count; ++i) {
    int alpha = (int)(poly[i].alpha + 0.5f);
    alpha = std::max(0, std::min(255, alpha));
    clipped.vertexes.append(RenderVertex{poly[i].position + origin, Vec2F(), Vec4B(color, alpha), 0.0f});
  }
  renderer->immediatePrimitives().emplace_back(std::in_place_type_t<RenderPoly>(), std::move(clipped));
  double area2 = 0.0;
  for (int i = 0; i < count; ++i) {
    Vec2F const& a = poly[i].position;
    Vec2F const& b = poly[(i + 1) % count].position;
    area2 += (double)a[0] * (double)b[1] - (double)b[0] * (double)a[1];
  }
  return std::abs(area2) * 0.5;
}

// Clips a textured convex quad against a screen rectangle, interpolating texture coordinates across
// clipped edges. The picture is the same as drawing the uncropped quad and cutting it to the rectangle,
// without a scissor state change or an extra draw call.
static bool appendClippedTexturedQuad(RendererPtr const& renderer, TexturePtr const& texture, Vec4B const& color,
    Vec2F const* positions, Vec2F const* uvs, Vec2F const& origin, Vec2F const& size) {
  struct ClipVertex {
    Vec2F position;
    Vec2F uv;
  };
  ClipVertex poly[12];
  ClipVertex next[12];
  int count = 4;
  for (int i = 0; i < 4; ++i)
    poly[i] = {positions[i], uvs[i]};

  auto distance = [&](ClipVertex const& v, int edge) -> float {
    switch (edge) {
      case 0: return v.position[0] - origin[0];
      case 1: return origin[0] + size[0] - v.position[0];
      case 2: return v.position[1] - origin[1];
      default: return origin[1] + size[1] - v.position[1];
    }
  };

  for (int edge = 0; edge < 4 && count > 0; ++edge) {
    int nextCount = 0;
    for (int i = 0; i < count; ++i) {
      ClipVertex const& cur = poly[i];
      ClipVertex const& prev = poly[(i + count - 1) % count];
      float dCur = distance(cur, edge);
      float dPrev = distance(prev, edge);
      bool curInside = dCur >= 0.0f;
      bool prevInside = dPrev >= 0.0f;
      if (curInside != prevInside) {
        float t = dPrev / (dPrev - dCur);
        next[nextCount++] = {prev.position + (cur.position - prev.position) * t, prev.uv + (cur.uv - prev.uv) * t};
      }
      if (curInside)
        next[nextCount++] = cur;
    }
    count = nextCount;
    for (int i = 0; i < count; ++i)
      poly[i] = next[i];
  }
  if (count < 3)
    return false;

  RenderPoly clipped;
  clipped.texture = texture;
  clipped.vertexes.reserve(count);
  for (int i = 0; i < count; ++i)
    clipped.vertexes.append(RenderVertex{poly[i].position, poly[i].uv, color, 0.0f});
  renderer->immediatePrimitives().emplace_back(std::in_place_type_t<RenderPoly>(), std::move(clipped));
  return true;
}

// Opaque screen rectangles merged into horizontal strips with disjoint y ranges and sorted, merged x
// intervals. This stays small even when the opaque pixels form a tiled grid, unlike subtracting every
// rectangle from the visible pieces one at a time.
struct OccluderStrip {
  int yMin, yMax;
  List<pair<int, int>> xIntervals;
};

bool sameIntervals(List<pair<int, int>> const& a, List<pair<int, int>> const& b) {
  if (a.size() != b.size())
    return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (a[i] != b[i])
      return false;
  return true;
}

List<OccluderStrip> buildOccluderStrips(List<RectI> const& occluders, int screenWidth, int screenHeight) {
  List<OccluderStrip> strips;
  if (occluders.empty() || screenWidth <= 0 || screenHeight <= 0)
    return strips;

  List<RectI> clipped;
  List<int> yEdges;
  for (RectI const& r : occluders) {
    int x0 = std::max(0, std::min(screenWidth, r.xMin()));
    int x1 = std::max(0, std::min(screenWidth, r.xMax()));
    int y0 = std::max(0, std::min(screenHeight, r.yMin()));
    int y1 = std::max(0, std::min(screenHeight, r.yMax()));
    if (x1 <= x0 || y1 <= y0)
      continue;
    clipped.append(RectI(x0, y0, x1, y1));
    yEdges.append(y0);
    yEdges.append(y1);
  }
  if (clipped.empty())
    return strips;

  yEdges.sort();
  List<int> uniqueY;
  for (int y : yEdges)
    if (uniqueY.empty() || uniqueY[uniqueY.size() - 1] != y)
      uniqueY.append(y);

  for (size_t i = 0; i + 1 < uniqueY.size(); ++i) {
    int y0 = uniqueY[i], y1 = uniqueY[i + 1];
    List<pair<int, int>> xs;
    for (RectI const& r : clipped)
      if (r.yMin() <= y0 && r.yMax() >= y1)
        xs.append({r.xMin(), r.xMax()});
    if (xs.empty())
      continue;
    xs.sort();
    List<pair<int, int>> merged;
    for (auto const& iv : xs) {
      if (!merged.empty() && iv.first <= merged[merged.size() - 1].second)
        merged[merged.size() - 1].second = std::max(merged[merged.size() - 1].second, iv.second);
      else
        merged.append(iv);
    }
    if (!strips.empty() && strips[strips.size() - 1].yMax == y0 && sameIntervals(strips[strips.size() - 1].xIntervals, merged))
      strips[strips.size() - 1].yMax = y1;
    else
      strips.append(OccluderStrip{y0, y1, std::move(merged)});
  }
  return strips;
}

// Appends the parts of baseRect not covered by the strips to out, merging rows with the same x range.
// Returns false and leaves out untouched if more than maxPieces rectangles would be needed.
bool appendUnoccludedRects(RectI baseRect, List<OccluderStrip> const& strips, size_t maxPieces, List<RectI>& out) {
  int bx0 = baseRect.xMin(), bx1 = baseRect.xMax();
  int by0 = baseRect.yMin(), by1 = baseRect.yMax();
  if (bx1 <= bx0 || by1 <= by0)
    return true;
  if (strips.empty()) {
    if (out.size() + 1 > maxPieces)
      return false;
    out.append(baseRect);
    return true;
  }

  List<RectI> finished;
  List<RectI> open;
  auto addRow = [&](int y0, int y1, List<pair<int, int>> const* covered) -> bool {
    List<pair<int, int>> visible;
    if (!covered || covered->empty()) {
      visible.append({bx0, bx1});
    } else {
      int x = bx0;
      for (auto const& iv : *covered) {
        int c0 = std::max(iv.first, bx0), c1 = std::min(iv.second, bx1);
        if (c1 <= c0)
          continue;
        if (c0 > x)
          visible.append({x, c0});
        x = std::max(x, c1);
        if (x >= bx1)
          break;
      }
      if (x < bx1)
        visible.append({x, bx1});
    }

    List<RectI> stillOpen;
    for (RectI const& r : open) {
      bool extended = false;
      for (auto const& v : visible)
        if (v.first == r.xMin() && v.second == r.xMax()) {
          extended = true;
          break;
        }
      if (extended)
        stillOpen.append(RectI(r.xMin(), r.yMin(), r.xMax(), y1));
      else
        finished.append(r);
    }
    open = std::move(stillOpen);
    for (auto const& v : visible) {
      bool already = false;
      for (RectI const& r : open)
        if (r.xMin() == v.first && r.xMax() == v.second) {
          already = true;
          break;
        }
      if (!already)
        open.append(RectI(v.first, y0, v.second, y1));
    }
    return finished.size() + open.size() <= maxPieces;
  };

  int cursorY = by0;
  for (auto const& strip : strips) {
    if (strip.yMax <= by0 || strip.yMin >= by1)
      continue;
    int y0 = std::max(strip.yMin, by0), y1 = std::min(strip.yMax, by1);
    if (y0 > cursorY) {
      if (!addRow(cursorY, y0, nullptr))
        return false;
      cursorY = y0;
    }
    if (y1 > cursorY) {
      if (!addRow(cursorY, y1, &strip.xIntervals))
        return false;
      cursorY = y1;
    }
    if (cursorY >= by1)
      break;
  }
  if (cursorY < by1) {
    if (!addRow(cursorY, by1, nullptr))
      return false;
    cursorY = by1;
  }
  finished.appendAll(open);
  if (out.size() + finished.size() > maxPieces)
    return false;
  out.appendAll(finished);
  return true;
}

} // namespace

float const EnvironmentPainter::SunriseTime = 0.072f;
float const EnvironmentPainter::SunsetTime = 0.42f;
float const EnvironmentPainter::SunFadeRate = 0.07f;
float const EnvironmentPainter::MaxFade = 0.3f;
float const EnvironmentPainter::RayPerlinFrequency = 0.005f; // Arbitrary, part of using the Perlin as a PRNG
float const EnvironmentPainter::RayPerlinAmplitude = 2;
int const EnvironmentPainter::RayCount = 60;
float const EnvironmentPainter::RayMinWidth = 0.8f;         // % of its sector
float const EnvironmentPainter::RayWidthVariance = 5.0265f; // % of its sector
float const EnvironmentPainter::RayAngleVariance = 6.2832f; // Radians
float const EnvironmentPainter::SunRadius = 50;
float const EnvironmentPainter::RayColorDependenceLevel = 3.0f;
float const EnvironmentPainter::RayColorDependenceScale = 0.00625f;
float const EnvironmentPainter::RayUnscaledAlphaVariance = 2.0943f;
float const EnvironmentPainter::RayMinUnscaledAlpha = 1;
Vec3B const EnvironmentPainter::RayColor = Vec3B(255, 255, 200);

EnvironmentPainter::EnvironmentPainter(RendererPtr renderer) {
  m_renderer = std::move(renderer);
  m_textureGroup = make_shared<AssetTextureGroup>(m_renderer->createTextureGroup(TextureGroupSize::Large));
  m_timer = 0;
  m_reloadTracker = make_shared<TrackerListener>();
  Root::singleton().registerReloadListener(m_reloadTracker);
  m_rayPerlin = PerlinF(1, RayPerlinFrequency, RayPerlinAmplitude, 0, 2.0f, 2.0f, Random::randu64());
}

void EnvironmentPainter::update(float dt) {
  // Allows the rays to change alpha with time.
  m_timer += dt;
  m_timer = std::fmod(m_timer, Constants::pi * 100000.0);
}

void EnvironmentPainter::setDebrisHalfRes(bool enabled, float minRatio, bool quarterEnabled, float quarterMinRatio,
    bool eighthEnabled, float eighthMinRatio) {
  m_debrisHalfRes = enabled;
  m_debrisHalfResMinRatio = minRatio;
  m_debrisQuarterRes = quarterEnabled;
  m_debrisQuarterResMinRatio = quarterMinRatio;
  m_debrisEighthRes = eighthEnabled;
  m_debrisEighthResMinRatio = eighthMinRatio;
}

void EnvironmentPainter::setDebrisSharpThreshold(int threshold) {
  threshold = std::max(1, std::min(255, threshold));
  if (threshold != m_debrisSharpThreshold) {
    m_debrisSharpThreshold = threshold;
    m_debrisSplit.clear();
  }
}

void EnvironmentPainter::setParallaxTrim(bool trim) {
  m_parallaxTrim = trim;
}

void EnvironmentPainter::setOrbiterClip(bool clip) {
  m_orbiterClip = clip;
}

void EnvironmentPainter::checkReloaded() {
  if (m_reloadTracker->pullTriggered()) {
    m_parallaxBounds.clear();
    m_parallaxCells.clear();
    m_parallaxOpaque.clear();
    m_debrisSplit.clear();
  }
}

// Merges the used cells of a grid into rectangles: horizontal runs first, then identical runs on consecutive rows.
// Returns nothing when the result would need more than maxRects rectangles.
static shared_ptr<List<RectF> const> mergeDebrisCells(List<uint8_t> const& used, unsigned cols, unsigned rows, unsigned cell,
    unsigned width, unsigned height, size_t maxRects, bool boundingBoxFallback) {
  struct Run { unsigned x0, x1, y0, y1; };
  List<Run> open, finished;
  for (unsigned cy = 0; cy < rows; ++cy) {
    List<Run> current;
    for (unsigned cx = 0; cx < cols;) {
      if (!used[cy * cols + cx]) { ++cx; continue; }
      unsigned start = cx;
      while (cx < cols && used[cy * cols + cx]) ++cx;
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

  auto rects = make_shared<List<RectF>>();
  if (finished.size() <= maxRects) {
    for (auto const& run : finished)
      rects->append(RectF(Vec2F(run.x0 * cell, run.y0 * cell), Vec2F(std::min(width, run.x1 * cell), std::min(height, run.y1 * cell))));
  } else if (boundingBoxFallback) {
    unsigned x0 = cols, x1 = 0, y0 = rows, y1 = 0;
    for (auto const& run : finished) {
      x0 = std::min(x0, run.x0); x1 = std::max(x1, run.x1);
      y0 = std::min(y0, run.y0); y1 = std::max(y1, run.y1);
    }
    rects->append(RectF(Vec2F(x0 * cell, y0 * cell), Vec2F(std::min(width, x1 * cell), std::min(height, y1 * cell))));
  } else {
    return {};
  }
  return rects;
}

EnvironmentPainter::DebrisCellSplit EnvironmentPainter::debrisCellSplit(String const& imageName, Vec2U textureSize) {
  if (auto found = m_debrisSplit.ptr(imageName))
    return *found;

  // When the image can't be inspected, draw all of it, at full resolution when the debris buffer is reduced.
  DebrisCellSplit result;
  result.all = make_shared<List<RectF> const>(List<RectF>{RectF::withSize(Vec2F(), Vec2F(textureSize))});
  result.sharp = result.all;
  result.soft = make_shared<List<RectF> const>();
  result.wholeSharp = true;

  auto image = Root::singleton().assets()->tryImage(AssetPath::split(imageName));
  if (image && image->size() == textureSize
      && (image->pixelFormat() == PixelFormat::RGBA32 || image->pixelFormat() == PixelFormat::BGRA32)) {
    unsigned const cell = 16;
    unsigned const margin = 2;
    unsigned width = image->width(), height = image->height();
    unsigned cols = (width + cell - 1) / cell, rows = (height + cell - 1) / cell;
    List<uint8_t> used(cols * rows, 0);
    List<uint8_t> hard(cols * rows, 0);
    uint8_t const* data = image->data();
    auto premul = [&](unsigned x, unsigned y, int out[4]) {
      uint8_t const* px = data + ((size_t)y * width + x) * 4;
      out[0] = px[0] * px[3] / 255;
      out[1] = px[1] * px[3] / 255;
      out[2] = px[2] * px[3] / 255;
      out[3] = px[3];
    };
    for (unsigned y = 0; y < height; ++y) {
      uint8_t const* row = data + (size_t)y * width * 4;
      for (unsigned x = 0; x < width; ++x) {
        int a[4];
        premul(x, y, a);

        // A hard step to the next texel on the right or below marks the cells of both texels. Soft glows change
        // by a few levels per texel; pixel-art dots and chunks change by most of the range.
        for (int dir = 0; dir < 2; ++dir) {
          unsigned nx = x + (dir == 0 ? 1 : 0), ny = y + (dir == 1 ? 1 : 0);
          if (nx >= width || ny >= height)
            continue;
          int b[4];
          premul(nx, ny, b);
          int diff = 0;
          for (int c = 0; c < 4; ++c)
            diff = std::max(diff, std::abs(a[c] - b[c]));
          if (diff > m_debrisSharpThreshold) {
            hard[(y / cell) * cols + x / cell] = 1;
            hard[(ny / cell) * cols + nx / cell] = 1;
          }
        }

        if (row[x * 4 + 3] == 0)
          continue;
        // Mark the cell of this texel and any neighbour cell within the filtering margin.
        unsigned cx0 = (x >= margin ? x - margin : 0) / cell, cx1 = std::min(width - 1, x + margin) / cell;
        unsigned cy0 = (y >= margin ? y - margin : 0) / cell, cy1 = std::min(height - 1, y + margin) / cell;
        for (unsigned cy = cy0; cy <= cy1; ++cy)
          for (unsigned cx = cx0; cx <= cx1; ++cx)
            used[cy * cols + cx] = 1;
      }
    }

    // Cells with hard steps are drawn at full resolution, the rest in the reduced buffer.
    List<uint8_t> softCells(cols * rows, 0), sharpCells(cols * rows, 0);
    size_t usedCount = 0;
    for (size_t i = 0; i < used.size(); ++i) {
      if (!used[i])
        continue;
      ++usedCount;
      if (hard[i]) {
        sharpCells[i] = 1;
      } else {
        softCells[i] = 1;
      }
    }

    if (usedCount == 0) {
      result.all = make_shared<List<RectF> const>();
      result.soft = result.all;
      result.sharp = result.all;
      result.wholeSharp = false;
    } else {
      // Too many pieces costs more than it saves, so fall back to the bounding box.
      result.all = mergeDebrisCells(used, cols, rows, cell, width, height, 192, true);
      result.soft = mergeDebrisCells(softCells, cols, rows, cell, width, height, 192, true);
      // A bounding box would turn scattered specks into one big full-resolution rectangle, so when the sharp
      // cells don't merge into a modest number of rectangles, draw the whole image at full resolution instead.
      auto sharp = mergeDebrisCells(sharpCells, cols, rows, cell, width, height, 128, false);
      if (sharp) {
        result.sharp = sharp;
        result.wholeSharp = false;
      } else {
        result.sharp = result.all;
        result.soft = make_shared<List<RectF> const>();
        result.wholeSharp = true;
      }
    }

  }

  if (m_debrisSplit.size() > 256)
    m_debrisSplit.clear();
  m_debrisSplit.set(imageName, result);
  return result;
}

EnvironmentPainter::DebrisCells EnvironmentPainter::debrisCells(String const& imageName, Vec2U textureSize) {
  return debrisCellSplit(imageName, textureSize).all;
}

Maybe<EnvironmentPainter::ParallaxBounds> EnvironmentPainter::parallaxBounds(AssetPath const& path, Vec2U textureSize) {
  if (auto found = m_parallaxBounds.ptr(path))
    return *found;

  auto image = Root::singleton().assets()->tryImage(path);
  if (!image || image->size() != textureSize)
    return {};

  ParallaxBounds bounds;
  if (image->pixelFormat() != PixelFormat::RGBA32 && image->pixelFormat() != PixelFormat::BGRA32) {
    // No alpha channel we can read, nothing to trim.
    bounds.rect = RectF::withSize(Vec2F(), Vec2F(textureSize));
  } else {
    unsigned width = image->width(), height = image->height();
    unsigned minX = width, maxX = 0, minY = height, maxY = 0;
    // Read the alpha bytes directly instead of calling Image::get for every pixel.
    uint8_t const* data = image->data();
    for (unsigned y = 0; y < height; ++y) {
      uint8_t const* row = data + (size_t)y * width * 4;
      for (unsigned x = 0; x < width; ++x) {
        if (row[x * 4 + 3] != 0) {
          if (x < minX) minX = x;
          if (x > maxX) maxX = x;
          if (y < minY) minY = y;
          maxY = y;
        }
      }
    }
    if (minX > maxX || minY > maxY) {
      bounds.empty = true;
    } else {
      // Leave a margin so texture filtering at the edges gives the same result as the full quad.
      float const margin = 2.0f;
      bounds.rect = RectF(
          Vec2F(std::max(0.0f, (float)minX - margin), std::max(0.0f, (float)minY - margin)),
          Vec2F(std::min((float)width, (float)maxX + 1.0f + margin), std::min((float)height, (float)maxY + 1.0f + margin)));
    }
  }

  // Parallax images are few; this only bounds growth if many biomes are visited in one session.
  if (m_parallaxBounds.size() > 1024)
    m_parallaxBounds.clear();
  m_parallaxBounds.set(path, bounds);
  return bounds;
}

EnvironmentPainter::ParallaxCells EnvironmentPainter::parallaxCells(AssetPath const& path, Vec2U textureSize) {
  if (auto found = m_parallaxCells.ptr(path))
    return *found;

  ParallaxCells result;
  auto image = Root::singleton().assets()->tryImage(path);
  if (image && image->size() == textureSize) {
    // Try grids from fine to coarse (the cell size doubles) and keep the finest one that fits in
    // the rectangle budget, when it skips a good part of the image bounds. More quads, or pieces
    // that cover most of the bounds, cost more than they save.
    unsigned maxDim = std::max(image->width(), image->height());
    for (unsigned cell = 16; cell <= std::max(16u, maxDim); cell *= 2) {
      auto rects = imageCellRects(*image, cell, 2, 128);
      if (!rects) // Too fragmented at this cell size; try a coarser one.
        continue;
      uint64_t cellArea = 0;
      float bx0 = std::numeric_limits<float>::max(), by0 = std::numeric_limits<float>::max();
      float bx1 = 0, by1 = 0;
      for (RectF const& r : *rects) {
        cellArea += (uint64_t)((double)r.width() * (double)r.height());
        bx0 = std::min(bx0, r.xMin());
        bx1 = std::max(bx1, r.xMax());
        by0 = std::min(by0, r.yMin());
        by1 = std::max(by1, r.yMax());
      }
      uint64_t boundsArea = rects->empty() ? 0 : (uint64_t)((double)(bx1 - bx0) * (double)(by1 - by0));
      if (boundsArea > 0 && cellArea * 4 <= boundsArea * 3)
        result = rects;
      break;
    }
  }

  if (m_parallaxCells.size() > 1024)
    m_parallaxCells.clear();
  m_parallaxCells.set(path, result);
  return result;
}

Maybe<EnvironmentPainter::ParallaxOpaque> EnvironmentPainter::parallaxOpaque(AssetPath const& path, Vec2U textureSize) {
  if (auto found = m_parallaxOpaque.ptr(path))
    return *found;

  auto image = Root::singleton().assets()->tryImage(path);
  if (!image || image->size() != textureSize)
    return {};

  ParallaxOpaque result;
  if (image->pixelFormat() == PixelFormat::RGBA32 || image->pixelFormat() == PixelFormat::BGRA32) {
    unsigned const cell = 8;
    unsigned width = image->width(), height = image->height();
    unsigned cols = (width + cell - 1) / cell, rows = (height + cell - 1) / cell;
    List<uint8_t> opaque((size_t)cols * rows, 1);
    uint8_t const* data = image->data();
    for (unsigned y = 0; y < height; ++y) {
      uint8_t const* row = data + (size_t)y * width * 4;
      size_t rowBase = (size_t)(y / cell) * cols;
      for (unsigned x = 0; x < width; ++x)
        if (row[x * 4 + 3] != 255)
          opaque[rowBase + x / cell] = 0;
    }

    // Merge the opaque cells into rectangles: horizontal runs first, then identical runs on consecutive cell rows.
    struct Run { unsigned x0, x1, y0, y1; };
    List<Run> open, finished;
    for (unsigned cy = 0; cy < rows; ++cy) {
      List<Run> current;
      for (unsigned cx = 0; cx < cols;) {
        if (!opaque[(size_t)cy * cols + cx]) { ++cx; continue; }
        unsigned start = cx;
        while (cx < cols && opaque[(size_t)cy * cols + cx]) ++cx;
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

    // Keep the largest rectangles; a few big ones save more fill than many tiny ones cost to test.
    constexpr size_t MaxRects = 64;
    if (finished.size() > MaxRects) {
      std::partial_sort(finished.begin(), finished.begin() + MaxRects, finished.end(),
          [](Run const& a, Run const& b) {
            return (uint64_t)(a.x1 - a.x0) * (a.y1 - a.y0) > (uint64_t)(b.x1 - b.x0) * (b.y1 - b.y0);
          });
      finished.resize(MaxRects);
    }
    for (auto const& run : finished) {
      // Leave a 1 texel margin so bilinear filtering never blends with a transparent neighbour.
      float x0 = (float)run.x0 * cell + 1.0f;
      float x1 = (float)std::min(width, run.x1 * cell) - 1.0f;
      float y0 = (float)run.y0 * cell + 1.0f;
      float y1 = (float)std::min(height, run.y1 * cell) - 1.0f;
      if (x1 > x0 && y1 > y0) {
        result.empty = false;
        result.rects.append(RectF(Vec2F(x0, y0), Vec2F(x1, y1)));
      }
    }
  }

  if (m_parallaxOpaque.size() > 1024)
    m_parallaxOpaque.clear();
  m_parallaxOpaque.set(path, result);
  return result;
}

void EnvironmentPainter::renderStars(float pixelRatio, Vec2F const& screenSize, SkyRenderData const& sky, List<RectI> const* visibleScreenRects) {
  if (!sky.settings)
    return;

  float nightSkyAlpha = 1.0f - min(sky.dayLevel, sky.skyAlpha);
  if (nightSkyAlpha <= 0.0f)
    return;

  Vec4B color(255, 255, 255, 255 * nightSkyAlpha);

  Vec2F viewSize = screenSize / pixelRatio;
  Vec2F viewCenter = viewSize / 2;
  Vec2F viewMin = sky.starOffset - viewCenter;

  auto newStarsHash = starsHash(sky, viewSize);
  if (newStarsHash != m_starsHash) {
    m_starsHash = newStarsHash;
    setupStars(sky);
  }

  float screenBuffer = sky.settings.queryFloat("stars.screenBuffer");

  PolyF field = PolyF(RectF::withSize(viewMin, Vec2F(viewSize)).padded(screenBuffer));
  field.rotate(-sky.starRotation, Vec2F(sky.starOffset));

  Mat3F transform = Mat3F::identity();
  transform.translate(-viewMin);
  transform.rotate(sky.starRotation, viewCenter);

  int starTwinkleMin = sky.settings.queryInt("stars.twinkleMin");
  int starTwinkleMax = sky.settings.queryInt("stars.twinkleMax");
  size_t starTypesSize = sky.starTypes().size();

  auto stars = m_starGenerator->generate(field, [&](RandomSource& rand) {
    size_t starType = rand.randu32() % starTypesSize;
    float frameOffset = rand.randu32() % sky.starFrames + rand.randf(starTwinkleMin, starTwinkleMax);
    return pair<size_t, float>(starType, frameOffset);
  });

  RectF viewRect = RectF::withSize(Vec2F(), viewSize).padded(screenBuffer);

  auto& primitives = m_renderer->immediatePrimitives();

  for (auto& star : stars) {
    Vec2F screenPos = transform.transformVec2(star.first);
    if (viewRect.contains(screenPos)) {
      size_t starFrame = (size_t)(sky.epochTime + star.second.second) % sky.starFrames;
      auto const& texture = m_starTextures[star.second.first * sky.starFrames + starFrame];
      if (!texture) continue;
      Vec2F drawPos = screenPos * pixelRatio - Vec2F(texture->size()) / 2;
      if (visibleScreenRects) {
        RectF starRect = RectF::withSize(drawPos, Vec2F(texture->size()));
        bool visible = false;
        for (RectI const& r : *visibleScreenRects) {
          if (starRect.xMax() > (float)r.xMin() && starRect.xMin() < (float)r.xMax()
              && starRect.yMax() > (float)r.yMin() && starRect.yMin() < (float)r.yMax()) {
            visible = true;
            break;
          }
        }
        if (!visible)
          continue;
      }
      primitives.emplace_back(std::in_place_type_t<RenderQuad>(), texture, drawPos, 1.0, color, 0.0f);
    }
  }

  m_renderer->flush();
}

void EnvironmentPainter::renderDebrisFields(float viewPixelRatio, Vec2F const& viewScreenSize, SkyRenderData const& sky) {
  if (!sky.settings)
    return;

  if (sky.type == SkyType::Orbital || sky.type == SkyType::Warp) {
    Vec2F viewSize = viewScreenSize / viewPixelRatio;
    Vec2F viewCenter = viewSize / 2;
    Vec2D viewMin = Vec2D(sky.starOffset - viewCenter);

    Mat3F rotMatrix = Mat3F::rotation(sky.starRotation, viewCenter);

    // The debris is a pile of large, soft, overlapping sprites, which costs a lot of fill rate. When the
    // sprites are magnified on screen (view ratio above the configured minimum), draw it into a smaller buffer and
    // blend that over the world in one pass. The result is the same blend, just at a lower resolution.
    // A quarter resolution buffer is used at higher ratios, where the soft debris images still keep their detail.
    String previousEffect = m_renderer->currentEffectName();
    int resolutionDiv = 1;
    char const* compositeEffect = nullptr;
    auto tryResolution = [&](int div, char const* debrisEffect, char const* composite) -> bool {
      if (!m_renderer->switchEffectConfig(composite))
        return false;
      if (!m_renderer->switchEffectConfig(debrisEffect)) {
        m_renderer->switchEffectConfig(previousEffect);
        return false;
      }
      resolutionDiv = div;
      compositeEffect = composite;
      return true;
    };
    bool eighthRes = m_debrisHalfRes && m_debrisEighthRes && viewPixelRatio >= m_debrisEighthResMinRatio
        && tryResolution(8, "debris_eighth", "debris_eighth_composite");
    bool quarterRes = !eighthRes && m_debrisHalfRes && m_debrisQuarterRes && viewPixelRatio >= m_debrisQuarterResMinRatio
        && tryResolution(4, "debris_quarter", "debris_quarter_composite");
    if (!eighthRes && !quarterRes && m_debrisHalfRes && viewPixelRatio >= m_debrisHalfResMinRatio)
      tryResolution(2, "debris", "debris_composite");
    bool smallBuffer = resolutionDiv > 1;

    float pixelRatio = viewPixelRatio / (float)resolutionDiv;
    Vec2F screenSize = smallBuffer ? Vec2F(m_renderer->currentFrameBufferSize()) : viewScreenSize;

    // Fields are generated once and drawn in up to two passes. With a reduced-resolution buffer, the first pass
    // draws the soft images into it (pass 1); the images with hard-edged detail are drawn afterwards at full
    // resolution (pass 2), because a buffer that small cannot hold them and they shimmer as they move.
    List<function<void(int, float, Vec2F const&)>> fieldDraws;

    JsonArray debrisFields = sky.settings.queryArray("spaceDebrisFields");
    for (size_t i = 0; i < debrisFields.size(); ++i) {
      Json debrisField = debrisFields[i];

      Vec2F spaceDebrisVelocityRange = jsonToVec2F(debrisField.query("velocityRange"));
      float debrisXVel = staticRandomFloatRange(spaceDebrisVelocityRange[0], spaceDebrisVelocityRange[1], sky.skyParameters.seed, i, "DebrisFieldXVel");
      float debrisYVel = staticRandomFloatRange(spaceDebrisVelocityRange[0], spaceDebrisVelocityRange[1], sky.skyParameters.seed, i, "DebrisFieldYVel");

      // Translate the entire field to make the debris seem as though they are moving
      Vec2D velocityOffset = -Vec2D(debrisXVel, debrisYVel) * sky.epochTime;

      JsonArray imageOptions = debrisField.query("list").toArray();
      checkReloaded();
      struct DebrisImage {
        TexturePtr texture;
        Vec2F size;
        DebrisCells cells;
        DebrisCells softCells;
        DebrisCells sharpCells;
        bool sharp;
      };
      Vec2U biggest = Vec2U();
      auto imageInfoPtr = make_shared<HashMap<String, DebrisImage>>();
      for (Json const& json : imageOptions) {
        TexturePtr texture = m_textureGroup->loadTexture(*json.stringPtr());
        if (!texture) continue;
        biggest = biggest.piecewiseMax(texture->size());
        DebrisImage info{texture, Vec2F(texture->size()), {}, {}, {}, false};
        if (m_parallaxTrim || smallBuffer) {
          auto split = debrisCellSplit(*json.stringPtr(), texture->size());
          if (m_parallaxTrim)
            info.cells = split.all;
          info.softCells = split.soft;
          info.sharpCells = split.sharp;
          // Without cells the image is drawn whole, so it goes where its hard-edged detail needs it to.
          info.sharp = split.wholeSharp || !split.sharp->empty();
        }
        imageInfoPtr->insert(*json.stringPtr(), std::move(info));
      }

      float screenBuffer = ceil((float)biggest.max() * (float)Constants::sqrt2);
      PolyD field = PolyD(RectD::withSize(viewMin + velocityOffset, Vec2D(viewSize)).padded(screenBuffer));
      Vec2F debrisAngularVelocityRange = jsonToVec2F(debrisField.query("angularVelocityRange"));
      auto debrisItems = m_debrisGenerators[i]->generate(field,
          [&](RandomSource& rand) {
            StringView debrisImage = *rand.randFrom(imageOptions).stringPtr();
            float debrisAngularVelocity = rand.randf(debrisAngularVelocityRange[0], debrisAngularVelocityRange[1]);

            return pair<StringView, float>(debrisImage, debrisAngularVelocity);
          });
      auto itemsPtr = make_shared<decltype(debrisItems)>(std::move(debrisItems));

      Vec2D debrisPositionOffset = viewMin + velocityOffset;

      fieldDraws.append([this, &sky, rotMatrix, itemsPtr, imageInfoPtr, imageOptions, debrisPositionOffset]
          (int pass, float pixelRatio, Vec2F const& screenSize) {
        for (auto& debrisItem : *itemsPtr) {
          Vec2F debrisPosition = rotMatrix.transformVec2(Vec2F(debrisItem.first - debrisPositionOffset));

          // The field is padded by the biggest sprite on every side, so most of the generated
          // items are far off screen. Skip the ones whose rotated bounds can't reach the screen.
          auto infoIt = imageInfoPtr->find(debrisItem.second.first);
          if (infoIt == imageInfoPtr->end())
            continue;
          DebrisImage const& info = infoIt->second;
          bool wholeSprite = !info.cells;
          if (wholeSprite && ((pass == 1 && info.sharp) || (pass == 2 && !info.sharp)))
            continue;
          DebrisCells const& cellList = pass == 1 ? info.softCells : pass == 2 ? info.sharpCells : info.cells;
          if (!wholeSprite && (!cellList || cellList->empty()))
            continue;
          Vec2F spriteSize = info.size * pixelRatio;
          float radius = spriteSize.magnitude() / 2;
          Vec2F screenPosition = debrisPosition * pixelRatio;
          if (screenPosition[0] + radius < 0 || screenPosition[0] - radius > screenSize[0]
              || screenPosition[1] + radius < 0 || screenPosition[1] - radius > screenSize[1])
            continue;

          float debrisAngle = fmod(Constants::deg2rad * debrisItem.second.second * sky.epochTime, Constants::pi * 2) + sky.starRotation;

          if (wholeSprite) {
            drawOrbiter(pixelRatio, screenSize, sky, {SkyOrbiterType::SpaceDebris, 1.0f, debrisAngle, debrisItem.second.first, debrisPosition});
            continue;
          }

          // Draw only the parts of the image that have something in them, and only those that can be seen.
          Mat3F renderMatrix = Mat3F::rotation(debrisAngle, screenPosition);
          Vec2F halfSize = info.size / 2;
          for (RectF const& cell : *cellList) {
            Vec2F p0 = screenPosition + (cell.min() - halfSize) * pixelRatio;
            Vec2F p2 = screenPosition + (cell.max() - halfSize) * pixelRatio;
            Vec2F p1 = Vec2F(p2[0], p0[1]);
            Vec2F p3 = Vec2F(p0[0], p2[1]);
            p0 = renderMatrix.transformVec2(p0);
            p1 = renderMatrix.transformVec2(p1);
            p2 = renderMatrix.transformVec2(p2);
            p3 = renderMatrix.transformVec2(p3);
            float minX = std::min(std::min(p0[0], p1[0]), std::min(p2[0], p3[0]));
            float maxX = std::max(std::max(p0[0], p1[0]), std::max(p2[0], p3[0]));
            float minY = std::min(std::min(p0[1], p1[1]), std::min(p2[1], p3[1]));
            float maxY = std::max(std::max(p0[1], p1[1]), std::max(p2[1], p3[1]));
            if (maxX < 0 || minX > screenSize[0] || maxY < 0 || minY > screenSize[1])
              continue;
            m_renderer->immediatePrimitives().emplace_back(std::in_place_type_t<RenderQuad>(), info.texture,
                p0, Vec2F(cell.xMin(), cell.yMin()),
                p1, Vec2F(cell.xMax(), cell.yMin()),
                p2, Vec2F(cell.xMax(), cell.yMax()),
                p3, Vec2F(cell.xMin(), cell.yMax()),
                Vec4B(255, 255, 255, 255), 0.0f);
          }
        }
      });
    }

    for (auto& draw : fieldDraws)
      draw(smallBuffer ? 1 : 0, pixelRatio, screenSize);

    m_renderer->flush();

    if (smallBuffer) {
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
      m_renderer->switchEffectConfig(previousEffect);

      // Images with hard-edged detail go straight onto the world at full resolution.
      for (auto& draw : fieldDraws)
        draw(2, viewPixelRatio, viewScreenSize);
      m_renderer->flush();
    }

  }
}

// Rectangular cover of the screen areas where the sky stays visible, used to clip orbiter quads.
// The cover is a superset, so clipping only removes pixels that parallax or tiles paint over later.
bool EnvironmentPainter::orbiterClipRects(List<RectI> const* visibleScreenRects, int screenWidth, int screenHeight, List<RectI>& out) const {
  if (!visibleScreenRects || visibleScreenRects->empty() || screenWidth <= 0 || screenHeight <= 0)
    return false;

  double visibleArea = 0.0;
  for (RectI const& r : *visibleScreenRects) {
    int x0 = std::max(0, std::min(screenWidth, r.xMin()));
    int x1 = std::max(0, std::min(screenWidth, r.xMax()));
    int y0 = std::max(0, std::min(screenHeight, r.yMin()));
    int y1 = std::max(0, std::min(screenHeight, r.yMax()));
    if (x1 > x0 && y1 > y0)
      visibleArea += (double)(x1 - x0) * (double)(y1 - y0);
  }
  // Most of the sky is visible: clipping would save little.
  if (visibleArea <= 0.0 || visibleArea > (double)screenWidth * (double)screenHeight * 0.75)
    return false;

  // Try finer cells first; if the shape needs many rectangles, use coarser cells (the cover stays a
  // superset of the visible area, so only hidden pixels are drawn again).
  constexpr size_t MaxClipRects = 32;
  int maxDim = std::max(screenWidth, screenHeight);
  for (unsigned cell = 48; (int)cell <= maxDim || cell == 48; cell *= 2) {
    unsigned cols = (unsigned)((screenWidth + (int)cell - 1) / (int)cell);
    unsigned rows = (unsigned)((screenHeight + (int)cell - 1) / (int)cell);
    List<uint8_t> used((size_t)cols * rows, 0);
    for (RectI const& r : *visibleScreenRects) {
      int x0 = std::max(0, std::min(screenWidth, r.xMin()));
      int x1 = std::max(0, std::min(screenWidth, r.xMax()));
      int y0 = std::max(0, std::min(screenHeight, r.yMin()));
      int y1 = std::max(0, std::min(screenHeight, r.yMax()));
      if (x1 <= x0 || y1 <= y0)
        continue;
      unsigned cx0 = (unsigned)(x0 / (int)cell), cx1 = (unsigned)((x1 - 1) / (int)cell);
      unsigned cy0 = (unsigned)(y0 / (int)cell), cy1 = (unsigned)((y1 - 1) / (int)cell);
      for (unsigned cy = cy0; cy <= cy1; ++cy)
        for (unsigned cx = cx0; cx <= cx1; ++cx)
          used[(size_t)cy * cols + cx] = 1;
    }

    // Merge cells into rectangles: horizontal runs first, then identical runs on consecutive rows.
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

    if (finished.empty())
      return false;
    if (finished.size() > MaxClipRects) {
      if ((int)cell >= maxDim)
        return false;
      continue;
    }

    // One coarse rectangle covering the whole screen saves nothing; let the caller draw normally.
    if (finished.size() == 1 && finished[0].x0 == 0 && finished[0].y0 == 0 && finished[0].x1 == cols
        && finished[0].y1 == rows)
      return false;

    for (auto const& run : finished) {
      int x0 = std::min(screenWidth, (int)(run.x0 * cell));
      int x1 = std::min(screenWidth, (int)(run.x1 * cell));
      int y0 = std::min(screenHeight, (int)(run.y0 * cell));
      int y1 = std::min(screenHeight, (int)(run.y1 * cell));
      if (x1 > x0 && y1 > y0)
        out.append(RectI(x0, y0, x1, y1));
    }
    return !out.empty();
  }
  return false;
}

void EnvironmentPainter::renderOrbiters(List<SkyOrbiter> const& orbiters, float pixelRatio, Vec2F const& screenSize, SkyRenderData const& sky, List<RectI> const* visibleScreenRects) {
  List<RectI> clipRects;
  if (!m_orbiterClip || !orbiterClipRects(visibleScreenRects, (int)screenSize[0], (int)screenSize[1], clipRects)) {
    for (auto const& orbiter : orbiters)
      drawOrbiter(pixelRatio, screenSize, sky, orbiter, visibleScreenRects);
    m_renderer->flush();
    return;
  }

  // Clip the sprite quads as geometry instead of using one scissor state change and flush per
  // rectangle. All orbiters stay in one batch and in their original order, and the drawn pixels are
  // the same as with scissor clipping.
  for (auto const& orbiter : orbiters) {
    // The Sun and its rays are already limited to the visible sky area by their own clipping.
    if (orbiter.type == SkyOrbiterType::Sun) {
      drawOrbiter(pixelRatio, screenSize, sky, orbiter, visibleScreenRects);
      continue;
    }

    OrbiterGeometry geom;
    if (!orbiterGeometry(pixelRatio, screenSize, sky, orbiter, geom))
      continue;
    for (auto const& quad : geom.quads) {
      float bx0 = std::min(std::min(quad.pos[0][0], quad.pos[1][0]), std::min(quad.pos[2][0], quad.pos[3][0]));
      float bx1 = std::max(std::max(quad.pos[0][0], quad.pos[1][0]), std::max(quad.pos[2][0], quad.pos[3][0]));
      float by0 = std::min(std::min(quad.pos[0][1], quad.pos[1][1]), std::min(quad.pos[2][1], quad.pos[3][1]));
      float by1 = std::max(std::max(quad.pos[0][1], quad.pos[1][1]), std::max(quad.pos[2][1], quad.pos[3][1]));
      for (RectI const& rect : clipRects) {
        if (bx1 <= (float)rect.xMin() || bx0 >= (float)rect.xMax() || by1 <= (float)rect.yMin() || by0 >= (float)rect.yMax())
          continue;
        appendClippedTexturedQuad(m_renderer, geom.texture, geom.color, quad.pos, quad.uv,
            Vec2F((float)rect.xMin(), (float)rect.yMin()), Vec2F((float)(rect.xMax() - rect.xMin()), (float)(rect.yMax() - rect.yMin())));
      }
    }
  }
  m_renderer->flush();
}

void EnvironmentPainter::renderBackOrbiters(float pixelRatio, Vec2F const& screenSize, SkyRenderData const& sky, List<RectI> const* visibleScreenRects) {
  checkReloaded();
  renderOrbiters(sky.backOrbiters(screenSize / pixelRatio), pixelRatio, screenSize, sky, visibleScreenRects);
}

void EnvironmentPainter::renderPlanetHorizon(float pixelRatio, Vec2F const& screenSize, SkyRenderData const& sky) {
  auto planetHorizon = sky.worldHorizon(screenSize / pixelRatio);
  if (planetHorizon.empty())
    return;

  checkReloaded();

  // Can't bail sooner, need to queue all textures
  bool allLoaded = true;
  for (auto const& layer : planetHorizon.layers) {
    if (!m_textureGroup->tryTexture(layer.first) || !m_textureGroup->tryTexture(layer.second))
      allLoaded = false;
  }

  if (!allLoaded)
    return;

  float planetPixelRatio = pixelRatio * planetHorizon.scale;
  Vec2F center = planetHorizon.center * pixelRatio;
  Mat3F rotation = Mat3F::rotation(planetHorizon.rotation, center);

  auto& primitives = m_renderer->immediatePrimitives();

  auto appendLayerImage = [&](TexturePtr texture, String const& imagePath, Vec2F base) {
    Vec2F textureSize(texture->size());
    RectF uv = RectF::withSize(Vec2F(), textureSize);
    if (m_parallaxTrim) {
      auto bounds = parallaxBounds(AssetPath(imagePath), texture->size());
      if (bounds) {
        if (bounds->empty)
          return;
        uv = bounds->rect;
      }
    }
    // Same quad as the full image, cropped to its non-transparent rectangle.
    Vec2F p0 = rotation.transformVec2(base + Vec2F(uv.min()[0], uv.min()[1]) * planetPixelRatio);
    Vec2F p1 = rotation.transformVec2(base + Vec2F(uv.max()[0], uv.min()[1]) * planetPixelRatio);
    Vec2F p2 = rotation.transformVec2(base + Vec2F(uv.max()[0], uv.max()[1]) * planetPixelRatio);
    Vec2F p3 = rotation.transformVec2(base + Vec2F(uv.min()[0], uv.max()[1]) * planetPixelRatio);
    primitives.emplace_back(std::in_place_type_t<RenderQuad>(), std::move(texture),
        p0, Vec2F(uv.min()[0], uv.min()[1]),
        p1, Vec2F(uv.max()[0], uv.min()[1]),
        p2, Vec2F(uv.max()[0], uv.max()[1]),
        p3, Vec2F(uv.min()[0], uv.max()[1]), Vec4B::filled(255), 0.0f);
  };

  for (auto const& layer : planetHorizon.layers) {
    TexturePtr leftTexture = m_textureGroup->loadTexture(layer.first);
    if (!leftTexture) continue;
    Vec2F leftTextureSize(leftTexture->size());
    TexturePtr rightTexture = m_textureGroup->loadTexture(layer.second);
    if (!rightTexture) continue;
    Vec2F rightTextureSize(rightTexture->size());

    Vec2F leftLayer = center;
    leftLayer[0] -= leftTextureSize[0] * planetPixelRatio;
    appendLayerImage(std::move(leftTexture), layer.first, leftLayer);

    appendLayerImage(std::move(rightTexture), layer.second, center);
  }

  m_renderer->flush();
}

void EnvironmentPainter::renderFrontOrbiters(float pixelRatio, Vec2F const& screenSize, SkyRenderData const& sky, List<RectI> const* visibleScreenRects) {
  checkReloaded();
  renderOrbiters(sky.frontOrbiters(screenSize / pixelRatio), pixelRatio, screenSize, sky, visibleScreenRects);
}

void EnvironmentPainter::renderSky(Vec2F const& screenSize, SkyRenderData const& sky, List<RectI> const* visibleScreenRects) {
  auto& primitives = m_renderer->immediatePrimitives();
  Vec4B topColor = sky.topRectColor.toRgba();
  Vec4B bottomColor = sky.bottomRectColor.toRgba();

  // A sky with zero alpha blends nothing; do not draw it. A fully opaque sky replaces every pixel,
  // so it needs no read of the destination.
  if (topColor[3] != 0 || bottomColor[3] != 0) {
    // The gradient is linear in y, so a sub-rectangle uses the colours interpolated at its two edges.
    auto colorAt = [&](int y) -> Vec4B {
      double t = (double)y / std::max((double)screenSize[1], 1.0);
      t = std::min(1.0, std::max(0.0, t));
      int c[4];
      for (int i = 0; i < 4; ++i)
        c[i] = (int)std::lround(bottomColor[i] + ((double)topColor[i] - (double)bottomColor[i]) * t);
      return Vec4B(c[0], c[1], c[2], c[3]);
    };
    if (visibleScreenRects) {
      // Opaque tiles drawn later cover these pixels, so only shade the screen areas they leave visible.
      for (RectI const& r : *visibleScreenRects) {
        if (r.xMax() <= r.xMin() || r.yMax() <= r.yMin())
          continue;
        Vec4B startColor = colorAt(r.yMin());
        Vec4B endColor = colorAt(r.yMax());
        primitives.emplace_back(std::in_place_type_t<RenderQuad>(), TexturePtr(),
            RenderVertex{Vec2F((float)r.xMin(), (float)r.yMin()), Vec2F(), startColor, 0.0f},
            RenderVertex{Vec2F((float)r.xMax(), (float)r.yMin()), Vec2F(), startColor, 0.0f},
            RenderVertex{Vec2F((float)r.xMax(), (float)r.yMax()), Vec2F(), endColor, 0.0f},
            RenderVertex{Vec2F((float)r.xMin(), (float)r.yMax()), Vec2F(), endColor, 0.0f});
      }
    } else {
      primitives.emplace_back(std::in_place_type_t<RenderQuad>(), TexturePtr(),
          RenderVertex{Vec2F(0, 0), Vec2F(), bottomColor, 0.0f},
          RenderVertex{Vec2F(screenSize[0], 0), Vec2F(), bottomColor, 0.0f},
          RenderVertex{screenSize, Vec2F(), topColor, 0.0f},
          RenderVertex{Vec2F(0, screenSize[1]), Vec2F(), topColor, 0.0f});
    }
    bool opaque = topColor[3] == 255 && bottomColor[3] == 255;
    if (opaque)
      m_renderer->setBlendModeOverride(BlendMode::Replace);
    m_renderer->flush();
    if (opaque)
      m_renderer->setBlendModeOverride({});
  }

  // Flash overlay for Interstellar travel. A fully transparent quad draws nothing, so skip it
  // instead of blending a screen-sized quad into the framebuffer every frame.
  Vec4B flashColor = sky.flashColor.toRgba();
  if (flashColor[3] != 0) {
    primitives.emplace_back(std::in_place_type_t<RenderQuad>(), RectF(Vec2F(), screenSize), flashColor, 0.0f);
    m_renderer->flush();
  }
}

// TODO: Fix this to work with decimal zoom levels. Currently, the clouds shake rapidly when interpolating between zoom levels.
void EnvironmentPainter::clearParallaxPlan() {
  m_parallaxPlan.clear();
  m_parallaxOccluders.clear();
  m_parallaxPlanned = false;
}

// Works out which parallax quads are visible, without drawing anything. Run before the sky so that
// the sky can skip the screen areas an opaque parallax layer will cover.
void EnvironmentPainter::planParallaxLayers(
    Vec2F parallaxWorldPosition, WorldCamera const& camera, ParallaxLayers const& layers, SkyRenderData const& sky,
    List<RectI> const* visibleScreenRects) {

  // Note: the "parallax space" referenced below is a grid where the scale of each cell is the size of the parallax image

  clearParallaxPlan();
  m_parallaxPlanned = true;

  checkReloaded();

  using PendingQuad = ParallaxPendingQuad;
  using PendingLayer = ParallaxPendingLayer;
  // Nothing to draw when tiles cover the whole screen: every parallax pixel would be hidden.
  if (visibleScreenRects && visibleScreenRects->empty())
    return;

  auto& pending = m_parallaxPlan;
  Vec2F screenSize = Vec2F(camera.screenSize());

  for (auto& layer : layers) {
    if (layer.alpha == 0)
      continue;

    PendingLayer pendingLayer;
    Vec4B drawColor;
    if (layer.unlit || layer.lightMapped)
      drawColor = Vec4B(255, 255, 255, floor(255 * layer.alpha));
    else
      drawColor = Vec4B(sky.environmentLight.toRgb(), floor(255 * layer.alpha));

    Vec2F parallaxValue = layer.parallaxValue;
    Vec2B parallaxRepeat = layer.repeat;
    Vec2F parallaxOrigin = {0.0f, layer.verticalOrigin};

    AssetPath first = layer.textures.first();
    first.directives <<= layer.directives;
    auto texture = m_textureGroup->loadTexture(first);
    if (!texture) continue;
    Vec2F parallaxSize = Vec2F(texture->size());
    Vec2F parallaxPixels = parallaxSize * camera.pixelRatio();

    // texture offset in *screen pixel space*
    Vec2F parallaxOffset = layer.parallaxOffset * camera.pixelRatio();
    if (layer.speed[0] != 0) {
      double drift = fmod((double)layer.speed[0] * (sky.epochTime / (double)sky.dayLength), (double)parallaxSize[0]);
      parallaxOffset[0] = fmod(parallaxOffset[0] + drift * camera.pixelRatio(), parallaxPixels[0]);
    }
    if (layer.speed[1] != 0) {
      double drift = fmod((double)layer.speed[1] * (sky.epochTime / (double)sky.dayLength), (double)parallaxSize[1]);
      parallaxOffset[1] = fmod(parallaxOffset[1] + drift * camera.pixelRatio(), parallaxPixels[1]);
    }

    // parallax camera world position in *parallax space*
    Vec2F parallaxCameraCenter = parallaxWorldPosition - parallaxOrigin;
    parallaxCameraCenter =
        Vec2F((((parallaxCameraCenter[0] / parallaxPixels[0]) * TilePixels) * camera.pixelRatio()) / parallaxValue[0],
            (((parallaxCameraCenter[1] / parallaxPixels[1]) * TilePixels) * camera.pixelRatio()) / parallaxValue[1]);

    // width / height of screen in *parallax space*
    float parallaxScreenWidth = camera.screenSize()[0] / parallaxPixels[0];
    float parallaxScreenHeight = camera.screenSize()[1] / parallaxPixels[1];

    // screen world position in *parallax space*
    float parallaxScreenLeft = parallaxCameraCenter[0] - parallaxScreenWidth / 2.0;
    float parallaxScreenBottom = parallaxCameraCenter[1] - parallaxScreenHeight / 2.0;

    // screen boundary world positions in *parallax space*
    Vec2F parallaxScreenOffset = parallaxOffset.piecewiseDivide(parallaxPixels);
    int left = floor(parallaxScreenLeft + parallaxScreenOffset[0]);
    int bottom = floor(parallaxScreenBottom + parallaxScreenOffset[1]);
    int right = ceil(parallaxScreenLeft + parallaxScreenWidth + parallaxScreenOffset[0]);
    int top = ceil(parallaxScreenBottom + parallaxScreenHeight + parallaxScreenOffset[1]);

    // positions to start tiling in *screen pixel space*
    float pixelLeft = (left - parallaxScreenLeft) * parallaxPixels[0] - parallaxOffset[0];
    float pixelBottom = (bottom - parallaxScreenBottom) * parallaxPixels[1] - parallaxOffset[1];

    // vertical top and bottom cutoff points in *parallax space*
    float tileLimitTop = top;
    if (layer.tileLimitTop)
      tileLimitTop = (layer.parallaxOffset[1] - layer.tileLimitTop.value()) / parallaxSize[1];
    float tileLimitBottom = bottom;
    if (layer.tileLimitBottom)
      tileLimitBottom = (layer.parallaxOffset[1] - layer.tileLimitBottom.value()) / parallaxSize[1];

    float lightMapMultiplier = (!layer.unlit && layer.lightMapped) ? 1.0f : 0.0f;

    // Non-transparent bounds and opaque area per texture; resolved lazily once the texture is available.
    struct Trim {
      bool boundsResolved = false;
      Maybe<ParallaxBounds> bounds;
      bool opaqueResolved = false;
      Maybe<ParallaxOpaque> opaque;
    };
    List<Trim> trims(layer.textures.size());

    for (int y = bottom; y <= top; ++y) {
      if (!(parallaxRepeat[1] || y == 0) || y > tileLimitTop || y + 1 < tileLimitBottom)
        continue;
      for (int x = left; x <= right; ++x) {
        if (!(parallaxRepeat[0] || x == 0))
          continue;
        float pixelTileLeft = pixelLeft + (x - left) * parallaxPixels[0];
        float pixelTileBottom = pixelBottom + (y - bottom) * parallaxPixels[1];

        Vec2F anchorPoint(pixelTileLeft, pixelTileBottom);

        RectF subImage = RectF::withSize(Vec2F(), parallaxSize);
        if (tileLimitTop != top && y + 1 > tileLimitTop)
          subImage.setYMin(parallaxSize[1] * (1.0f - fpart(tileLimitTop)));
        if (tileLimitBottom != bottom && y < tileLimitBottom)
          anchorPoint[1] += fpart(tileLimitBottom) * parallaxPixels[1];

        for (size_t textureIndex = 0; textureIndex < layer.textures.size(); ++textureIndex) {
          AssetPath withDirectives = layer.textures[textureIndex];
          withDirectives.directives <<= layer.directives;
          if (auto texture = m_textureGroup->tryTexture(withDirectives)) {
            float pixelRatio = camera.pixelRatio();
            RectF quadSub = subImage;
            Vec2F quadAnchor = anchorPoint;
            if (m_parallaxTrim) {
              auto& trim = trims[textureIndex];
              if (!trim.boundsResolved) {
                trim.bounds = parallaxBounds(withDirectives, texture->size());
                trim.boundsResolved = true;
              }
              if (trim.bounds) {
                if (trim.bounds->empty)
                  continue;
                Vec2F cropMin = subImage.min().piecewiseMax(trim.bounds->rect.min());
                Vec2F cropMax = subImage.max().piecewiseMin(trim.bounds->rect.max());
                if (cropMax[0] <= cropMin[0] || cropMax[1] <= cropMin[1])
                  continue;
                quadAnchor = anchorPoint + (cropMin - subImage.min()) * pixelRatio;
                quadSub = RectF(cropMin, cropMax);
              }
            }
            RectF drawRect = RectF::withSize(quadAnchor, quadSub.size() * pixelRatio);
            if (drawRect.xMax() <= 0.0f || drawRect.xMin() >= screenSize[0] || drawRect.yMax() <= 0.0f || drawRect.yMin() >= screenSize[1])
              continue;

            // The last texture of a layer is drawn on top of the others, so where it is fully opaque the
            // whole layer hides everything below it, whatever the other textures of the layer draw.
            if (m_parallaxTrim && textureIndex + 1 == layer.textures.size() && drawColor[3] == 255) {
              auto& trim = trims[textureIndex];
              if (!trim.opaqueResolved) {
                trim.opaque = parallaxOpaque(withDirectives, texture->size());
                trim.opaqueResolved = true;
              }
              if (trim.opaque && !trim.opaque->empty) {
                for (RectF const& texRect : trim.opaque->rects) {
                  RectF opaqueRect = texRect;
                  opaqueRect.limit(quadSub);
                  if (opaqueRect.isEmpty())
                    continue;
                  float x0 = anchorPoint[0] + (opaqueRect.xMin() - subImage.min()[0]) * pixelRatio;
                  float x1 = anchorPoint[0] + (opaqueRect.xMax() - subImage.min()[0]) * pixelRatio;
                  float y0 = anchorPoint[1] + (opaqueRect.yMin() - subImage.min()[1]) * pixelRatio;
                  float y1 = anchorPoint[1] + (opaqueRect.yMax() - subImage.min()[1]) * pixelRatio;
                  // Pixels whose centers lie inside [x0, x1) x [y0, y1), kept 1 pixel away from the edges.
                  int ix0 = std::max(0, (int)std::ceil(x0 - 0.5f) + 1);
                  int ix1 = std::min((int)screenSize[0], (int)std::ceil(x1 - 0.5f) - 1);
                  int iy0 = std::max(0, (int)std::ceil(y0 - 0.5f) + 1);
                  int iy1 = std::min((int)screenSize[1], (int)std::ceil(y1 - 0.5f) - 1);
                  if (ix1 > ix0 && iy1 > iy0 && pendingLayer.opaque.size() < 256)
                    pendingLayer.opaque.append(RectI(ix0, iy0, ix1, iy1));
                }
              }
            }
            PendingQuad quad{texture, drawRect, quadSub, drawColor, lightMapMultiplier};
            auto appendQuadParts = [&](PendingQuad const& part) {
              if (visibleScreenRects) {
                // Tiles are drawn on top of every parallax layer, so only keep the parts of the quad that are
                // not covered by an opaque tile.
                int qx0 = std::max(0, (int)std::ceil(part.screen.xMin() - 0.5f));
                int qx1 = std::min((int)screenSize[0], (int)std::ceil(part.screen.xMax() - 0.5f));
                int qy0 = std::max(0, (int)std::ceil(part.screen.yMin() - 0.5f));
                int qy1 = std::min((int)screenSize[1], (int)std::ceil(part.screen.yMax() - 0.5f));
                if (qx1 <= qx0 || qy1 <= qy0)
                  return;
                double invPixelRatio = 1.0 / (double)pixelRatio;
                for (RectI const& vis : *visibleScreenRects) {
                  int rx0 = std::max(qx0, vis.xMin()), rx1 = std::min(qx1, vis.xMax());
                  int ry0 = std::max(qy0, vis.yMin()), ry1 = std::min(qy1, vis.yMax());
                  if (rx1 <= rx0 || ry1 <= ry0)
                    continue;
                  double u0 = (double)part.uv.min()[0] + ((double)rx0 - (double)part.screen.min()[0]) * invPixelRatio;
                  double u1 = (double)part.uv.min()[0] + ((double)rx1 - (double)part.screen.min()[0]) * invPixelRatio;
                  double v0 = (double)part.uv.min()[1] + ((double)ry0 - (double)part.screen.min()[1]) * invPixelRatio;
                  double v1 = (double)part.uv.min()[1] + ((double)ry1 - (double)part.screen.min()[1]) * invPixelRatio;
                  pendingLayer.quads.append(PendingQuad{part.texture,
                      RectF((float)rx0, (float)ry0, (float)rx1, (float)ry1),
                      RectF(Vec2F((float)u0, (float)v0), Vec2F((float)u1, (float)v1)),
                      part.color,
                      part.lightMapMultiplier});
                }
              } else {
                pendingLayer.quads.append(part);
              }
            };
            ParallaxCells cells;
            if (m_parallaxTrim)
              cells = parallaxCells(withDirectives, texture->size());
            if (cells) {
              // Draw only the parts of the image that have something in them (same picture, less fill).
              for (RectF const& cellRect : *cells) {
                Vec2F cmin = cellRect.min().piecewiseMax(quad.uv.min());
                Vec2F cmax = cellRect.max().piecewiseMin(quad.uv.max());
                if (cmax[0] <= cmin[0] || cmax[1] <= cmin[1])
                  continue;
                appendQuadParts(PendingQuad{quad.texture,
                    RectF::withSize(quad.screen.min() + (cmin - quad.uv.min()) * pixelRatio, (cmax - cmin) * pixelRatio),
                    RectF(cmin, cmax),
                    quad.color,
                    quad.lightMapMultiplier});
              }
            } else {
              appendQuadParts(quad);
            }
          }
        }
      }
    }

    pending.append(std::move(pendingLayer));
  }

  // Clip every quad against the opaque screen areas of the layers above it, so hidden pixels are
  // not shaded or blended at all. Then draw the layers in the original (back to front) order.
  constexpr size_t MaxPieces = 256;
  auto& occluders = m_parallaxOccluders;
  int screenW = (int)screenSize[0], screenH = (int)screenSize[1];
  for (size_t li = pending.size(); li-- > 0;) {
    auto& layer = pending[li];
    List<OccluderStrip> strips;
    bool stripsBuilt = false;
    for (auto const& quad : layer.quads) {
      RectF const& screen = quad.screen;
      int qx0 = std::max(0, (int)std::ceil(screen.xMin() - 0.5f));
      int qx1 = std::min(screenW, (int)std::ceil(screen.xMax() - 0.5f));
      int qy0 = std::max(0, (int)std::ceil(screen.yMin() - 0.5f));
      int qy1 = std::min(screenH, (int)std::ceil(screen.yMax() - 0.5f));
      if (qx1 <= qx0 || qy1 <= qy0)
        continue;

      bool overlapped = false;
      for (auto const& occ : occluders) {
        if (occ.xMax() <= qx0 || occ.xMin() >= qx1 || occ.yMax() <= qy0 || occ.yMin() >= qy1)
          continue;
        overlapped = true;
        break;
      }
      if (!overlapped) {
        layer.visible.append(quad);
        continue;
      }

      if (!stripsBuilt) {
        strips = buildOccluderStrips(occluders, screenW, screenH);
        stripsBuilt = true;
      }
      List<RectI> pieces;
      if (!appendUnoccludedRects(RectI(qx0, qy0, qx1, qy1), strips, MaxPieces, pieces)) {
        // Too fragmented to split cheaply; drawing the whole quad is always safe.
        layer.visible.append(quad);
        continue;
      }

      double invPixelRatio = 1.0 / (double)camera.pixelRatio();
      for (auto const& r : pieces) {
        if (r.xMax() <= r.xMin() || r.yMax() <= r.yMin())
          continue;
        double u0 = (double)quad.uv.min()[0] + ((double)r.xMin() - (double)screen.min()[0]) * invPixelRatio;
        double u1 = (double)quad.uv.min()[0] + ((double)r.xMax() - (double)screen.min()[0]) * invPixelRatio;
        double v0 = (double)quad.uv.min()[1] + ((double)r.yMin() - (double)screen.min()[1]) * invPixelRatio;
        double v1 = (double)quad.uv.min()[1] + ((double)r.yMax() - (double)screen.min()[1]) * invPixelRatio;
        layer.visible.append(PendingQuad{quad.texture,
            RectF((float)r.xMin(), (float)r.yMin(), (float)r.xMax(), (float)r.yMax()),
            RectF(Vec2F((float)u0, (float)v0), Vec2F((float)u1, (float)v1)),
            quad.color,
            quad.lightMapMultiplier});
      }
    }
    for (auto const& occ : layer.opaque) {
      if (occluders.size() >= 1024)
        break;
      occluders.append(occ);
    }
  }

}

List<RectI> EnvironmentPainter::visibleRectsOutsideOpaqueParallax(List<RectI> const& visibleRects, int screenWidth, int screenHeight, size_t maxPieces, bool& ok) const {
  List<RectI> result;
  ok = true;
  if (m_parallaxOccluders.empty()) {
    result = visibleRects;
    return result;
  }
  List<OccluderStrip> strips = buildOccluderStrips(m_parallaxOccluders, screenWidth, screenHeight);
  if (strips.empty()) {
    result = visibleRects;
    return result;
  }
  for (RectI const& r : visibleRects) {
    int x0 = std::max(0, std::min(screenWidth, r.xMin()));
    int x1 = std::max(0, std::min(screenWidth, r.xMax()));
    int y0 = std::max(0, std::min(screenHeight, r.yMin()));
    int y1 = std::max(0, std::min(screenHeight, r.yMax()));
    if (x1 <= x0 || y1 <= y0)
      continue;
    if (!appendUnoccludedRects(RectI(x0, y0, x1, y1), strips, maxPieces, result)) {
      ok = false;
      result.clear();
      return result;
    }
  }
  return result;
}

void EnvironmentPainter::setParallaxFastShader(bool enabled) {
  m_parallaxFastShader = enabled;
}

void EnvironmentPainter::renderParallaxLayers(
    Vec2F parallaxWorldPosition, WorldCamera const& camera, ParallaxLayers const& layers, SkyRenderData const& sky,
    List<RectI> const* visibleScreenRects) {
  if (!m_parallaxPlanned)
    planParallaxLayers(parallaxWorldPosition, camera, layers, sky, visibleScreenRects);

  auto& primitives = m_renderer->immediatePrimitives();

  // world_parallax has the same output as world.frag for quads without light map, with much less shader
  // to run per pixel. Light mapped layers need world.frag.
  bool fastShader = m_parallaxFastShader;
  for (auto const& layer : m_parallaxPlan) {
    for (auto const& quad : layer.visible)
      fastShader = fastShader && quad.lightMapMultiplier == 0.0f;
  }
  String previousEffect = m_renderer->currentEffectName();
  fastShader = fastShader && previousEffect == "world" && m_renderer->copyEffectState("world", "world_parallax")
      && m_renderer->switchEffectConfig("world_parallax");

  for (auto& layer : m_parallaxPlan) {
    for (auto& quad : layer.visible) {
      primitives.emplace_back(std::in_place_type_t<RenderQuad>(), std::move(quad.texture),
          RenderVertex{quad.screen.min(), quad.uv.min(), quad.color, quad.lightMapMultiplier},
          RenderVertex{{quad.screen.xMax(), quad.screen.yMin()}, {quad.uv.xMax(), quad.uv.yMin()}, quad.color, quad.lightMapMultiplier},
          RenderVertex{quad.screen.max(), quad.uv.max(), quad.color, quad.lightMapMultiplier},
          RenderVertex{{quad.screen.xMin(), quad.screen.yMax()}, {quad.uv.xMin(), quad.uv.yMax()}, quad.color, quad.lightMapMultiplier});
    }
  }

  m_renderer->flush();
  if (fastShader)
    m_renderer->switchEffectConfig(previousEffect);
  clearParallaxPlan();
}

void EnvironmentPainter::cleanup(int64_t textureTimeout) {
  m_textureGroup->cleanup(textureTimeout);
}

void EnvironmentPainter::drawRays(float pixelRatio, SkyRenderData const& sky, Vec2F start, float length, double time, float alpha, Vec2F const& screenSize, List<RectI> const* visibleScreenRects) {
  // No rays to draw when the sun's contribution is zero; skip the per-ray loop entirely.
  if (alpha <= 0.0f)
    return;

  // Splitting every ray into many tiny pieces for a highly fragmented but almost fully visible area costs
  // more in geometry than it saves in hidden pixels; in that case draw the rays over the whole screen.
  List<RectI> const* rayRects = visibleScreenRects;
  if (visibleScreenRects && !visibleScreenRects->empty()) {
    double visibleArea = 0.0;
    for (RectI const& r : *visibleScreenRects) {
      int x0 = std::max(0, std::min((int)screenSize[0], r.xMin()));
      int x1 = std::max(0, std::min((int)screenSize[0], r.xMax()));
      int y0 = std::max(0, std::min((int)screenSize[1], r.yMin()));
      int y1 = std::max(0, std::min((int)screenSize[1], r.yMax()));
      if (x1 > x0 && y1 > y0)
        visibleArea += (double)(x1 - x0) * (double)(y1 - y0);
    }
    double screenArea = (double)screenSize[0] * (double)screenSize[1];
    if (visibleScreenRects->size() > 64 && visibleArea > screenArea * 0.85)
      rayRects = nullptr;
  }

  // Rays are untextured triangles with only a vertex colour, so use a lighter shader than world.frag
  // (same output, less per-pixel work and fewer interpolants). Falls back to the current shader.
  bool rayEffect = false;
  String previousEffect = m_renderer->currentEffectName();
  if (previousEffect == "world" && m_renderer->copyEffectState("world", "world_rays")
      && m_renderer->switchEffectConfig("world_rays"))
    rayEffect = true;

  // All magic constants are either 2PI or arbritrary to allow the Perlin to act
  // as a PRNG
  float sectorWidth = 2 * Constants::pi / RayCount; // Radians
  Vec3B color = sky.topRectColor.toRgb();

  for (int i = 0; i < RayCount; i++)
    drawRay(pixelRatio,
        sky,
        start,
        sectorWidth * (std::abs(m_rayPerlin.get(i * 25)) * RayWidthVariance + RayMinWidth),
        length,
        i * sectorWidth + m_rayPerlin.get(i * 314) * RayAngleVariance,
        time,
        color,
        alpha,
        screenSize,
        rayRects);

  m_renderer->flush();
  if (rayEffect)
    m_renderer->switchEffectConfig(previousEffect);
}

void EnvironmentPainter::drawRay(float pixelRatio,
    SkyRenderData const& sky,
    Vec2F start,
    float width,
    float length,
    float angle,
    double time,
    Vec3B color,
    float alpha,
    Vec2F const& screenSize,
    List<RectI> const* visibleScreenRects) {
  // All magic constants are arbritrary to allow the Perlin to act as a PRNG

  float currentTime = sky.timeOfDay / sky.dayLength;
  float timeSinceSunEvent = std::min(std::abs(currentTime - SunriseTime), std::abs(currentTime - SunsetTime));
  float percentFaded = MaxFade * (1.0f - std::min(1.0f, std::pow(timeSinceSunEvent / SunFadeRate, 2.0f)));
  // Gets the current average sky color
  color = (Vec3B)((Vec3F)color * (1 - percentFaded) + (Vec3F)sky.mainSkyColor.toRgb() * percentFaded);
  // Sum is used to vary the ray intensity based on sky color
  // Rays show up more on darker backgrounds, so this scales to remove that
  float sum = std::pow((color[0] + color[1]) * RayColorDependenceScale, RayColorDependenceLevel);
  Vec4B sideAlphaA(RayColor,
      (int)(RayMinUnscaledAlpha + std::abs(m_rayPerlin.get(angle * 896 + time * 30) * RayUnscaledAlphaVariance)) * sum * alpha);
  Vec4B sideAlphaB(RayColor,
      (int)(RayMinUnscaledAlpha + std::abs(m_rayPerlin.get(angle * 626 + time * 30) * RayUnscaledAlphaVariance)) * sum * alpha);
  // A quad that blends nothing is invisible; do not send it to the GPU.
  if (sideAlphaA[3] == 0 && sideAlphaB[3] == 0)
    return;

  Vec2F farDirectionA(std::cos(angle + width), std::sin(angle + width));
  Vec2F nearDirectionA = farDirectionA * (SunRadius * pixelRatio);
  Vec2F farDirectionB(std::cos(angle), std::sin(angle));
  Vec2F nearDirectionB = farDirectionB * (SunRadius * pixelRatio);
  Vec2F farA = start + farDirectionA * length;
  Vec2F nearA = start + nearDirectionA;
  Vec2F nearB = start + nearDirectionB;
  Vec2F farB = start + farDirectionB * length;

  // Same two triangles as the old quad, cropped to the screen (and, when tiles cover part of it, to the
  // screen areas the tiles leave visible, so hidden pixels are not shaded).
  auto emitRayTriangle = [&](Vec2F const& a, int aa, Vec2F const& b, int ab, Vec2F const& c, int ac) {
    if (!visibleScreenRects || visibleScreenRects->empty()) {
      appendClippedRayTriangle(m_renderer, screenSize, RayColor, a, aa, b, ab, c, ac);
      return;
    }
    for (RectI const& r : *visibleScreenRects) {
      if (r.xMax() <= r.xMin() || r.yMax() <= r.yMin())
        continue;
      Vec2F origin((float)r.xMin(), (float)r.yMin());
      Vec2F size((float)(r.xMax() - r.xMin()), (float)(r.yMax() - r.yMin()));
      appendClippedRayTriangleRect(m_renderer, origin, size, RayColor, a - origin, aa, b - origin, ab, c - origin, ac);
    }
  };
  emitRayTriangle(farA, 0, nearA, sideAlphaA[3], nearB, sideAlphaB[3]);
  emitRayTriangle(farA, 0, nearB, sideAlphaB[3], farB, 0);
}

bool EnvironmentPainter::orbiterGeometry(float pixelRatio, Vec2F const& screenSize, SkyRenderData const& sky, SkyOrbiter const& orbiter, OrbiterGeometry& out) {
  float alpha = 1.0f;
  Vec2F position;

  // The way Starbound positions these is weird.
  // It's a random point on a 400 by 400 area from the bottom left of the screen.
  // That origin point is then multiplied by the zoom level.
  // This does not intuitively scale with higher-resolution monitors, so lets fix that.
  if (orbiter.type == SkyOrbiterType::Moon) {
    const Vec2F correctionOrigin = {320, 180};
    // correctionOrigin is 1920x1080 / default zoom level / 2, the most likely dev setup at the time.
    Vec2F offset = orbiter.position - correctionOrigin;
    position = (screenSize / 2) + offset * pixelRatio;
  } else
    position = orbiter.position * pixelRatio;

  if (orbiter.type == SkyOrbiterType::Sun) {
    alpha = sky.dayLevel;
    // Skip the sun (and its rays) entirely when it contributes nothing.
    if (alpha <= 0.0f)
      return false;
  }

  out.texture = m_textureGroup->loadTexture(orbiter.image);
  if (!out.texture) return false;
  Vec2F texSize = Vec2F(out.texture->size());

  // Crop the sprite to the non-transparent part of its image (same picture, less fill).
  RectF uv = RectF::withSize(Vec2F(), texSize);
  if (m_parallaxTrim) {
    auto bounds = parallaxBounds(AssetPath(orbiter.image), out.texture->size());
    if (bounds) {
      if (bounds->empty)
        return false;
      uv = bounds->rect;
    }
  }

  Mat3F renderMatrix = Mat3F::rotation(orbiter.angle, position);
  float extent = orbiter.scale * pixelRatio;
  Vec2F texCenter = texSize / 2.0f;
  auto texCorner = [&](float u, float v) { return renderMatrix.transformVec2(position + (Vec2F(u, v) - texCenter) * extent); };
  out.color = Vec4B(255, 255, 255, 255 * alpha);
  out.quads.clear();
  auto addQuad = [&](float u0, float v0, float u1, float v1) {
    OrbiterQuad quad;
    quad.pos[0] = texCorner(u0, v0); quad.uv[0] = Vec2F(u0, v0);
    quad.pos[1] = texCorner(u1, v0); quad.uv[1] = Vec2F(u1, v0);
    quad.pos[2] = texCorner(u1, v1); quad.uv[2] = Vec2F(u1, v1);
    quad.pos[3] = texCorner(u0, v1); quad.uv[3] = Vec2F(u0, v1);
    out.quads.append(quad);
  };

  // Draw only the non-empty cells of the sprite when that cuts a good part of its area.
  if (m_parallaxTrim) {
    if (auto cells = parallaxCells(AssetPath(orbiter.image), out.texture->size())) {
      for (RectF const& cellRect : *cells)
        addQuad(cellRect.xMin(), cellRect.yMin(), cellRect.xMax(), cellRect.yMax());
      return true;
    }
  }

  addQuad(uv.xMin(), uv.yMin(), uv.xMax(), uv.yMax());
  return true;
}

void EnvironmentPainter::drawOrbiter(float pixelRatio, Vec2F const& screenSize, SkyRenderData const& sky, SkyOrbiter const& orbiter, List<RectI> const* visibleScreenRects) {
  if (orbiter.type == SkyOrbiterType::Sun) {
    float alpha = sky.dayLevel;
    if (alpha <= 0.0f)
      return;
    Vec2F position = orbiter.position * pixelRatio;
    drawRays(pixelRatio, sky, position, std::max(screenSize[0], screenSize[1]), m_timer, sky.skyAlpha, screenSize, visibleScreenRects);
  }

  OrbiterGeometry geom;
  if (!orbiterGeometry(pixelRatio, screenSize, sky, orbiter, geom))
    return;

  // Skip the sprite when none of the screen areas left visible touches its bounds.
  if (visibleScreenRects && !visibleScreenRects->empty()) {
    float bx0 = std::numeric_limits<float>::max(), bx1 = -std::numeric_limits<float>::max();
    float by0 = std::numeric_limits<float>::max(), by1 = -std::numeric_limits<float>::max();
    for (auto const& quad : geom.quads) {
      for (int i = 0; i < 4; ++i) {
        bx0 = std::min(bx0, quad.pos[i][0]);
        bx1 = std::max(bx1, quad.pos[i][0]);
        by0 = std::min(by0, quad.pos[i][1]);
        by1 = std::max(by1, quad.pos[i][1]);
      }
    }
    bool touches = false;
    for (RectI const& r : *visibleScreenRects) {
      if (bx1 > (float)r.xMin() && bx0 < (float)r.xMax() && by1 > (float)r.yMin() && by0 < (float)r.yMax()) {
        touches = true;
        break;
      }
    }
    if (!touches)
      return;
  }

  auto& primitives = m_renderer->immediatePrimitives();
  for (auto const& quad : geom.quads)
    primitives.emplace_back(std::in_place_type_t<RenderQuad>(), geom.texture,
        RenderVertex{quad.pos[0], quad.uv[0], geom.color, 0.0f},
        RenderVertex{quad.pos[1], quad.uv[1], geom.color, 0.0f},
        RenderVertex{quad.pos[2], quad.uv[2], geom.color, 0.0f},
        RenderVertex{quad.pos[3], quad.uv[3], geom.color, 0.0f});
}

uint64_t EnvironmentPainter::starsHash(SkyRenderData const& sky, Vec2F const& viewSize) const {
  XXHash64 hasher;

  hasher.push(reinterpret_cast<char const*>(&viewSize[0]), sizeof(viewSize[0]));
  hasher.push(reinterpret_cast<char const*>(&viewSize[1]), sizeof(viewSize[1]));
  hasher.push(reinterpret_cast<char const*>(&sky.skyParameters.seed), sizeof(sky.skyParameters.seed));
  hasher.push(reinterpret_cast<char const*>(&sky.type), sizeof(sky.type));

  return hasher.digest();
}

void EnvironmentPainter::setupStars(SkyRenderData const& sky) {
  if (!sky.settings)
    return;

  StringList starTypes = sky.starTypes();
  size_t starTypesSize = starTypes.size();

  m_starTextures.resize(starTypesSize * sky.starFrames);
  for (size_t i = 0; i < starTypesSize; ++i) {
    for (size_t j = 0; j < sky.starFrames; ++j)
      m_starTextures[i * sky.starFrames + j] = m_textureGroup->loadTexture(starTypes[i] + ":" + toString(j));
  }

  int starCellSize = sky.settings.queryInt("stars.cellSize");
  Vec2I starCount = jsonToVec2I(sky.settings.query("stars.cellCount"));

  m_starGenerator = make_shared<Random2dPointGenerator<pair<size_t, float>>>(sky.skyParameters.seed, starCellSize, starCount);

  JsonArray debrisFields = sky.settings.queryArray("spaceDebrisFields");
  m_debrisGenerators.resize(debrisFields.size());
  for (size_t i = 0; i < debrisFields.size(); ++i) {
    int debrisCellSize = debrisFields[i].getInt("cellSize");
    Vec2I debrisCountRange = jsonToVec2I(debrisFields[i].get("cellCountRange"));
    uint64_t debrisSeed = staticRandomU64(sky.skyParameters.seed, i, "DebrisFieldSeed");
    m_debrisGenerators[i] = make_shared<Random2dPointGenerator<pair<String, float>, double>>(debrisSeed, debrisCellSize, debrisCountRange);
  }
}

} // namespace Star
