#ifndef STAR_NEW_TILE_PAINTER_HPP
#define STAR_NEW_TILE_PAINTER_HPP

#include "StarMaterialRenderProfile.hpp"
#include "StarRenderer.hpp"
#include "StarTileDrawer.hpp"
#include "StarTtlCache.hpp"
#include "StarWorldCamera.hpp"
#include "StarWorldRenderData.hpp"

namespace Star {

STAR_CLASS(Assets);
STAR_CLASS(MaterialDatabase);
STAR_CLASS(TilePainter);

class TilePainter : public TileDrawer {
public:
  // The rendered tiles are split and cached in chunks of RenderChunkSize x
  // RenderChunkSize.  This means that, around the border, there may be as many
  // as RenderChunkSize - 1 tiles rendered outside of the viewing area from
  // chunk alignment.  In addition to this, there is also a region around each
  // tile that is used for neighbor based rendering rules which has a max of
  // MaterialRenderProfileMaxNeighborDistance.  If the given tile data does not
  // extend RenderChunkSize + MaterialRenderProfileMaxNeighborDistance - 1
  // around the viewing area, then border chunks can continuously change hash,
  // and will be recomputed too often.
  static unsigned const RenderChunkSize = 16;
  static unsigned const BorderTileSize = RenderChunkSize + MaterialRenderProfileMaxNeighborDistance - 1;

  struct TerrainLayerDirectives {
    String foreground = "";
    String midground = "";
    String background = "";
  };

  struct TilePainterDirectives {
    TerrainLayerDirectives terrainLayers = TerrainLayerDirectives{"", "", ""};
    String liquids = "";
  };

  TilePainter(RendererPtr renderer);

  // FezzedOne: That `liquidDirectives` parameter is there because liquid textures are «pre-baked».
  void flushCaches(String const& liquidDirectives = "");

  // Adjusts lighting levels for liquids and/or any global lightmap value multiplier.
  void adjustLighting(WorldRenderData& renderData, Maybe<Vec3F> const& lightMultiplier = {}) const;

  // Sets up chunk data for every chunk that intersects the rendering region
  // and prepares it for rendering.  Do not call cleanup in between calling
  // setup and each render method.
  void setup(WorldCamera const& camera, WorldRenderData& renderData,
      TilePainterDirectives const& renderDirectives = TilePainterDirectives{TerrainLayerDirectives{"", "", ""}, ""});

  // When darkSource is given, fully dark cells with a fully opaque background wall are replaced by
  // opaque black cells (drawn only where the screen can see them).
  void renderBackground(WorldCamera const& camera, WorldRenderData const* darkSource = nullptr);
  void renderMidground(WorldCamera const& camera);
  void renderLiquid(WorldCamera const& camera);
  void renderForeground(WorldCamera const& camera);

  // Draw fully opaque tile quads without blending (default true). Toggling clears cached terrain chunks.
  void setOpaqueSplit(bool split);
  // Crop terrain tile quads to their non-transparent texels (default true). Toggling clears cached terrain chunks.
  void setTileTrim(bool trim);
  // Draw the background tiles once into an offscreen buffer and reuse it while the visible chunks stay
  // the same and the camera stays within the margin. Only valid with classic lighting and no colour
  // adjustments.
  void setBackgroundCache(bool enabled);
  // For when the renderer recreates its frame buffers, which loses the cache contents.
  void invalidateBackgroundCache();
  // Tiles around the screen that the cache draws, and so must be present in the render data.
  unsigned backgroundCacheMarginTiles(WorldCamera const& camera) const;
  // Skip drawing background walls in fully dark cells (default true).
  void setDarkTrim(bool trim);

  // Screen rectangles not covered by an opaque tile (or a dark background wall cell that is replaced by
  // black), merged into as few rectangles as possible.
  // Returns false when the tile data does not help (no covered tile, too many pieces, ...).
  bool parallaxVisibleRects(WorldCamera const& camera, List<RectI>& out, bool* fullCover = nullptr,
      WorldRenderData const* darkSource = nullptr) const;

  // Clears any render data, as well as cleaning up old cached textures and
  // chunks.
  void cleanup();

private:
  typedef uint64_t QuadZLevel;
  typedef uint64_t ChunkHash;

  enum class TerrainLayer { Background,
    Midground,
    Foreground };

  struct LiquidInfo {
    TexturePtr texture;
    Vec4B color;
    Vec3F bottomLightMix;
    float textureMovementFactor;
  };

  struct LiquidChunk {
    RectI tileRect;
    HashMap<LiquidId, RenderBufferPtr> buffers;
  };

  struct TerrainLayerBuffer {
    RenderBufferPtr buffer;
    // Every quad of the buffer covers its pixels fully, so it can be drawn without blending.
    bool opaque = false;
  };

  // Background wall quads are grouped in DarkBlockSize x DarkBlockSize tile blocks so whole dark blocks
  // can be skipped without rebuilding the cached chunk when the light changes.
  static unsigned const DarkBlockSize = 8;
  static unsigned const DarkBlocksPerChunk = RenderChunkSize / DarkBlockSize;

  struct BackgroundBlock {
    RectI tileRect;
    // Per-cell bits (x + y * DarkBlockSize): the cell has a cullable background quad / an uncullable one.
    uint64_t cullableCells = 0;
    uint64_t uncullableCells = 0;
    HashMap<QuadZLevel, List<TerrainLayerBuffer>> layers;
    size_t quadCount = 0;
  };

  struct PieceQuadPart {
    // Texture rectangle in texels, inside the original piece rectangle.
    RectF rect;
    bool opaque = false;
  };
  // Null means the original rectangle is used unchanged; an empty list means it draws nothing.
  typedef shared_ptr<List<PieceQuadPart> const> PieceQuadMask;
  typedef HashMap<TerrainLayer, HashMap<QuadZLevel, List<TerrainLayerBuffer>>> TerrainLayerBuffers;

  struct TerrainChunk {
    RectI tileRect;
    // Midground and Foreground layer buffers (background uses backgroundBlocks).
    TerrainLayerBuffers layers;
    List<BackgroundBlock> backgroundBlocks;
    // Background quads that cannot be culled per cell (larger than one cell, fullbright texels, damage).
    HashMap<QuadZLevel, List<TerrainLayerBuffer>> backgroundExtraLayers;
    // World tile positions whose cell is fully covered by an opaque foreground block or background wall.
    List<Vec2I> opaqueCells;
    // Some background quad has fullbright texels, which must not be lit by the cache composite.
    bool fullbrightBackground = false;
  };


  typedef tuple<MaterialId, MaterialRenderPieceIndex, MaterialHue, bool> MaterialPieceTextureKey;
  typedef String AssetTextureKey;
  typedef Variant<MaterialPieceTextureKey, AssetTextureKey> TextureKey;

  struct TextureKeyHash {
    size_t operator()(TextureKey const& key) const;
  };

  // chunkIndex here is the index of the render chunk such that chunkIndex *
  // RenderChunkSize results in the coordinate of the lower left most tile in
  // the render chunk.

  static ChunkHash terrainChunkHash(WorldRenderData& renderData, Vec2I chunkIndex);
  static ChunkHash liquidChunkHash(WorldRenderData& renderData, Vec2I chunkIndex);

  void renderTerrainChunks(WorldCamera const& camera, TerrainLayer terrainLayer, WorldRenderData const* darkSource = nullptr);
  // Draws the background from the cache buffer, rebuilding it if needed. False if it must be drawn directly.
  bool renderCachedBackground(WorldCamera const& camera, RectI const& visibleTiles, Mat3F const& transformation);
  // True when every visible cell of the block is dark and has a fully opaque background wall, so it
  // can be replaced by an opaque black cell.
  bool isBackgroundBlockDark(BackgroundBlock const& block, RectI const& visibleTiles, WorldRenderData const& renderData) const;

  shared_ptr<TerrainChunk const> getTerrainChunk(WorldRenderData& renderData, Vec2I chunkIndex, TerrainLayerDirectives const& renderDirectives = {"", "", ""});
  shared_ptr<LiquidChunk const> getLiquidChunk(WorldRenderData& renderData, Vec2I chunkIndex, String const& renderDirectives = "");

  bool produceTerrainPrimitives(HashMap<QuadZLevel, List<RenderPrimitive>>& primitives,
      TerrainLayer terrainLayer, Vec2I const& pos, WorldRenderData const& renderData, String const& renderDirectives = "",
      bool* opaqueCell = nullptr, HashMap<QuadZLevel, List<uint8_t>>* opaqueFlags = nullptr,
      HashMap<QuadZLevel, List<uint8_t>>* cullableFlags = nullptr);
  // True when every texel of the given piece texture rectangle has full alpha.
  bool pieceRectOpaque(MaterialRenderPieceConstPtr const& piece, RectF const& texCoords);
  // True when every texel a piece quad can sample is fully opaque or fully transparent, and no
  // partially transparent texel can be sampled at its edges.
  bool pieceQuadOpaque(MaterialRenderPieceConstPtr const& piece, RectF const& texCoords);
  // True when the piece texture rectangle (or a filtering neighbour) has an alpha 254 texel, which the
  // futaraFullbright rule draws without lighting.
  bool pieceRectHasFullbrightTexel(MaterialRenderPieceConstPtr const& piece, RectF const& texCoords);
  // Non-transparent parts of a piece quad. Crops transparent borders and splits sparse pieces into
  // cells, keeping a margin for bilinear filtering. Cached per texture rectangle.
  PieceQuadMask pieceQuadMask(MaterialRenderPieceConstPtr const& piece, RectF const& texCoords);
  void produceLiquidPrimitives(HashMap<LiquidId, List<RenderPrimitive>>& primitives, Vec2I const& pos, WorldRenderData const& renderData, String const& renderDirectives = "");
  // Merge adjacent liquid quads of the same liquid into maximal rectangles to reduce primitive/draw-call count.
  List<RenderPrimitive> mergeLiquidQuads(List<RenderPrimitive> const& primitives);

  float liquidDrawLevel(float liquidLevel) const;

  List<LiquidInfo> m_liquids;

  bool m_opaqueSplit = true;
  bool m_tileTrim = true;
  bool m_backgroundCache = false;
  bool m_backgroundCacheBlocked = false;
  bool m_buildingFullbrightBackground = false;
  // Must match sizeMargin of the tileCache frame buffer.
  static unsigned const BackgroundCacheMargin = 128;
  // A redraw is only worth it if the previous one lasted at least this many frames.
  static unsigned const BackgroundCacheMinFrames = 4;
  // Camera position and chunks, either of the cache buffer contents or of the previous frame.
  struct BackgroundCacheState {
    Vec2F origin;
    float scale = 0.0f;
    Vec2U screenSize;
    List<shared_ptr<TerrainChunk const>> chunks;
  };
  BackgroundCacheState m_backgroundCacheContents;
  BackgroundCacheState m_backgroundCachePrevious;
  bool m_backgroundCacheValid = false;
  unsigned m_backgroundCacheAge = BackgroundCacheMinFrames;
  bool m_darkTrim = true;

  RendererPtr m_renderer;
  TextureGroupPtr m_textureGroup;

  HashTtlCache<TextureKey, TexturePtr, TextureKeyHash> m_textureCache;
  HashMap<String, bool> m_opaquePieces;
  HashMap<String, bool> m_opaqueQuads;
  HashMap<String, bool> m_fullbrightPieces;
  HashMap<String, PieceQuadMask> m_pieceQuadMasks;
  HashTtlCache<pair<Vec2I, ChunkHash>, shared_ptr<TerrainChunk const>> m_terrainChunkCache;
  HashTtlCache<pair<Vec2I, ChunkHash>, shared_ptr<LiquidChunk const>> m_liquidChunkCache;

  List<shared_ptr<TerrainChunk const>> m_pendingTerrainChunks;
  List<shared_ptr<LiquidChunk const>> m_pendingLiquidChunks;

  Maybe<Vec2F> m_lastCameraCenter;
  Vec2F m_cameraPan;
};

} // namespace Star

#endif
