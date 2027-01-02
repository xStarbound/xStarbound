#include "StarTilePainter.hpp"
#include "StarAssets.hpp"
#include "StarImage.hpp"
#include "StarJsonExtra.hpp"
#include "StarLexicalCast.hpp"
#include "StarLiquidsDatabase.hpp"
#include "StarMaterialDatabase.hpp"
#include "StarRoot.hpp"
#include "StarLogging.hpp"
#include "StarTileDrawer.hpp"
#include "StarXXHash.hpp"

namespace Star {

TilePainter::TilePainter(RendererPtr renderer) : TileDrawer() {
  m_renderer = std::move(renderer);
  m_textureGroup = m_renderer->createTextureGroup(TextureGroupSize::Large);

  auto& root = Root::singleton();
  auto assets = root.assets();

  m_terrainChunkCache.setTimeToLive(assets->json("/rendering.config:chunkCacheTimeout").toInt());
  m_terrainChunkCache.setTimeSmear(m_terrainChunkCache.timeToLive() / 4);

  m_liquidChunkCache.setTimeToLive(assets->json("/rendering.config:chunkCacheTimeout").toInt());
  m_liquidChunkCache.setTimeSmear(m_liquidChunkCache.timeToLive() / 4);

  m_textureCache.setTimeToLive(assets->json("/rendering.config:textureTimeout").toInt());

  for (auto const& liquid : root.liquidsDatabase()->allLiquidSettings()) {
    m_liquids.set(liquid->id, LiquidInfo{
                                  m_renderer->createTexture(*assets->image(liquid->config.getString("texture")), TextureAddressing::Wrap),
                                  jsonToColor(liquid->config.get("color")).toRgba(),
                                  jsonToColor(liquid->config.get("bottomLightMix")).toRgbF(),
                                  liquid->config.getFloat("textureMovementFactor")});
  }
}

void TilePainter::flushCaches(String const& liquidDirectives) {
  m_terrainChunkCache.clear();
  m_liquidChunkCache.clear();
  m_textureCache.clear();
  m_opaquePieces.clear();
  m_opaqueQuads.clear();
  m_fullbrightPieces.clear();
  m_pieceQuadMasks.clear();
  m_backgroundCacheContents = BackgroundCacheState();
  m_backgroundCachePrevious = BackgroundCacheState();
  m_backgroundCacheValid = false;

  auto& root = Root::singleton();
  auto assets = root.assets();

  for (auto const& liquid : root.liquidsDatabase()->allLiquidSettings()) {
    m_liquids.set(liquid->id, LiquidInfo{
                                  m_renderer->createTexture(*assets->image(String(strf("{}?{}", liquid->config.getString("texture"), liquidDirectives))), TextureAddressing::Wrap),
                                  jsonToColor(liquid->config.get("color")).toRgba(),
                                  jsonToColor(liquid->config.get("bottomLightMix")).toRgbF(),
                                  liquid->config.getFloat("textureMovementFactor")});
  }
}

void TilePainter::adjustLighting(WorldRenderData& renderData, Maybe<Vec3F> const& lightMultiplier) const {
  RectI lightRange = RectI::withSize(renderData.lightMinPosition, Vec2I(renderData.lightMap.size()));

  Vec3I adjustedLightMultiplier = Vec3I::filled(255);
  bool applyLightMultiplier = false;
  if (lightMultiplier) {
    applyLightMultiplier = true;
    for (size_t i = 0; i <= 2; i++) {
      int mulVal = (int)((*lightMultiplier)[i] * 255.0f);
      adjustedLightMultiplier[i] = std::max(mulVal, 0);
    }
  }

  forEachRenderTile(renderData, lightRange, [&](Vec2I const& pos, RenderTile const& tile) {
    // Only adjust lighting for full tiles
    float drawLevel = liquidDrawLevel(byteToFloat(tile.liquidLevel));
    if (drawLevel == 0.0f) {
      if (applyLightMultiplier) {
        auto lightIndex = Vec2U(pos - renderData.lightMinPosition);
        auto lightValue = renderData.lightMap.get(lightIndex).vec3();

        for (size_t i = 0; i <= 2; i++) {
          int mulVal = adjustedLightMultiplier[i] * ((int)(lightValue[i])) / 255;
          mulVal = std::min(mulVal, 255);
          lightValue[i] = (uint8_t)mulVal;
        }

        renderData.lightMap.set(lightIndex, lightValue);
      }
    } else {
      auto lightIndex = Vec2U(pos - renderData.lightMinPosition);
      auto lightValue = renderData.lightMap.get(lightIndex).vec3();

      auto const& liquid = m_liquids[tile.liquidId];
      Vec3F tileLight = Vec3F(lightValue);
      float darknessLevel = (1 - tileLight.sum() / (3.0f * 255.0f)) * drawLevel;
      lightValue = Vec3B(tileLight.piecewiseMultiply(Vec3F::filled(1 - darknessLevel) + liquid.bottomLightMix * darknessLevel));

      if (applyLightMultiplier) {
        for (size_t i = 0; i <= 2; i++) {
          int mulVal = adjustedLightMultiplier[i] * ((int)(lightValue[i])) / 255;
          mulVal = std::min(mulVal, 255);
          lightValue[i] = (uint8_t)mulVal;
        }
      }

      renderData.lightMap.set(lightIndex, lightValue);
    }
  });
}

void TilePainter::setup(WorldCamera const& camera, WorldRenderData& renderData, TilePainterDirectives const& renderDirectives) {
  m_backgroundCacheBlocked = !renderDirectives.terrainLayers.background.empty();
  auto cameraCenter = camera.centerWorldPosition();
  if (m_lastCameraCenter)
    m_cameraPan = renderData.geometry.diff(cameraCenter, *m_lastCameraCenter);
  m_lastCameraCenter = cameraCenter;

  //Kae: Padded by one to fix culling issues with certain tile pieces at chunk borders, such as grass.
  RectI chunkRange = RectI::integral(RectF(camera.worldTileRect().padded(1 + (int)backgroundCacheMarginTiles(camera))).scaled(1.0f / RenderChunkSize));

  size_t chunks = chunkRange.volume();
  m_pendingTerrainChunks.resize(chunks);
  m_pendingLiquidChunks.resize(chunks);

  size_t i = 0;
  for (int x = chunkRange.xMin(); x < chunkRange.xMax(); ++x) {
    for (int y = chunkRange.yMin(); y < chunkRange.yMax(); ++y) {
      size_t index = i++;
      m_pendingTerrainChunks[index] = getTerrainChunk(renderData, {x, y}, renderDirectives.terrainLayers);
      m_pendingLiquidChunks[index] = getLiquidChunk(renderData, {x, y}, renderDirectives.liquids);
    }
  }
}

void TilePainter::renderBackground(WorldCamera const& camera, WorldRenderData const* darkSource) {
  renderTerrainChunks(camera, TerrainLayer::Background, darkSource);
}

void TilePainter::renderMidground(WorldCamera const& camera) {
  renderTerrainChunks(camera, TerrainLayer::Midground);
}

void TilePainter::renderLiquid(WorldCamera const& camera) {
  Mat3F transformation = Mat3F::identity();
  transformation.translate(-Vec2F(camera.worldTileRect().min()));
  transformation.scale(TilePixels * camera.pixelRatio());
  transformation.translate(camera.tileMinScreen());

  // Same one tile margin as setup(), so pieces overhanging from just outside the screen are kept.
  RectI visibleTiles = camera.worldTileRect().padded(1);
  for (auto const& chunk : m_pendingLiquidChunks) {
    if (!chunk || !chunk->tileRect.intersects(visibleTiles, false))
      continue;
    for (auto const& p : chunk->buffers)
      m_renderer->renderBuffer(p.second, transformation);
  }

  m_renderer->flush();
}

void TilePainter::renderForeground(WorldCamera const& camera) {
  renderTerrainChunks(camera, TerrainLayer::Foreground);
}

void TilePainter::setOpaqueSplit(bool split) {
  if (split == m_opaqueSplit)
    return;
  m_opaqueSplit = split;
  m_terrainChunkCache.clear();
}

void TilePainter::setTileTrim(bool trim) {
  if (trim == m_tileTrim)
    return;
  m_tileTrim = trim;
  m_terrainChunkCache.clear();
}

void TilePainter::setBackgroundCache(bool enabled) {
  if (!enabled) {
    m_backgroundCacheContents = BackgroundCacheState();
    m_backgroundCachePrevious = BackgroundCacheState();
    m_backgroundCacheValid = false;
  }
  m_backgroundCache = enabled;
}

void TilePainter::invalidateBackgroundCache() {
  m_backgroundCacheValid = false;
}

unsigned TilePainter::backgroundCacheMarginTiles(WorldCamera const& camera) const {
  if (!m_backgroundCache || m_backgroundCacheBlocked)
    return 0;
  return (unsigned)ceil((float)BackgroundCacheMargin / (TilePixels * camera.pixelRatio()));
}

bool TilePainter::renderCachedBackground(WorldCamera const& camera, RectI const& visibleTiles, Mat3F const& transformation) {
  BackgroundCacheState frame;
  frame.scale = TilePixels * camera.pixelRatio();
  frame.origin = camera.tileMinScreen() - Vec2F(camera.worldTileRect().min()) * frame.scale;
  frame.screenSize = camera.screenSize();
  for (auto const& chunk : m_pendingTerrainChunks) {
    if (chunk->tileRect.intersects(visibleTiles, false))
      frame.chunks.append(chunk);
  }
  if (m_backgroundCacheAge < BackgroundCacheMinFrames)
    ++m_backgroundCacheAge;

  // The camera moves in whole screen pixels, so a shifted copy of the buffer is exact.
  auto usable = [&](BackgroundCacheState const& contents) {
    Vec2F delta = frame.origin - contents.origin;
    if (frame.scale != contents.scale || frame.screenSize != contents.screenSize)
      return false;
    for (int i = 0; i < 2; ++i)
      if (abs(delta[i]) > BackgroundCacheMargin || abs(delta[i] - round(delta[i])) > 0.05f)
        return false;
    for (auto const& chunk : frame.chunks)
      if (!contents.chunks.contains(chunk))
        return false;
    return true;
  };

  bool rebuild = !m_backgroundCacheValid || !usable(m_backgroundCacheContents);
  if (rebuild) {
    // Zooming, fast travel or tiles changing every frame would redraw the larger buffer every frame,
    // which costs more than drawing directly, so wait until the view holds still in that case.
    BackgroundCacheState const& previous = m_backgroundCachePrevious;
    bool still = frame.scale == previous.scale && frame.screenSize == previous.screenSize
        && abs(frame.origin[0] - previous.origin[0]) < 0.01f && abs(frame.origin[1] - previous.origin[1]) < 0.01f
        && frame.chunks == previous.chunks;
    bool worthIt = still || (m_backgroundCacheAge >= BackgroundCacheMinFrames && frame.scale == previous.scale);
    m_backgroundCachePrevious = frame;
    if (!worthIt) {
      m_backgroundCacheValid = false;
      return false;
    }
  } else {
    m_backgroundCachePrevious = frame;
  }

  String previousEffect = m_renderer->currentEffectName();
  if (previousEffect != "world")
    return false;

  float margin = BackgroundCacheMargin;
  Vec2F cacheSize = Vec2F(frame.screenSize) + Vec2F::filled(2 * margin);

  if (rebuild) {
    BackgroundCacheState contents = frame;
    contents.chunks.clear();
    RectI cachedTiles = camera.worldTileRect().padded(1 + (int)backgroundCacheMarginTiles(camera));
    for (auto const& chunk : m_pendingTerrainChunks) {
      if (!chunk->tileRect.intersects(cachedTiles, false))
        continue;
      if (chunk->fullbrightBackground) {
        m_backgroundCacheValid = false;
        return false;
      }
      contents.chunks.append(chunk);
    }

    m_renderer->flush();
    if (!m_renderer->copyEffectState("world", "world_tile_cache")
        || !m_renderer->clearFrameBuffer("tileCache")
        || !m_renderer->switchEffectConfig("world_tile_cache"))
      return false;
    m_renderer->setEffectParameter("lightMapEnabled", false);

    Map<QuadZLevel, List<TerrainLayerBuffer>> zOrderBuffers;
    for (auto const& chunk : contents.chunks) {
      for (auto const& pair : chunk->backgroundExtraLayers)
        zOrderBuffers[pair.first].appendAll(pair.second);
      for (auto const& block : chunk->backgroundBlocks)
        for (auto const& pair : block.layers)
          zOrderBuffers[pair.first].appendAll(pair.second);
    }
    Mat3F cacheTransformation = transformation;
    cacheTransformation.translate(Vec2F::filled(margin));
    for (auto const& pair : zOrderBuffers) {
      for (int pass = 0; pass < 2; ++pass) {
        bool replace = (pass == 0);
        // Blended quads accumulate premultiplied colour and coverage in the transparent buffer.
        m_renderer->setBlendModeOverride(replace ? Maybe<BlendMode>() : Maybe<BlendMode>(BlendMode::AlphaAccumulate));
        for (auto const& entry : pair.second)
          if (entry.opaque == replace && entry.buffer)
            m_renderer->renderBuffer(entry.buffer, cacheTransformation, replace);
      }
    }
    m_renderer->setBlendModeOverride({});
    m_renderer->flush();
    m_renderer->switchEffectConfig(previousEffect);
    m_backgroundCacheContents = std::move(contents);
    m_backgroundCacheValid = true;
    m_backgroundCacheAge = 0;
  }

  Vec2F delta = frame.origin - m_backgroundCacheContents.origin;
  delta = Vec2F(round(delta[0]), round(delta[1]));

  m_renderer->flush();
  if (!m_renderer->copyEffectState("world", "tile_cache_composite")
      || !m_renderer->switchEffectConfig("tile_cache_composite"))
    return false;
  m_renderer->setEffectParameter("cacheScale", Vec2F(frame.screenSize[0] / cacheSize[0], frame.screenSize[1] / cacheSize[1]));
  m_renderer->setEffectParameter("cacheOffset", Vec2F((margin - delta[0]) / cacheSize[0], (margin - delta[1]) / cacheSize[1]));
  m_renderer->render(RenderQuad(
      TexturePtr{},
      RenderVertex{Vec2F(-1.0f, -1.0f), Vec2F(0.0f, 0.0f), Vec4B::filled(255), 0.0f},
      RenderVertex{Vec2F(1.0f, -1.0f), Vec2F(1.0f, 0.0f), Vec4B::filled(255), 0.0f},
      RenderVertex{Vec2F(1.0f, 1.0f), Vec2F(1.0f, 1.0f), Vec4B::filled(255), 0.0f},
      RenderVertex{Vec2F(-1.0f, 1.0f), Vec2F(0.0f, 1.0f), Vec4B::filled(255), 0.0f}));
  m_renderer->flush();
  m_renderer->switchEffectConfig(previousEffect);
  return true;
}

void TilePainter::setDarkTrim(bool trim) {
  m_darkTrim = trim;
}

void TilePainter::cleanup() {
  m_pendingTerrainChunks.clear();
  m_pendingLiquidChunks.clear();

  m_textureCache.cleanup();
  m_terrainChunkCache.cleanup();
  m_liquidChunkCache.cleanup();
}

size_t TilePainter::TextureKeyHash::operator()(TextureKey const& key) const {
  if (key.is<MaterialPieceTextureKey>())
    return hashOf(key.typeIndex(), key.get<MaterialPieceTextureKey>());
  else
    return hashOf(key.typeIndex(), key.get<AssetTextureKey>());
}

TilePainter::ChunkHash TilePainter::terrainChunkHash(WorldRenderData& renderData, Vec2I chunkIndex) {
  //XXHash3 hasher;
  static ByteArray buffer;
  buffer.clear();
  RectI tileRange = RectI::withSize(chunkIndex * RenderChunkSize, Vec2I::filled(RenderChunkSize)).padded(MaterialRenderProfileMaxNeighborDistance);
  forEachRenderTile(renderData, tileRange, [&](Vec2I const&, RenderTile const& renderTile) {
    //renderTile.hashPushTerrain(hasher);
    buffer.append((char*)&renderTile, offsetof(RenderTile, liquidId));
  });

  //return hasher.digest();
  return XXH3_64bits(buffer.ptr(), buffer.size());
}

TilePainter::ChunkHash TilePainter::liquidChunkHash(WorldRenderData& renderData, Vec2I chunkIndex) {
  ///XXHash3 hasher;
  RectI tileRange = RectI::withSize(chunkIndex * RenderChunkSize, Vec2I::filled(RenderChunkSize)).padded(MaterialRenderProfileMaxNeighborDistance);
  static ByteArray buffer;
  buffer.clear();

  forEachRenderTile(renderData, tileRange, [&](Vec2I const&, RenderTile const& renderTile) {
    //renderTile.hashPushLiquid(hasher);
    // FezzedOne: Fixed buffer overflow that showed up on ASan.
    buffer.append((char*)&renderTile.liquidId, sizeof(char));
    buffer.append((char*)&renderTile.liquidLevel, sizeof(char));
  });

  //return hasher.digest();
  return XXH3_64bits(buffer.ptr(), buffer.size());
}

bool TilePainter::isBackgroundBlockDark(BackgroundBlock const& block, RectI const& visibleTiles, WorldRenderData const& renderData) const {
  if (renderData.lightMap.pixelFormat() != PixelFormat::RGB24)
    return false;
  int lw = (int)renderData.lightMap.width(), lh = (int)renderData.lightMap.height();
  if (lw <= 0 || lh <= 0 || !renderData.lightMap.data())
    return false;
  uint8_t const* light = renderData.lightMap.data();
  RectI r = block.tileRect;
  bool anyVisible = false;
  for (int x = r.xMin(); x < r.xMax(); ++x) {
    for (int y = r.yMin(); y < r.yMax(); ++y) {
      if (!visibleTiles.contains(Vec2I(x, y)))
        continue;
      anyVisible = true;
      int localX = x - r.xMin(), localY = y - r.yMin();
      uint64_t cellBit = uint64_t(1) << (localX + localY * (int)DarkBlockSize);
      // Replacing a cell without its own background quads would also hide lower layers (parallax, sky).
      if (!(block.cullableCells & cellBit) || (block.uncullableCells & cellBit))
        return false;
      // The classic light map is sampled with one bilinear tap (fastLightMap), which can reach
      // one texel outside the cell: require that texel and its 8 neighbours to be zero.
      int lx = x - renderData.lightMinPosition[0], ly = y - renderData.lightMinPosition[1];
      for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
          int tx = lx + dx, ty = ly + dy;
          if (tx < 0 || ty < 0 || tx >= lw || ty >= lh)
            return false;
          uint8_t const* p = light + ((size_t)ty * lw + (size_t)tx) * 3;
          if (p[0] || p[1] || p[2])
            return false;
        }
      }
    }
  }
  return anyVisible;
}

void TilePainter::renderTerrainChunks(WorldCamera const& camera, TerrainLayer terrainLayer, WorldRenderData const* darkSource) {
  Map<QuadZLevel, List<TerrainLayerBuffer>> zOrderBuffers;
  // Same one tile margin as setup(), so pieces overhanging from just outside the screen are kept.
  RectI visibleTiles = camera.worldTileRect().padded(1);

  if (terrainLayer == TerrainLayer::Background && m_backgroundCache && !m_backgroundCacheBlocked) {
    Mat3F cacheTransformation = Mat3F::identity();
    cacheTransformation.translate(-Vec2F(camera.worldTileRect().min()));
    cacheTransformation.scale(TilePixels * camera.pixelRatio());
    cacheTransformation.translate(camera.tileMinScreen());
    if (renderCachedBackground(camera, visibleTiles, cacheTransformation))
      return;
  }

  RectI screenTiles = camera.worldTileRect();
  bool cullDark = terrainLayer == TerrainLayer::Background && m_darkTrim && darkSource;
  List<RectI> darkRects;
  for (auto const& chunk : m_pendingTerrainChunks) {
    if (!chunk->tileRect.intersects(visibleTiles, false))
      continue;
    if (terrainLayer == TerrainLayer::Background) {
      for (auto const& pair : chunk->backgroundExtraLayers)
        zOrderBuffers[pair.first].appendAll(pair.second);
      for (auto const& block : chunk->backgroundBlocks) {
        if (block.quadCount == 0 || !block.tileRect.intersects(screenTiles, false))
          continue;
        if (cullDark && isBackgroundBlockDark(block, screenTiles, *darkSource)) {
          darkRects.append(block.tileRect);
          continue;
        }
        for (auto const& pair : block.layers)
          zOrderBuffers[pair.first].appendAll(pair.second);
      }
    } else {
      for (auto const& pair : chunk->layers.value(terrainLayer))
        zOrderBuffers[pair.first].appendAll(pair.second);
    }
  }

  Mat3F transformation = Mat3F::identity();
  transformation.translate(-Vec2F(camera.worldTileRect().min()));
  transformation.scale(TilePixels * camera.pixelRatio());
  transformation.translate(camera.tileMinScreen());

  for (auto const& pair : zOrderBuffers) {
    // Opaque quads are drawn without blending before the blended quads of the same level, so cut-out
    // pieces stay on top of the blocks they belong to.
    for (int pass = 0; pass < 2; ++pass) {
      bool replace = (pass == 0);
      for (auto const& entry : pair.second)
        if (entry.opaque == replace && entry.buffer)
          m_renderer->renderBuffer(entry.buffer, transformation, replace);
    }
  }

  if (!darkRects.empty()) {
    // Merge adjacent skipped blocks into fewer rectangles.
    bool changed = true;
    while (changed) {
      changed = false;
      List<RectI> next;
      List<uint8_t> used(darkRects.size(), 0);
      for (size_t i = 0; i < darkRects.size(); ++i) {
        if (used[i])
          continue;
        used[i] = 1;
        RectI cur = darkRects[i];
        bool merged = true;
        while (merged) {
          merged = false;
          for (size_t j = i + 1; j < darkRects.size(); ++j) {
            if (used[j])
              continue;
            RectI b = darkRects[j];
            bool sameRows = cur.yMin() == b.yMin() && cur.yMax() == b.yMax();
            bool sameCols = cur.xMin() == b.xMin() && cur.xMax() == b.xMax();
            if ((sameRows && (cur.xMax() == b.xMin() || b.xMax() == cur.xMin()))
                || (sameCols && (cur.yMax() == b.yMin() || b.yMax() == cur.yMin()))) {
              cur = RectI(std::min(cur.xMin(), b.xMin()), std::min(cur.yMin(), b.yMin()),
                  std::max(cur.xMax(), b.xMax()), std::max(cur.yMax(), b.yMax()));
              used[j] = 1;
              merged = true;
              changed = true;
            }
          }
        }
        next.append(cur);
      }
      darkRects = std::move(next);
    }

    // Paint the skipped cells black. The original opaque wall covered everything drawn before it, and
    // the light map makes every layer drawn there black, so an opaque black cell looks the same.
    Vec2F tileMinScreen = camera.tileMinScreen();
    Vec2U screenSize = camera.screenSize();
    float scale = (float)TilePixels * camera.pixelRatio();
    for (RectI const& r : darkRects) {
      float x0 = tileMinScreen[0] + (float)(r.xMin() - screenTiles.xMin()) * scale;
      float y0 = tileMinScreen[1] + (float)(r.yMin() - screenTiles.yMin()) * scale;
      float x1 = tileMinScreen[0] + (float)(r.xMax() - screenTiles.xMin()) * scale;
      float y1 = tileMinScreen[1] + (float)(r.yMax() - screenTiles.yMin()) * scale;
      x0 = std::min((float)screenSize[0], std::max(0.0f, x0));
      x1 = std::min((float)screenSize[0], std::max(0.0f, x1));
      y0 = std::min((float)screenSize[1], std::max(0.0f, y0));
      y1 = std::min((float)screenSize[1], std::max(0.0f, y1));
      if (x1 > x0 && y1 > y0)
        m_renderer->render(renderFlatRect(RectF(x0, y0, x1, y1), Vec4B(0, 0, 0, 255), 0.0f));
    }
  }

  m_renderer->flush();
}

shared_ptr<TilePainter::TerrainChunk const> TilePainter::getTerrainChunk(WorldRenderData& renderData, Vec2I chunkIndex, TerrainLayerDirectives const& renderDirectives) {
  pair<Vec2I, ChunkHash> chunkKey = {chunkIndex, terrainChunkHash(renderData, chunkIndex)};
  return m_terrainChunkCache.get(chunkKey, [&](auto const&) {
    HashMap<TerrainLayer, HashMap<QuadZLevel, List<RenderPrimitive>>> terrainPrimitives;
    HashMap<TerrainLayer, HashMap<QuadZLevel, List<uint8_t>>> opaqueFlags;

    struct PrimLists {
      HashMap<QuadZLevel, List<RenderPrimitive>> prims;
      HashMap<QuadZLevel, List<uint8_t>> opaque;
      HashMap<QuadZLevel, List<uint8_t>> cullable;
    };

    RectI tileRange = RectI::withSize(chunkIndex * RenderChunkSize, Vec2I::filled(RenderChunkSize));
    auto chunk = make_shared<TerrainChunk>();
    chunk->tileRect = tileRange;
    m_buildingFullbrightBackground = false;
    static_assert(DarkBlockSize * DarkBlockSize <= 64, "Background block mask must fit in 64 bits");
    static_assert(RenderChunkSize % DarkBlockSize == 0, "Render chunk must contain whole background blocks");
    for (unsigned by = 0; by < DarkBlocksPerChunk; ++by) {
      for (unsigned bx = 0; bx < DarkBlocksPerChunk; ++bx) {
        BackgroundBlock block;
        block.tileRect = RectI::withSize(
            Vec2I(tileRange.xMin() + (int)(bx * DarkBlockSize), tileRange.yMin() + (int)(by * DarkBlockSize)),
            Vec2I::filled((int)DarkBlockSize));
        chunk->backgroundBlocks.append(std::move(block));
      }
    }
    List<PrimLists> blockPrims;
    for (size_t i = 0; i < chunk->backgroundBlocks.size(); ++i)
      blockPrims.append(PrimLists());
    PrimLists extraPrims;

    for (int x = tileRange.xMin(); x < tileRange.xMax(); ++x) {
      for (int y = tileRange.yMin(); y < tileRange.yMax(); ++y) {
        // Directives can make a tile translucent or hide part of it, so a directed layer must not use the
        // opaque, occlusion or dark-cell fast paths; draw its quads blended instead.
        bool foregroundDirected = !renderDirectives.foreground.empty();
        bool midgroundDirected = !renderDirectives.midground.empty();
        bool backgroundDirected = !renderDirectives.background.empty();
        bool foregroundOpaque = false;
        bool foregroundOccludes = this->produceTerrainPrimitives(terrainPrimitives[TerrainLayer::Foreground], TerrainLayer::Foreground, {x, y}, renderData, renderDirectives.foreground,
            foregroundDirected ? nullptr : &foregroundOpaque, foregroundDirected ? nullptr : &opaqueFlags[TerrainLayer::Foreground]);
        bool midgroundOpaque = false;
        bool midgroundOccludes = this->produceTerrainPrimitives(terrainPrimitives[TerrainLayer::Midground], TerrainLayer::Midground, {x, y}, renderData, renderDirectives.midground,
            midgroundDirected ? nullptr : &midgroundOpaque, midgroundDirected ? nullptr : &opaqueFlags[TerrainLayer::Midground]);
        // A cell fully covered by an opaque solid block hides the background tiles, parallax and sky behind it.
        bool occluded = (!midgroundDirected && (midgroundOccludes || midgroundOpaque))
            || (!foregroundDirected && (foregroundOccludes || foregroundOpaque));
        bool backgroundOpaque = false;
        if (!occluded) {
          int localX = x - tileRange.xMin(), localY = y - tileRange.yMin();
          unsigned bi = (unsigned)(localY / (int)DarkBlockSize) * DarkBlocksPerChunk + (unsigned)(localX / (int)DarkBlockSize);
          PrimLists cellBg;
          this->produceTerrainPrimitives(cellBg.prims, TerrainLayer::Background, {x, y}, renderData, renderDirectives.background,
              backgroundDirected ? nullptr : &backgroundOpaque,
              backgroundDirected ? nullptr : &cellBg.opaque,
              backgroundDirected ? nullptr : &cellBg.cullable);
          unsigned bit = (unsigned)(localX % (int)DarkBlockSize) + (unsigned)(localY % (int)DarkBlockSize) * DarkBlockSize;
          uint64_t cellBit = uint64_t(1) << bit;
          bool cellHasCullable = false, cellHasUncullable = false;
          for (auto& zPair : cellBg.prims) {
            QuadZLevel z = zPair.first;
            List<RenderPrimitive>& prims = zPair.second;
            auto* opPtr = cellBg.opaque.ptr(z);
            auto* cuPtr = cellBg.cullable.ptr(z);
            bool opaqueFlagsOk = opPtr && opPtr->size() == prims.size();
            bool cullableFlagsOk = cuPtr && cuPtr->size() == prims.size();
            for (size_t i = 0; i < prims.size(); ++i) {
              uint8_t op = opaqueFlagsOk ? (*opPtr)[i] : 0;
              // Only fully opaque walls can be replaced by opaque black: translucent walls (ice,
              // glass) let parallax or lower layers show through in dark cells.
              bool cullable = cullableFlagsOk && ((*cuPtr)[i] != 0) && op != 0 && backgroundOpaque;
              if (cullable) {
                cellHasCullable = true;
                auto& dest = blockPrims[bi];
                dest.prims[z].append(std::move(prims[i]));
                dest.opaque[z].append(op);
                dest.cullable[z].append(1);
              } else {
                cellHasUncullable = true;
                extraPrims.prims[z].append(std::move(prims[i]));
                extraPrims.opaque[z].append(op);
                extraPrims.cullable[z].append(0);
              }
            }
          }
          if (cellHasCullable) {
            chunk->backgroundBlocks[bi].cullableCells |= cellBit;
            ++chunk->backgroundBlocks[bi].quadCount;
          }
          if (cellHasUncullable)
            chunk->backgroundBlocks[bi].uncullableCells |= cellBit;
        }
        if (foregroundOpaque || midgroundOpaque || backgroundOpaque)
          chunk->opaqueCells.append({x, y});
      }
    }

    auto appendBuffers = [&](HashMap<QuadZLevel, List<TerrainLayerBuffer>>& buffersMap,
        HashMap<QuadZLevel, List<RenderPrimitive>>& primsMap, HashMap<QuadZLevel, List<uint8_t>> const* flagsMap) {
      for (auto& zLevelPair : primsMap) {
        List<RenderPrimitive>& prims = zLevelPair.second;
        // Split the level into its fully opaque quads (drawn without blending) and the rest.
        List<RenderPrimitive> opaquePrims, blendedPrims;
        auto const* flags = flagsMap ? flagsMap->ptr(zLevelPair.first) : nullptr;
        if (m_opaqueSplit && flags && flags->size() == prims.size()) {
          for (size_t i = 0; i < prims.size(); ++i) {
            if ((*flags)[i])
              opaquePrims.append(std::move(prims[i]));
            else
              blendedPrims.append(std::move(prims[i]));
          }
        } else {
          blendedPrims = std::move(prims);
        }
        auto& buffers = buffersMap[zLevelPair.first];
        if (!opaquePrims.empty()) {
          auto rb = m_renderer->createRenderBuffer();
          rb->set(opaquePrims);
          buffers.append(TerrainLayerBuffer{std::move(rb), true});
        }
        if (!blendedPrims.empty()) {
          auto rb = m_renderer->createRenderBuffer();
          rb->set(blendedPrims);
          buffers.append(TerrainLayerBuffer{std::move(rb), false});
        }
      }
    };

    for (auto& layerPair : terrainPrimitives)
      appendBuffers(chunk->layers[layerPair.first], layerPair.second, opaqueFlags.ptr(layerPair.first));

    for (size_t bi = 0; bi < blockPrims.size(); ++bi)
      appendBuffers(chunk->backgroundBlocks[bi].layers, blockPrims[bi].prims, &blockPrims[bi].opaque);
    appendBuffers(chunk->backgroundExtraLayers, extraPrims.prims, &extraPrims.opaque);

    chunk->fullbrightBackground = m_buildingFullbrightBackground;

    return chunk;
  });
}

shared_ptr<TilePainter::LiquidChunk const> TilePainter::getLiquidChunk(WorldRenderData& renderData, Vec2I chunkIndex, String const& renderDirectives) {
  pair<Vec2I, ChunkHash> chunkKey = {chunkIndex, liquidChunkHash(renderData, chunkIndex)};
  return m_liquidChunkCache.get(chunkKey, [&](auto const&) {
    HashMap<LiquidId, List<RenderPrimitive>> liquidPrimitives;

    RectI tileRange = RectI::withSize(chunkIndex * RenderChunkSize, Vec2I::filled(RenderChunkSize));
    for (int x = tileRange.xMin(); x < tileRange.xMax(); ++x) {
      for (int y = tileRange.yMin(); y < tileRange.yMax(); ++y)
        this->produceLiquidPrimitives(liquidPrimitives, {x, y}, renderData);
    }

    // Merge adjacent quads of the same liquid into maximal rectangles to cut
    // the per-frame primitive/draw-call count.  Visual output is unchanged
    // because every merged rectangle is the exact union of its source quads
    // and the liquid texture is wrap-addressed with UVs = world * TilePixels.
    for (auto& p : liquidPrimitives)
      p.second = this->mergeLiquidQuads(p.second);

    auto chunk = make_shared<LiquidChunk>();
    chunk->tileRect = tileRange;

    for (auto& p : liquidPrimitives) {
      auto rb = m_renderer->createRenderBuffer();
      rb->set(p.second);
      chunk->buffers.set(p.first, std::move(rb));
    }

    return chunk;
  });
}

bool TilePainter::produceTerrainPrimitives(HashMap<QuadZLevel, List<RenderPrimitive>>& primitives,
    TerrainLayer terrainLayer, Vec2I const& pos, WorldRenderData const& renderData, String const& renderDirectives,
    bool* opaqueCell, HashMap<QuadZLevel, List<uint8_t>>* opaqueFlags,
    HashMap<QuadZLevel, List<uint8_t>>* cullableFlags) {
  auto& root = Root::singleton();

  // Records whether the next quad appended to the given z level can be drawn without blending.
  auto noteOpaque = [&](QuadZLevel zLevel, bool opaque) {
    if (!opaqueFlags)
      return;
    (*opaqueFlags)[zLevel].append(opaque ? 1 : 0);
  };
  // Records whether the next quad stays inside its tile cell and is safe to skip when the cell is dark.
  auto noteCullable = [&](QuadZLevel zLevel, bool cullable) {
    if (!cullableFlags)
      return;
    (*cullableFlags)[zLevel].append(cullable ? 1 : 0);
  };
  auto assets = Root::singleton().assets();
  auto materialDatabase = root.materialDatabase();

  RenderTile const& tile = getRenderTile(renderData, pos);

  MaterialId material = EmptyMaterialId;
  MaterialHue materialHue = 0;
  MaterialColorVariant materialColorVariant = 0;
  ModId mod = NoModId;
  MaterialHue modHue = 0;
  float damageLevel = 0.0f;
  TileDamageType damageType = TileDamageType::Protected;
  Vec4B color;

  bool occlude = false;

  if (terrainLayer == TerrainLayer::Background) {
    material = tile.background;
    materialHue = tile.backgroundHueShift;
    materialColorVariant = tile.backgroundColorVariant;
    mod = tile.backgroundMod;
    modHue = tile.backgroundModHueShift;
    damageLevel = byteToFloat(tile.backgroundDamageLevel);
    damageType = tile.backgroundDamageType;
    color = m_backgroundLayerColor;
  } else {
    material = tile.foreground;
    materialHue = tile.foregroundHueShift;
    materialColorVariant = tile.foregroundColorVariant;
    mod = tile.foregroundMod;
    modHue = tile.foregroundModHueShift;
    damageLevel = byteToFloat(tile.foregroundDamageLevel);
    damageType = tile.foregroundDamageType;
    color = m_foregroundLayerColor;
  }

  // render non-block colliding things in the midground
  bool isBlock = BlockCollisionSet.contains(materialDatabase->materialCollisionKind(material));
  if (terrainLayer == (isBlock ? TerrainLayer::Midground : TerrainLayer::Foreground))
    return false;

  auto getPieceTexture = [this, assets, &renderDirectives](MaterialId material, MaterialRenderPieceConstPtr const& piece, MaterialHue hue, bool mod) {
    return m_textureCache.get(MaterialPieceTextureKey(material, piece->pieceId, hue, mod), [&](auto const&) {
      String texture;
      if (hue == 0)
        texture = strf("{}?{}", piece->texture, renderDirectives);
      else
        texture = strf("{}?hueshift={}?{}", piece->texture, materialHueToDegrees(hue), renderDirectives);

      return m_textureGroup->create(*assets->image(texture));
    });
  };

  auto materialRenderProfile = materialDatabase->materialRenderProfile(material);

  auto modRenderProfile = materialDatabase->modRenderProfile(mod);

  bool producedPiece = false;

  if (materialRenderProfile) {
    occlude = materialRenderProfile->occludesBehind;

    uint32_t variance = staticRandomU32(renderData.geometry.xwrap(pos[0]), pos[1], (int)terrainLayer, "main");
    QuadZLevel zLevel = materialZLevel(materialRenderProfile->zLevel, material, materialHue, materialColorVariant);
    auto& quadList = primitives[zLevel];

    MaterialPieceResultList pieces;
    determineMatchingPieces(pieces, &occlude, materialDatabase, materialRenderProfile->mainMatchList, renderData, pos,
        terrainLayer == TerrainLayer::Background ? TileLayer::Background : TileLayer::Foreground, false);
    for (auto const& piecePair : pieces) {
      TexturePtr texture = getPieceTexture(material, piecePair.first, materialHue, false);
      // Vanilla bugfix also added in OpenSB. This should stop a segfault in tile rendering.
      auto variant = piecePair.first->variants.ptr(materialColorVariant);
      if (!variant) continue;
      RectF textureCoords = variant->wrap(variance);
      RectF worldCoords = RectF::withSize(piecePair.second / TilePixels + Vec2F(pos), textureCoords.size() / TilePixels);
      if (opaqueCell && color[3] == 255
          && worldCoords.min()[0] <= (float)pos[0] + 0.001f && worldCoords.min()[1] <= (float)pos[1] + 0.001f
          && worldCoords.max()[0] >= (float)pos[0] + 0.999f && worldCoords.max()[1] >= (float)pos[1] + 0.999f
          && pieceRectOpaque(piecePair.first, textureCoords))
        *opaqueCell = true;
      producedPiece = true;
      auto emitPart = [&](RectF const& partRect, bool opaque) {
        noteOpaque(zLevel, color[3] == 255 && opaque);
        Vec2F partMin = worldCoords.min() + (partRect.min() - textureCoords.min()) / (float)TilePixels;
        Vec2F partMax = worldCoords.min() + (partRect.max() - textureCoords.min()) / (float)TilePixels;
        if (cullableFlags) {
          bool insideCell = partMin[0] >= (float)pos[0] - 0.001f && partMin[1] >= (float)pos[1] - 0.001f
              && partMax[0] <= (float)pos[0] + 1.001f && partMax[1] <= (float)pos[1] + 1.001f;
          bool fullbright = pieceRectHasFullbrightTexel(piecePair.first, partRect);
          if (fullbright)
            m_buildingFullbrightBackground = true;
          noteCullable(zLevel, insideCell && !fullbright);
        }
        quadList.emplace_back(std::in_place_type_t<RenderQuad>(), texture,
            partMin, partRect.min(),
            Vec2F(partMax[0], partMin[1]), Vec2F(partRect.xMax(), partRect.yMin()),
            partMax, partRect.max(),
            Vec2F(partMin[0], partMax[1]), Vec2F(partRect.xMin(), partRect.yMax()),
            color, 1.0f);
      };
      auto mask = (m_tileTrim && renderDirectives.empty()) ? pieceQuadMask(piecePair.first, textureCoords) : PieceQuadMask();
      if (!mask) {
        emitPart(textureCoords, pieceQuadOpaque(piecePair.first, textureCoords));
      } else {
        for (auto const& part : *mask)
          emitPart(part.rect, part.opaque);
      }
    }
  }

  if (modRenderProfile) {
    auto modColorVariant = modRenderProfile->multiColor ? materialColorVariant : 0;
    uint32_t variance = staticRandomU32(renderData.geometry.xwrap(pos[0]), pos[1], (int)terrainLayer, "mod");
    QuadZLevel zLevel = modZLevel(modRenderProfile->zLevel, mod, modHue, modColorVariant);
    auto& quadList = primitives[zLevel];

    MaterialPieceResultList pieces;
    determineMatchingPieces(pieces, &occlude, materialDatabase, modRenderProfile->mainMatchList, renderData, pos,
        terrainLayer == TerrainLayer::Background ? TileLayer::Background : TileLayer::Foreground, true);
    for (auto const& piecePair : pieces) {
      auto texture = getPieceTexture(mod, piecePair.first, modHue, true);
      // Vanilla bugfix also added in OpenSB. This should stop a segfault in tile rendering.
      auto variant = piecePair.first->variants.ptr(modColorVariant);
      if (!variant) continue;
      auto& textureCoords = variant->wrap(variance);
      RectF worldCoords = RectF::withSize(piecePair.second / TilePixels + Vec2F(pos), textureCoords.size() / TilePixels);
      if (opaqueCell && color[3] == 255
          && worldCoords.min()[0] <= (float)pos[0] + 0.001f && worldCoords.min()[1] <= (float)pos[1] + 0.001f
          && worldCoords.max()[0] >= (float)pos[0] + 0.999f && worldCoords.max()[1] >= (float)pos[1] + 0.999f
          && pieceRectOpaque(piecePair.first, textureCoords))
        *opaqueCell = true;
      producedPiece = true;
      auto emitPart = [&](RectF const& partRect, bool opaque) {
        noteOpaque(zLevel, color[3] == 255 && opaque);
        Vec2F partMin = worldCoords.min() + (partRect.min() - textureCoords.min()) / (float)TilePixels;
        Vec2F partMax = worldCoords.min() + (partRect.max() - textureCoords.min()) / (float)TilePixels;
        if (cullableFlags) {
          bool insideCell = partMin[0] >= (float)pos[0] - 0.001f && partMin[1] >= (float)pos[1] - 0.001f
              && partMax[0] <= (float)pos[0] + 1.001f && partMax[1] <= (float)pos[1] + 1.001f;
          bool fullbright = pieceRectHasFullbrightTexel(piecePair.first, partRect);
          if (fullbright)
            m_buildingFullbrightBackground = true;
          noteCullable(zLevel, insideCell && !fullbright);
        }
        quadList.emplace_back(std::in_place_type_t<RenderQuad>(), texture,
            partMin, partRect.min(),
            Vec2F(partMax[0], partMin[1]), Vec2F(partRect.xMax(), partRect.yMin()),
            partMax, partRect.max(),
            Vec2F(partMin[0], partMax[1]), Vec2F(partRect.xMin(), partRect.yMax()),
            color, 1.0f);
      };
      auto mask = (m_tileTrim && renderDirectives.empty()) ? pieceQuadMask(piecePair.first, textureCoords) : PieceQuadMask();
      if (!mask) {
        emitPart(textureCoords, pieceQuadOpaque(piecePair.first, textureCoords));
      } else {
        for (auto const& part : *mask)
          emitPart(part.rect, part.opaque);
      }
    }
  }

  if (materialRenderProfile && damageLevel > 0 && isBlock) {
    noteOpaque(damageZLevel(), false);
    noteCullable(damageZLevel(), false);
    auto& quadList = primitives[damageZLevel()];
    auto const& crackingImage = materialRenderProfile->damageImage(damageLevel, damageType);

    TexturePtr texture = m_textureCache.get(AssetTextureKey(crackingImage.first),
        [&](auto const&) { return m_textureGroup->create(*assets->image(crackingImage.first)); });

    Vec2F textureSize(texture->size());
    RectF textureCoords = RectF::withSize(Vec2F(), textureSize);
    RectF worldCoords = RectF::withSize(crackingImage.second / TilePixels + Vec2F(pos), textureCoords.size() / TilePixels);

    quadList.emplace_back(std::in_place_type_t<RenderQuad>(), std::move(texture),
        worldCoords.min(), textureCoords.min(),
        Vec2F(worldCoords.xMax(), worldCoords.yMin()), Vec2F(textureCoords.xMax(), textureCoords.yMin()),
        worldCoords.max(), textureCoords.max(),
        Vec2F(worldCoords.xMin(), worldCoords.yMax()), Vec2F(textureCoords.xMin(), textureCoords.yMax()),
        color, 1.0f);
  }

  if (opaqueCell && terrainLayer == TerrainLayer::Foreground && occlude && producedPiece)
    *opaqueCell = true;

  return occlude;
}

bool TilePainter::pieceRectOpaque(MaterialRenderPieceConstPtr const& piece, RectF const& texCoords) {
  int x0 = (int)std::floor(texCoords.xMin() + 0.001f), y0 = (int)std::floor(texCoords.yMin() + 0.001f);
  int x1 = (int)std::ceil(texCoords.xMax() - 0.001f), y1 = (int)std::ceil(texCoords.yMax() - 0.001f);
  if (x1 <= x0 || y1 <= y0)
    return false;

  String key = strf("{}?{};{};{};{}", piece->texture, x0, y0, x1, y1);
  if (auto found = m_opaquePieces.ptr(key))
    return *found;

  bool opaque = false;
  if (auto image = Root::singleton().assets()->tryImage(AssetPath(piece->texture))) {
    if (x0 >= 0 && y0 >= 0 && x1 <= (int)image->width() && y1 <= (int)image->height()) {
      if (image->pixelFormat() == PixelFormat::RGBA32 || image->pixelFormat() == PixelFormat::BGRA32) {
        opaque = true;
        unsigned width = image->width();
        uint8_t const* data = image->data();
        for (int y = y0; y < y1 && opaque; ++y) {
          uint8_t const* row = data + (size_t)y * width * 4;
          for (int x = x0; x < x1; ++x) {
            if (row[x * 4 + 3] != 255) {
              opaque = false;
              break;
            }
          }
        }
      } else {
        // Image formats without an alpha channel are fully opaque.
        opaque = true;
      }
    }
  }

  if (m_opaquePieces.size() > 4096)
    m_opaquePieces.clear();
  m_opaquePieces.set(key, opaque);
  return opaque;
}

bool TilePainter::pieceQuadOpaque(MaterialRenderPieceConstPtr const& piece, RectF const& texCoords) {
  int x0 = (int)std::floor(texCoords.xMin() + 0.001f), y0 = (int)std::floor(texCoords.yMin() + 0.001f);
  int x1 = (int)std::ceil(texCoords.xMax() - 0.001f), y1 = (int)std::ceil(texCoords.yMax() - 0.001f);
  if (x1 <= x0 || y1 <= y0)
    return false;

  String key = strf("{}?{};{};{};{}", piece->texture, x0, y0, x1, y1);
  if (auto found = m_opaqueQuads.ptr(key))
    return *found;

  bool opaque = false;
  if (auto image = Root::singleton().assets()->tryImage(AssetPath(piece->texture))) {
    if (x0 >= 0 && y0 >= 0 && x1 <= (int)image->width() && y1 <= (int)image->height()) {
      if (image->pixelFormat() == PixelFormat::RGBA32 || image->pixelFormat() == PixelFormat::BGRA32) {
        opaque = true;
        unsigned width = image->width(), height = image->height();
        uint8_t const* data = image->data();
        // Every texel inside the piece rectangle must be fully opaque.
        for (int y = y0; y < y1 && opaque; ++y) {
          uint8_t const* row = data + (size_t)y * width * 4;
          for (int x = x0; x < x1; ++x)
            if (row[x * 4 + 3] != 255) {
              opaque = false;
              break;
            }
        }
        // A one texel border may be sampled at the edges of the quad; partial alpha there could be
        // sampled too, so only full or zero alpha keeps the result identical without blending.
        int bx0 = std::max(0, x0 - 1), bx1 = std::min((int)width, x1 + 1);
        int by0 = std::max(0, y0 - 1), by1 = std::min((int)height, y1 + 1);
        for (int y = by0; y < by1 && opaque; ++y) {
          uint8_t const* row = data + (size_t)y * width * 4;
          bool insideY = (y >= y0 && y < y1);
          for (int x = bx0; x < bx1; ++x) {
            if (insideY && x >= x0 && x < x1)
              continue;
            uint8_t alpha = row[x * 4 + 3];
            if (alpha != 0 && alpha != 255) {
              opaque = false;
              break;
            }
          }
        }
      } else {
        // Image formats without an alpha channel are fully opaque.
        opaque = true;
      }
    }
  }

  if (m_opaqueQuads.size() > 4096)
    m_opaqueQuads.clear();
  m_opaqueQuads.set(key, opaque);
  return opaque;
}

bool TilePainter::pieceRectHasFullbrightTexel(MaterialRenderPieceConstPtr const& piece, RectF const& texCoords) {
  // Include one texel around the rectangle, which bilinear filtering can sample at the edges.
  int x0 = (int)std::floor(texCoords.xMin() + 0.001f) - 1, y0 = (int)std::floor(texCoords.yMin() + 0.001f) - 1;
  int x1 = (int)std::ceil(texCoords.xMax() - 0.001f) + 1, y1 = (int)std::ceil(texCoords.yMax() - 0.001f) + 1;
  if (x1 <= x0 || y1 <= y0)
    return false;

  String key = strf("{}?{};{};{};{}", piece->texture, x0, y0, x1, y1);
  if (auto found = m_fullbrightPieces.ptr(key))
    return *found;

  bool fullbright = false;
  if (auto image = Root::singleton().assets()->tryImage(AssetPath(piece->texture))) {
    int iw = (int)image->width(), ih = (int)image->height();
    if ((image->pixelFormat() == PixelFormat::RGBA32 || image->pixelFormat() == PixelFormat::BGRA32) && iw > 0 && ih > 0) {
      uint8_t const* data = image->data();
      int ax0 = std::max(0, x0), ay0 = std::max(0, y0);
      int ax1 = std::min(iw, x1), ay1 = std::min(ih, y1);
      for (int y = ay0; y < ay1 && !fullbright; ++y) {
        uint8_t const* row = data + (size_t)y * (size_t)iw * 4;
        for (int x = ax0; x < ax1; ++x) {
          // Alpha 254 is the fullbright marker of the world shader (futaraFullbright).
          if (row[x * 4 + 3] == 254) {
            fullbright = true;
            break;
          }
        }
      }
    }
  }

  if (m_fullbrightPieces.size() > 4096)
    m_fullbrightPieces.clear();
  m_fullbrightPieces.set(key, fullbright);
  return fullbright;
}

TilePainter::PieceQuadMask TilePainter::pieceQuadMask(MaterialRenderPieceConstPtr const& piece, RectF const& texCoords) {
  int x0 = (int)std::floor(texCoords.xMin() + 0.001f), y0 = (int)std::floor(texCoords.yMin() + 0.001f);
  int x1 = (int)std::ceil(texCoords.xMax() - 0.001f), y1 = (int)std::ceil(texCoords.yMax() - 0.001f);
  if (x1 <= x0 || y1 <= y0)
    return nullptr;
  // Only whole texel rectangles are trimmed; fractional rectangles use the original quad.
  if (std::abs(texCoords.xMin() - (float)x0) > 0.002f || std::abs(texCoords.yMin() - (float)y0) > 0.002f
      || std::abs(texCoords.xMax() - (float)x1) > 0.002f || std::abs(texCoords.yMax() - (float)y1) > 0.002f)
    return nullptr;

  String key = strf("{}?{};{};{};{}", piece->texture, x0, y0, x1, y1);
  if (auto found = m_pieceQuadMasks.ptr(key))
    return *found;

  PieceQuadMask result;
  if (auto image = Root::singleton().assets()->tryImage(AssetPath(piece->texture))) {
    int iw = (int)image->width(), ih = (int)image->height();
    if ((image->pixelFormat() == PixelFormat::RGBA32 || image->pixelFormat() == PixelFormat::BGRA32)
        && x0 >= 0 && y0 >= 0 && x1 <= iw && y1 <= ih) {
      uint8_t const* data = image->data();
      auto alphaAt = [&](int x, int y) -> uint8_t { return data[((size_t)y * iw + x) * 4 + 3]; };
      auto fullyOpaque = [&](int ax0, int ay0, int ax1, int ay1) -> bool {
        for (int y = ay0; y < ay1; ++y)
          for (int x = ax0; x < ax1; ++x)
            if (alphaAt(x, y) != 255)
              return false;
        // Same border rule as pieceQuadOpaque: no partially transparent texel can be sampled at the edges.
        int bx0 = std::max(0, ax0 - 1), bx1 = std::min(iw, ax1 + 1);
        int by0 = std::max(0, ay0 - 1), by1 = std::min(ih, ay1 + 1);
        for (int y = by0; y < by1; ++y)
          for (int x = bx0; x < bx1; ++x) {
            if (x >= ax0 && x < ax1 && y >= ay0 && y < ay1)
              continue;
            uint8_t alpha = alphaAt(x, y);
            if (alpha != 0 && alpha != 255)
              return false;
          }
        return true;
      };

      int minX = iw, maxX = -1, minY = ih, maxY = -1;
      for (int y = y0; y < y1; ++y) {
        uint8_t const* row = data + (size_t)y * iw * 4;
        for (int x = x0; x < x1; ++x)
          if (row[x * 4 + 3] != 0) {
            if (x < minX) minX = x;
            if (x > maxX) maxX = x;
            if (y < minY) minY = y;
            if (y > maxY) maxY = y;
          }
      }

      if (maxX < minX) {
        // Fully transparent rectangle: skip it when the neighbouring texels cannot bleed into it.
        bool fringe = false;
        int bx0 = std::max(0, x0 - 1), bx1 = std::min(iw, x1 + 1);
        int by0 = std::max(0, y0 - 1), by1 = std::min(ih, y1 + 1);
        for (int y = by0; y < by1 && !fringe; ++y)
          for (int x = bx0; x < bx1; ++x) {
            if (x >= x0 && x < x1 && y >= y0 && y < y1)
              continue;
            if (alphaAt(x, y) != 0) {
              fringe = true;
              break;
            }
          }
        if (!fringe)
          result = make_shared<List<PieceQuadPart>>();
      } else {
        const int margin = 2;
        int bx0 = std::max(x0, minX - margin), bx1 = std::min(x1, maxX + 1 + margin);
        int by0 = std::max(y0, minY - margin), by1 = std::min(y1, maxY + 1 + margin);
        double origArea = (double)(x1 - x0) * (double)(y1 - y0);
        double bboxArea = (double)(bx1 - bx0) * (double)(by1 - by0);

        // Sparse multi-tile pieces: try grids of cells (finest first) and keep one that cuts area
        // without adding many quads. Every non-transparent texel marks its cell and neighbours
        // within the filtering margin.
        bool useCells = false;
        List<RectF> cellRects;
        int width = x1 - x0, height = y1 - y0;
        int maxDim = std::max(width, height);
        for (int cell = 8; (width >= 16 || height >= 16) && cell < maxDim; cell *= 2) {
          int cols = (width + cell - 1) / cell, rows = (height + cell - 1) / cell;
          List<uint8_t> used((size_t)cols * rows, 0);
          for (int y = y0; y < y1; ++y) {
            uint8_t const* row = data + (size_t)y * iw * 4;
            for (int x = x0; x < x1; ++x) {
              if (row[x * 4 + 3] == 0)
                continue;
              int tx0 = std::max(x0, x - margin), tx1 = std::min(x1 - 1, x + margin);
              int ty0 = std::max(y0, y - margin), ty1 = std::min(y1 - 1, y + margin);
              int cx0 = (tx0 - x0) / cell, cx1 = (tx1 - x0) / cell;
              int cy0 = (ty0 - y0) / cell, cy1 = (ty1 - y0) / cell;
              for (int cy = cy0; cy <= cy1; ++cy)
                for (int cx = cx0; cx <= cx1; ++cx)
                  used[(size_t)cy * cols + cx] = 1;
            }
          }

          struct Run { int x0, x1, y0, y1; };
          List<Run> open, finished;
          for (int cy = 0; cy < rows; ++cy) {
            List<Run> current;
            for (int cx = 0; cx < cols;) {
              if (!used[(size_t)cy * cols + cx]) { ++cx; continue; }
              int start = cx;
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

          if (finished.size() > 128)
            continue;

          List<RectF> rects;
          double area = 0.0;
          for (auto const& run : finished) {
            float rx0 = (float)(x0 + run.x0 * cell), rx1 = (float)std::min(x1, x0 + run.x1 * cell);
            float ry0 = (float)(y0 + run.y0 * cell), ry1 = (float)std::min(y1, y0 + run.y1 * cell);
            if (rx1 > rx0 && ry1 > ry0) {
              rects.append(RectF(Vec2F(rx0, ry0), Vec2F(rx1, ry1)));
              area += (double)(rx1 - rx0) * (double)(ry1 - ry0);
            }
          }
          if (rects.size() <= 16 && area <= bboxArea * 0.7 && area <= bboxArea - 0.5) {
            cellRects = std::move(rects);
            useCells = true;
            break;
          }
          // Coarser cells only cover more area; stop once no saving is possible.
          if (area > bboxArea * 0.8)
            break;
        }

        if (useCells) {
          auto list = make_shared<List<PieceQuadPart>>();
          for (auto const& r : cellRects)
            list->append(PieceQuadPart{r, fullyOpaque((int)r.xMin(), (int)r.yMin(), (int)r.xMax(), (int)r.yMax())});
          result = list;
        } else if (bboxArea <= origArea - 0.5) {
          auto list = make_shared<List<PieceQuadPart>>();
          list->append(PieceQuadPart{RectF(Vec2F((float)bx0, (float)by0), Vec2F((float)bx1, (float)by1)),
              fullyOpaque(bx0, by0, bx1, by1)});
          result = list;
        }
      }
    }
  }

  if (m_pieceQuadMasks.size() > 4096)
    m_pieceQuadMasks.clear();
  m_pieceQuadMasks.set(key, result);
  return result;
}

bool TilePainter::parallaxVisibleRects(WorldCamera const& camera, List<RectI>& out, bool* fullCover, WorldRenderData const* darkSource) const {
  RectI tileRect = camera.worldTileRect();
  int w = tileRect.width(), h = tileRect.height();
  if (w <= 0 || h <= 0 || (uint64_t)w * (uint64_t)h > (1u << 20))
    return false;

  List<uint8_t> covered((size_t)w * (size_t)h, 0);
  size_t coveredCount = 0;
  auto markCoveredCell = [&](Vec2I const& pos) {
    int cx = pos[0] - tileRect.xMin(), cy = pos[1] - tileRect.yMin();
    if (cx >= 0 && cy >= 0 && cx < w && cy < h && !covered[(size_t)cy * w + cx]) {
      covered[(size_t)cy * w + cx] = 1;
      ++coveredCount;
    }
  };
  for (auto const& chunk : m_pendingTerrainChunks) {
    for (auto const& pos : chunk->opaqueCells)
      markCoveredCell(pos);
    // Dark cells whose background wall is replaced by opaque black also hide everything drawn before the tiles.
    if (darkSource) {
      for (auto const& block : chunk->backgroundBlocks) {
        if (block.quadCount == 0 || !isBackgroundBlockDark(block, tileRect, *darkSource))
          continue;
        int x0 = std::max(tileRect.xMin(), block.tileRect.xMin());
        int x1 = std::min(tileRect.xMax(), block.tileRect.xMax());
        int y0 = std::max(tileRect.yMin(), block.tileRect.yMin());
        int y1 = std::min(tileRect.yMax(), block.tileRect.yMax());
        for (int x = x0; x < x1; ++x)
          for (int y = y0; y < y1; ++y)
            markCoveredCell({x, y});
      }
    }
  }
  if (coveredCount == 0)
    return false;
  if (coveredCount == (size_t)w * (size_t)h) {
    // Every pixel of the screen is covered by an opaque tile, so everything drawn before the tiles is hidden.
    if (fullCover)
      *fullCover = true;
    return true;
  }

  // Merge the cells not covered by tiles into rectangles: horizontal runs first, then identical runs on
  // consecutive rows. Each rectangle is drawn as one clipped parallax quad, so keep the count low.
  // If the exact shape is too fragmented, retry with coarser square blocks whose visible area is a
  // superset of the real one (opaque tiles are drawn on top later, so extra pixels only cost a little).
  Vec2U screenSize = camera.screenSize();
  float scale = TilePixels * camera.pixelRatio();
  Vec2F tileMinScreen = camera.tileMinScreen();
  int sx = (int)screenSize[0], sy = (int)screenSize[1];
  constexpr size_t MaxRects = 256;

  auto buildRects = [&](int block, List<RectI>& rects) -> size_t {
    int bw = (w + block - 1) / block, bh = (h + block - 1) / block;
    List<uint8_t> visible((size_t)bw * bh, 0);
    for (int by = 0; by < bh; ++by)
      for (int bx = 0; bx < bw; ++bx) {
        int tx0 = bx * block, tx1 = std::min(w, tx0 + block);
        int ty0 = by * block, ty1 = std::min(h, ty0 + block);
        bool anyVisible = false;
        for (int cy = ty0; cy < ty1 && !anyVisible; ++cy)
          for (int cx = tx0; cx < tx1; ++cx)
            if (!covered[(size_t)cy * w + cx]) {
              anyVisible = true;
              break;
            }
        visible[(size_t)by * bw + bx] = anyVisible ? 1 : 0;
      }

    struct Run { int x0, x1, y0, y1; };
    List<Run> open, finished;
    for (int cy = 0; cy < bh; ++cy) {
      List<Run> current;
      for (int cx = 0; cx < bw;) {
        if (!visible[(size_t)cy * bw + cx]) { ++cx; continue; }
        int start = cx;
        while (cx < bw && visible[(size_t)cy * bw + cx]) ++cx;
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

    if (finished.size() > MaxRects)
      return finished.size();

    for (auto const& run : finished) {
      float fx0 = tileMinScreen[0] + (float)(run.x0 * block) * scale;
      float fx1 = tileMinScreen[0] + (float)std::min(w, run.x1 * block) * scale;
      float fy0 = tileMinScreen[1] + (float)(run.y0 * block) * scale;
      float fy1 = tileMinScreen[1] + (float)std::min(h, run.y1 * block) * scale;
      // Pixels whose centers lie inside [f0, f1). Rectangles touch without gaps or overlap, so no strip
      // of parallax is skipped between rows with a different terrain profile. Opaque tiles are drawn
      // over their own cells later using the same transformation, so no margin is needed.
      int ix0 = std::min(sx, std::max(0, (int)std::ceil(fx0 - 0.5f)));
      int ix1 = std::min(sx, std::max(0, (int)std::ceil(fx1 - 0.5f)));
      int iy0 = std::min(sy, std::max(0, (int)std::ceil(fy0 - 0.5f)));
      int iy1 = std::min(sy, std::max(0, (int)std::ceil(fy1 - 0.5f)));
      if (ix1 > ix0 && iy1 > iy0)
        rects.append(RectI(ix0, iy0, ix1, iy1));
    }
    return finished.size();
  };

  int maxDim = std::max(w, h);
  for (int block = 1;; block *= 2) {
    List<RectI> rects;
    size_t count = buildRects(block, rects);
    if (count <= MaxRects && !rects.empty()) {
      out = std::move(rects);
      return true;
    }
    if (block >= maxDim)
      return false;
  }
}

List<RenderPrimitive> TilePainter::mergeLiquidQuads(List<RenderPrimitive> const& primitives) {
  struct Q {
    float minX = 0, minY = 0, maxX = 0, maxY = 0;
    TexturePtr tex;
    Vec4B color = Vec4B::filled(255);
    float param1 = 1.0f;
  };

  List<Q> rects;
  List<RenderPrimitive> kept;
  for (auto const& prim : primitives) {
    if (!prim.is<RenderQuad>()) {
      kept.append(prim);
      continue;
    }
    auto const& q = prim.get<RenderQuad>();
    Q r;
    r.minX = r.maxX = q.a.screenCoordinate[0];
    r.minY = r.maxY = q.a.screenCoordinate[1];
    for (auto const* v : {&q.b, &q.c, &q.d}) {
      r.minX = std::min(r.minX, v->screenCoordinate[0]);
      r.maxX = std::max(r.maxX, v->screenCoordinate[0]);
      r.minY = std::min(r.minY, v->screenCoordinate[1]);
      r.maxY = std::max(r.maxY, v->screenCoordinate[1]);
    }
    r.tex = q.texture;
    r.color = q.a.color;
    r.param1 = q.a.param1;
    rects.append(r);
  }

  auto roundMerge = [&rects](bool horizontal) -> bool {
    bool changed = false;
    List<Q> out;
    List<char> used(rects.size(), 0);
    for (size_t i = 0; i < rects.size(); ++i) {
      if (used[i])
        continue;
      bool did = false;
      for (size_t j = i + 1; j < rects.size(); ++j) {
        if (used[j])
          continue;
        bool ok = false;
        if (rects[i].tex != rects[j].tex)
          continue;
        if (rects[i].color != rects[j].color)
          continue;
        if (horizontal) {
          if (rects[i].minY == rects[j].minY && rects[i].maxY == rects[j].maxY) {
            if (rects[i].maxX == rects[j].minX || rects[j].maxX == rects[i].minX)
              ok = true;
          }
        } else {
          if (rects[i].minX == rects[j].minX && rects[i].maxX == rects[j].maxX) {
            if (rects[i].maxY == rects[j].minY || rects[j].maxY == rects[i].minY)
              ok = true;
          }
        }
        if (ok) {
          Q m;
          m.minX = std::min(rects[i].minX, rects[j].minX);
          m.minY = std::min(rects[i].minY, rects[j].minY);
          m.maxX = std::max(rects[i].maxX, rects[j].maxX);
          m.maxY = std::max(rects[i].maxY, rects[j].maxY);
          m.tex = rects[i].tex;
          m.color = rects[i].color;
          m.param1 = rects[i].param1;
          out.append(m);
          used[i] = used[j] = 1;
          did = true;
          changed = true;
          break;
        }
      }
      if (!did) {
        out.append(rects[i]);
        used[i] = 1;
      }
    }
    rects = std::move(out);
    return changed;
  };

  bool changed = true;
  while (changed) {
    changed = false;
    changed |= roundMerge(true);
    changed |= roundMerge(false);
  }

  List<RenderPrimitive> result;
  for (auto const& r : rects) {
    float tp = (float)TilePixels;
    RenderQuad rq;
    rq.texture = r.tex;
    rq.a = RenderVertex{Vec2F(r.minX, r.minY), Vec2F(r.minX * tp, r.minY * tp), r.color, r.param1};
    rq.b = RenderVertex{Vec2F(r.maxX, r.minY), Vec2F(r.maxX * tp, r.minY * tp), r.color, r.param1};
    rq.c = RenderVertex{Vec2F(r.maxX, r.maxY), Vec2F(r.maxX * tp, r.maxY * tp), r.color, r.param1};
    rq.d = RenderVertex{Vec2F(r.minX, r.maxY), Vec2F(r.minX * tp, r.maxY * tp), r.color, r.param1};
    result.emplace_back(std::in_place_type_t<RenderQuad>(), rq);
  }
  for (auto const& p : kept)
    result.append(p);
  return result;
}

void TilePainter::produceLiquidPrimitives(HashMap<LiquidId, List<RenderPrimitive>>& primitives, Vec2I const& pos, WorldRenderData const& renderData, String const& renderDirectives) {
  RenderTile const& tile = getRenderTile(renderData, pos);

  float drawLevel = liquidDrawLevel(byteToFloat(tile.liquidLevel));
  if (drawLevel <= 0.0f)
    return;

  RenderTile const& tileBottom = getRenderTile(renderData, pos - Vec2I(0, 1));
  float bottomDrawLevel = liquidDrawLevel(byteToFloat(tileBottom.liquidLevel));

  RectF worldRect;
  if (tileBottom.foreground == EmptyMaterialId && bottomDrawLevel < 1.0f)
    worldRect = RectF::withSize(Vec2F(pos), Vec2F::filled(1.0f)).expanded(drawLevel);
  else
    worldRect = RectF::withSize(Vec2F(pos), Vec2F(1.0f, drawLevel));

  auto texRect = worldRect.scaled(TilePixels);

  auto const& liquid = m_liquids[tile.liquidId];
  primitives[tile.liquidId].emplace_back(std::in_place_type_t<RenderQuad>(), liquid.texture,
      worldRect.min(), texRect.min(),
      Vec2F(worldRect.xMax(), worldRect.yMin()), Vec2F(texRect.xMax(), texRect.yMin()),
      worldRect.max(), texRect.max(),
      Vec2F(worldRect.xMin(), worldRect.yMax()), Vec2F(texRect.xMin(), texRect.yMax()),
      liquid.color, 1.0f);
}

float TilePainter::liquidDrawLevel(float liquidLevel) const {
  return clamp((liquidLevel - m_liquidDrawLevels[0]) / (m_liquidDrawLevels[1] - m_liquidDrawLevels[0]), 0.0f, 1.0f);
}

} // namespace Star
