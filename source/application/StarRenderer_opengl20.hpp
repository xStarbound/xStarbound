#ifndef STAR_RENDERER_OPENGL_HPP
#define STAR_RENDERER_OPENGL_HPP

#include "StarTextureAtlas.hpp"
#include "StarRenderer.hpp"

#include "GL/glew.h"

namespace Star {

STAR_CLASS(OpenGl20Renderer);

constexpr size_t FrameBufferCount = 1;

// OpenGL 2.0 implementation of Renderer.  OpenGL context must be created and
// active during construction, destruction, and all method calls.
class OpenGl20Renderer : public Renderer {
public:
  OpenGl20Renderer();
  ~OpenGl20Renderer();

  String rendererId() const override;
  Vec2U screenSize() const override;

  void loadConfig(Json const& config) override;
  void loadEffectConfig(String const& name, Json const& effectConfig, StringMap<String> const& shaders) override;

  void setEffectParameter(String const& parameterName, RenderEffectParameter const& parameter) override;
  void setEffectScriptableParameter(String const& effectName, String const& parameterName, RenderEffectParameter const& parameter) override;
  Maybe<RenderEffectParameter> getEffectScriptableParameter(String const& effectName, String const& parameterName) override;
  Maybe<VariantTypeIndex> getEffectScriptableParameterType(String const& effectName, String const& parameterName) override;
  void setGlobalEffectParameter(String const& parameterName, RenderEffectParameter const& parameter) override;
  Maybe<RenderEffectParameter> getGlobalEffectParameter(String const& parameterName) const override;
  void setEffectTexture(String const& textureName, Image const& image) override;
  void setTexture(String const& textureName, Image const& image) override;
  void setTileGridSize(Vec2U tileGridSize) override;
  void setFrameBufferHdr(String const& frameBufferId, bool hdr) override;
  void setBlendModeOverride(Maybe<BlendMode> const& mode) override;
  void setWorldDirectToScreen(bool direct) override;
  Vec2U currentFrameBufferSize() const override;
  String currentEffectName() const override;

  void setScissorRect(Maybe<RectI> const& scissorRect) override;

  bool switchEffectConfig(String const& name) override;
  bool copyEffectState(String const& from, String const& to) override;
  bool clearFrameBuffer(String const& id) override;

  TexturePtr createTexture(Image const& texture, TextureAddressing addressing, TextureFiltering filtering) override;
  void setSizeLimitEnabled(bool enabled) override;
  void setMultiTexturingEnabled(bool enabled) override;
  TextureGroupPtr createTextureGroup(TextureGroupSize size, TextureFiltering filtering) override;
  RenderBufferPtr createRenderBuffer() override;

  List<RenderPrimitive>& immediatePrimitives() override;
  void render(RenderPrimitive primitive) override;
  void renderBuffer(RenderBufferPtr const& renderBuffer, Mat3F const& transformation, bool replace) override;

  void flush() override;

  void setScreenSize(Vec2U screenSize);

  void startFrame();
  void finishFrame();

private:
  struct GlTextureAtlasSet : public TextureAtlasSet<GLuint> {
  public:
    GlTextureAtlasSet(unsigned atlasNumCells);

    GLuint createAtlasTexture(Vec2U const& size, PixelFormat pixelFormat) override;
    void destroyAtlasTexture(GLuint const& glTexture) override;
    void copyAtlasPixels(GLuint const& glTexture, Vec2U const& bottomLeft, Image const& image) override;

    TextureFiltering textureFiltering;
  };

  struct GlTextureGroup : enable_shared_from_this<GlTextureGroup>, public TextureGroup {
    GlTextureGroup(unsigned atlasNumCells);
    ~GlTextureGroup();

    TextureFiltering filtering() const override;
    TexturePtr create(Image const& texture) override;

    GlTextureAtlasSet textureAtlasSet;
  };

  struct GlTexture : public Texture {
    virtual GLuint glTextureId() const = 0;
    virtual Vec2U glTextureSize() const = 0;
    virtual Vec2U glTextureCoordinateOffset() const = 0;
  };

  struct GlGroupedTexture : public GlTexture {
    ~GlGroupedTexture();

    Vec2U size() const override;
    TextureFiltering filtering() const override;
    TextureAddressing addressing() const override;

    GLuint glTextureId() const override;
    Vec2U glTextureSize() const override;
    Vec2U glTextureCoordinateOffset() const override;

    void incrementBufferUseCount();
    void decrementBufferUseCount();

    unsigned bufferUseCount = 0;
    shared_ptr<GlTextureGroup> parentGroup;
    GlTextureAtlasSet::TextureHandle parentAtlasTexture = nullptr;
  };

  struct GlLoneTexture : public GlTexture {
    ~GlLoneTexture();

    Vec2U size() const override;
    TextureFiltering filtering() const override;
    TextureAddressing addressing() const override;

    GLuint glTextureId() const override;
    Vec2U glTextureSize() const override;
    Vec2U glTextureCoordinateOffset() const override;

    GLuint textureId = 0;
    Vec2U textureSize;
    TextureAddressing textureAddressing = TextureAddressing::Clamp;
    TextureFiltering textureFiltering = TextureFiltering::Nearest;
  };

  struct GlRenderVertex {
    Vec2F screenCoordinate;
    Vec2F textureCoordinate;
    float textureIndex;
    Vec4B color;
    float param1;
  };

  struct GlRenderBuffer : public RenderBuffer {
    struct GlVertexBufferTexture {
      GLuint texture;
      Vec2U size;
    };

    struct GlVertexBuffer {
      List<GlVertexBufferTexture> textures;
      GLuint vertexBuffer = 0;
      size_t vertexCount = 0;
    };

    ~GlRenderBuffer();

    void set(List<RenderPrimitive>& primitives) override;

    RefPtr<GlTexture> whiteTexture;
    ByteArray accumulationBuffer;

    HashSet<TexturePtr> usedTextures;
    List<GlVertexBuffer> vertexBuffers;

    bool useMultiTexturing = true;
  };

  struct EffectParameter {
    GLint parameterUniform = -1;
    VariantTypeIndex parameterType = 0;
    Maybe<RenderEffectParameter> parameterValue;
    bool scriptable = false;
  };

  struct EffectTexture {
    GLint textureUniform = -1;
    unsigned textureUnit = 0;
    TextureAddressing textureAddressing = TextureAddressing::Clamp;
    TextureFiltering textureFiltering = TextureFiltering::Linear;
    GLint textureSizeUniform = -1;
    RefPtr<GlLoneTexture> textureValue;
    // Last image uploaded to textureValue, so an unchanged image is not uploaded again.
    Image uploadedImage;
  };

  struct GlFrameBuffer : RefCounter {
    enum class SizeMode : uint8_t {
      Screen,
      Fixed,
      TileGrid
    };

    GLuint id = 0;
    RefPtr<GlLoneTexture> texture;
    List<RefPtr<GlLoneTexture>> extraAttachments;

    bool hasAlt = false;
    // Set when an effect renders into the alt buffer. Unused alt buffers do not need clearing.
    bool altUsed = false;
    bool swapped = false;
    GLuint altId = 0;
    RefPtr<GlLoneTexture> altTexture;
    List<RefPtr<GlLoneTexture>> altExtraAttachments;

    Json config;
    JsonArray attachmentConfigs;
    Maybe<String> explicitFormat;
    Maybe<String> configuredFormat;
    bool reducedPrecision = false;
    SizeMode sizeMode = SizeMode::Screen;
    unsigned sizeDiv = 1;
    unsigned sizeMul = 1;
    // Extra pixels added on every side of a screen sized buffer.
    unsigned sizeMargin = 0;
    Maybe<Vec2U> overrideSize;
    Vec2U currentSize = Vec2U(256, 256);
    bool alpha = false;
    bool hdr = false;
    bool clear = true;
    Maybe<Vec4F> clearColor;
    bool blitted = false;
    // Set each frame when clear is on; cleared the first time the buffer is used that frame.
    bool needsClear = false;

    GlFrameBuffer(Json const& config);
    ~GlFrameBuffer();

    void enableAlt();
    void resize(Vec2U const& newSize);
    bool canReducePrecision() const;
    void setReducedPrecision(bool reduced);
    void reallocateTextures();
    GLuint drawId() const;
    GLuint readId(bool useAlt) const;
    RefPtr<GlLoneTexture> resolveForSampling(bool useAlt, unsigned attachmentIdx = 0);
    void swap();
  };

  class Effect {
  public:
    String name;
    GLuint program = 0;
    Json config;
    bool includeVBTextures = true;
    bool doubleBuffered = false;
    BlendMode blendMode = BlendMode::Alpha;
    StringMap<EffectParameter> parameters;
    StringMap<EffectTexture> textures;

    StringMap<GLint> attributes;
    StringMap<GLint> uniforms;
    StringMap<GLint> globalUniforms;

    GLint getAttribute(String const& name);
    GLint getUniform(String const& name);
  };

  static bool logGlErrorSummary(String prefix);
  static bool sameImageData(Image const& a, Image const& b);
  static void uploadTextureImage(PixelFormat pixelFormat, Vec2U size, uint8_t const* data);
  static void parseGlTextureFormat(Maybe<String> const& explicitFormat, bool hdr, bool alpha, GLenum& internalFormat, GLenum& format, GLenum& type);
  static void uploadUniformValue(GLint loc, RenderEffectParameter const& value);

  static RefPtr<GlLoneTexture> createGlTexture(Image const& texture, TextureAddressing addressing, TextureFiltering filtering);

  shared_ptr<GlRenderBuffer> createGlRenderBuffer();

  void flushImmediatePrimitives();

  void renderGlBuffer(GlRenderBuffer const& renderBuffer, Mat3F const& transformation, bool replace = false);

  void setupGlUniforms(Effect& effect);
  void applyBlendMode(BlendMode mode);
  void updateFrameBufferSizes();
  Vec2U targetFrameBufferSize(GlFrameBuffer const& fb) const;

  RefPtr<OpenGl20Renderer::GlFrameBuffer> getGlFrameBuffer(String const& id);
  void blitGlFrameBuffer(RefPtr<OpenGl20Renderer::GlFrameBuffer> const& frameBuffer, bool useAlt = false);
  void switchGlFrameBuffer(RefPtr<OpenGl20Renderer::GlFrameBuffer> const& frameBuffer, bool swapBefore = false);
  void ensureGlFrameBufferCleared(GlFrameBuffer& frameBuffer);
  void clearDefaultFramebuffer();

  Vec2U m_screenSize;
  Vec2U m_tileGridSize = Vec2U(64, 64);

  GLuint m_program = 0;

  GLint m_positionAttribute = -1;
  GLint m_texCoordAttribute = -1;
  GLint m_texIndexAttribute = -1;
  GLint m_colorAttribute = -1;
  GLint m_param1Attribute = -1;

  List<GLint> m_textureUniforms = {};
  List<GLint> m_textureSizeUniforms = {};
  GLint m_screenSizeUniform = -1;
  GLint m_renderTargetSizeUniform = -1;
  GLint m_fullScreenSizeUniform = -1;
  GLint m_vertexTransformUniform = -1;

  StringMap<Effect> m_effects;
  Effect* m_currentEffect = nullptr;
  StringMap<RenderEffectParameter> m_globalParameters;

  StringMap<RefPtr<GlLoneTexture>> m_textures;
  // Last image uploaded to each shared texture, so an unchanged image is not uploaded again.
  StringMap<Image> m_uploadedImages;
  StringMap<RefPtr<GlFrameBuffer>> m_frameBuffers;

  RefPtr<GlFrameBuffer> m_currentFrameBuffer;
  BlendMode m_currentBlendMode = BlendMode::Alpha;
  Maybe<BlendMode> m_blendModeOverride;
  bool m_defaultNeedsClear = false;
  bool m_worldDirect = false;

  RefPtr<GlTexture> m_whiteTexture;

  Maybe<RectI> m_scissorRect;

  bool m_limitTextureGroupSize = false;
  bool m_useMultiTexturing = true;
  List<shared_ptr<GlTextureGroup>> m_liveTextureGroups;

  List<RenderPrimitive> m_immediatePrimitives;
  shared_ptr<GlRenderBuffer> m_immediateRenderBuffer;
};

}

#endif
