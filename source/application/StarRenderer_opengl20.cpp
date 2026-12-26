#include "StarRenderer_opengl20.hpp"
#include "StarCasting.hpp"
#include "StarJsonExtra.hpp"
#include "StarLogging.hpp"
#include <cstring>

namespace Star {

size_t const MultiTextureCount = 4;

char const* DefaultVertexShader = R"SHADER(
#version 110

uniform vec2 textureSize0;
uniform vec2 textureSize1;
uniform vec2 textureSize2;
uniform vec2 textureSize3;
uniform vec2 screenSize;
uniform mat3 vertexTransform;

attribute vec2 vertexPosition;
attribute vec2 vertexTextureCoordinate;
attribute float vertexTextureIndex;
attribute vec4 vertexColor;
attribute float vertexParam1;

varying vec2 fragmentTextureCoordinate;
varying float fragmentTextureIndex;
varying vec4 fragmentColor;

void main() {
  vec2 screenPosition = (vertexTransform * vec3(vertexPosition, 1.0)).xy;
  gl_Position = vec4(screenPosition / screenSize * 2.0 - 1.0, 0.0, 1.0);
  if (vertexTextureIndex > 2.9) {
    fragmentTextureCoordinate = vertexTextureCoordinate / textureSize3;
  } else if (vertexTextureIndex > 1.9) {
    fragmentTextureCoordinate = vertexTextureCoordinate / textureSize2;
  } else if (vertexTextureIndex > 0.9) {
    fragmentTextureCoordinate = vertexTextureCoordinate / textureSize1;
  } else {
    fragmentTextureCoordinate = vertexTextureCoordinate / textureSize0;
  }
  fragmentTextureIndex = vertexTextureIndex;
  fragmentColor = vertexColor;
}
)SHADER";

char const* DefaultFragmentShader = R"SHADER(
#version 110

uniform sampler2D texture0;
uniform sampler2D texture1;
uniform sampler2D texture2;
uniform sampler2D texture3;

varying vec2 fragmentTextureCoordinate;
varying float fragmentTextureIndex;
varying vec4 fragmentColor;

void main() {
  if (fragmentTextureIndex > 2.9) {
    gl_FragColor = texture2D(texture3, fragmentTextureCoordinate) * fragmentColor;
  } else if (fragmentTextureIndex > 1.9) {
    gl_FragColor = texture2D(texture2, fragmentTextureCoordinate) * fragmentColor;
  } else if (fragmentTextureIndex > 0.9) {
    gl_FragColor = texture2D(texture1, fragmentTextureCoordinate) * fragmentColor;
  } else {
    gl_FragColor = texture2D(texture0, fragmentTextureCoordinate) * fragmentColor;
  }
}
)SHADER";

OpenGl20Renderer::OpenGl20Renderer() {
  auto glewResult = glewInit();
  if (glewResult != GLEW_OK && glewResult != GLEW_ERROR_NO_GLX_DISPLAY)
    throw RendererException("Could not initialize GLEW");

  if (!GLEW_VERSION_2_0)
    throw RendererException("OpenGL 2.0 not available!");

  Logger::info("OpenGL version: '{}' vendor: '{}' renderer: '{}' shader: '{}'",
      (const char*)glGetString(GL_VERSION),
      (const char*)glGetString(GL_VENDOR),
      (const char*)glGetString(GL_RENDERER),
      (const char*)glGetString(GL_SHADING_LANGUAGE_VERSION));

  glClearColor(0.0, 0.0, 0.0, 1.0);
  glEnable(GL_TEXTURE_2D);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDisable(GL_DEPTH_TEST);

  m_whiteTexture = createGlTexture(Image::filled({1, 1}, Vec4B(255, 255, 255, 255), PixelFormat::RGBA32),
      TextureAddressing::Clamp,
      TextureFiltering::Nearest);
  m_immediateRenderBuffer = createGlRenderBuffer();

  loadEffectConfig("internal", JsonObject(), {{"vertex", DefaultVertexShader}, {"fragment", DefaultFragmentShader}});

  m_limitTextureGroupSize = false;
  m_useMultiTexturing = true;

  logGlErrorSummary("OpenGL errors during renderer initialization");
}

OpenGl20Renderer::~OpenGl20Renderer() {
  for (auto& effect : m_effects)
    glDeleteProgram(effect.second.program);

  m_frameBuffers.clear();
  logGlErrorSummary("OpenGL errors during shutdown");
}

String OpenGl20Renderer::rendererId() const {
  return "OpenGL20";
}

Vec2U OpenGl20Renderer::screenSize() const {
  return m_screenSize;
}

void OpenGl20Renderer::parseGlTextureFormat(Maybe<String> const& explicitFormat, bool hdr, bool alpha, GLenum& internalFormat, GLenum& format, GLenum& type) {
  if (explicitFormat) {
    String f = explicitFormat->toUpper();
    if (f == "RGBA32F") {
      internalFormat = GL_RGBA32F;
      format = GL_RGBA;
      type = GL_FLOAT;
      return;
    } else if (f == "RGB32F") {
      internalFormat = GL_RGB32F;
      format = GL_RGB;
      type = GL_FLOAT;
      return;
    } else if (f == "RG32F") {
      internalFormat = GL_RG32F;
      format = GL_RG;
      type = GL_FLOAT;
      return;
    } else if (f == "R32F") {
      internalFormat = GL_R32F;
      format = GL_RED;
      type = GL_FLOAT;
      return;
    } else if (f == "RGBA16F") {
      internalFormat = GL_RGBA16F;
      format = GL_RGBA;
      type = GL_FLOAT;
      return;
    } else if (f == "RGB16F") {
      internalFormat = GL_RGB16F;
      format = GL_RGB;
      type = GL_FLOAT;
      return;
    } else if (f == "RG16F") {
      internalFormat = GL_RG16F;
      format = GL_RG;
      type = GL_FLOAT;
      return;
    } else if (f == "R16F") {
      internalFormat = GL_R16F;
      format = GL_RED;
      type = GL_FLOAT;
      return;
    } else if (f == "RGBA8") {
      internalFormat = GL_RGBA8;
      format = GL_RGBA;
      type = GL_UNSIGNED_BYTE;
      return;
    } else if (f == "RGB8") {
      internalFormat = GL_RGB8;
      format = GL_RGB;
      type = GL_UNSIGNED_BYTE;
      return;
    }
  }
  if (hdr) {
    // Use RGBA16F even when alpha is omitted so FBO completeness is guaranteed across all GL drivers.
    format = GL_RGBA;
    internalFormat = GL_RGBA16F;
    type = GL_FLOAT;
    return;
  }
  format = alpha ? GL_RGBA : GL_RGB;
  internalFormat = alpha ? GL_RGBA8 : GL_RGB8;
  type = GL_UNSIGNED_BYTE;
}

void OpenGl20Renderer::uploadUniformValue(GLint loc, RenderEffectParameter const& value) {
  if (loc == -1)
    return;
  if (auto v = value.ptr<bool>())
    glUniform1i(loc, *v ? 1 : 0);
  else if (auto v = value.ptr<int>())
    glUniform1i(loc, *v);
  else if (auto v = value.ptr<float>())
    glUniform1f(loc, *v);
  else if (auto v = value.ptr<Vec2F>())
    glUniform2f(loc, (*v)[0], (*v)[1]);
  else if (auto v = value.ptr<Vec3F>())
    glUniform3f(loc, (*v)[0], (*v)[1], (*v)[2]);
  else if (auto v = value.ptr<Vec4F>())
    glUniform4f(loc, (*v)[0], (*v)[1], (*v)[2], (*v)[3]);
}

void OpenGl20Renderer::applyBlendMode(BlendMode mode) {
  if (m_currentBlendMode == mode)
    return;
  m_currentBlendMode = mode;
  switch (mode) {
    case BlendMode::Alpha:
      glEnable(GL_BLEND);
      glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
      break;
    case BlendMode::Additive:
      glEnable(GL_BLEND);
      glBlendFunc(GL_SRC_ALPHA, GL_ONE);
      break;
    case BlendMode::AdditiveRaw:
      glEnable(GL_BLEND);
      glBlendFunc(GL_ONE, GL_ONE);
      break;
    case BlendMode::Multiply:
      glEnable(GL_BLEND);
      glBlendFunc(GL_DST_COLOR, GL_ZERO);
      break;
    case BlendMode::Replace:
      glDisable(GL_BLEND);
      break;
    case BlendMode::AlphaAccumulate:
      glEnable(GL_BLEND);
      glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
      break;
    case BlendMode::PreMultiplied:
      glEnable(GL_BLEND);
      glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
      break;
  }
}

void OpenGl20Renderer::setBlendModeOverride(Maybe<BlendMode> const& mode) {
  flushImmediatePrimitives();
  m_blendModeOverride = mode;
}

void OpenGl20Renderer::setWorldDirectToScreen(bool direct) {
  m_worldDirect = direct;
}

OpenGl20Renderer::GlFrameBuffer::GlFrameBuffer(Json const& fbConfig) : config(fbConfig) {
  clear = config.getBool("clear", true);
  if (auto cc = config.optArray("clearColor")) {
    if (cc->size() == 4)
      clearColor = Vec4F((*cc)[0].toFloat(), (*cc)[1].toFloat(), (*cc)[2].toFloat(), (*cc)[3].toFloat());
  }

  String sizeModeStr = config.getString("sizeMode", "screen");
  if (sizeModeStr.equalsIgnoreCase("tileGrid"))
    sizeMode = SizeMode::TileGrid;
  else if (sizeModeStr.equalsIgnoreCase("fixed") || config.optArray("size"))
    sizeMode = SizeMode::Fixed;
  else
    sizeMode = SizeMode::Screen;

  explicitFormat = config.optString("format");
  configuredFormat = explicitFormat;
  attachmentConfigs = config.getArray("attachments", {});
  sizeDiv = max<unsigned>(1, config.getUInt("sizeDiv", 1));
  sizeMul = max<unsigned>(1, config.getUInt("sizeMul", 1));
  sizeMargin = config.getUInt("sizeMargin", 0);
  alpha = config.getBool("alpha", false) || (explicitFormat && explicitFormat->toUpper().beginsWith("RGBA"));
  if (auto hdrJson = config.opt("hdr")) {
    if (hdrJson->isType(Json::Type::Bool))
      hdr = hdrJson->toBool();
    else if (hdrJson->isType(Json::Type::String)) {
      String mode = hdrJson->toString();
      hdr = mode.equalsIgnoreCase("Enabled") || mode.equalsIgnoreCase("FromSetting") || mode.equalsIgnoreCase("true");
    }
  }

  Vec2U size = Vec2U(256, 256);
  if (auto oSize = config.optArray("size")) {
    overrideSize = jsonToVec2U(*oSize);
    size = *overrideSize;
  }
  currentSize = Vec2U(max<unsigned>(1, size[0]), max<unsigned>(1, size[1]));

  auto addressing = TextureAddressingNames.getLeft(config.getString("textureAddressing", "clamp"));
  auto filtering = TextureFilteringNames.getLeft(config.getString("textureFiltering", "nearest"));

  auto createAttachmentTex = [&](Maybe<String> const& fmtOverride) -> RefPtr<GlLoneTexture> {
    auto tex = make_ref<GlLoneTexture>();
    tex->textureFiltering = filtering;
    tex->textureAddressing = addressing;
    tex->textureSize = currentSize;
    glGenTextures(1, &tex->textureId);
    if (tex->textureId == 0)
      throw RendererException("Could not generate OpenGL texture for framebuffer");

    glBindTexture(GL_TEXTURE_2D, tex->glTextureId());
    GLenum internalFormat, format, type;
    parseGlTextureFormat(fmtOverride ? fmtOverride : explicitFormat, hdr, alpha, internalFormat, format, type);
    glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, currentSize[0], currentSize[1], 0, format, type, NULL);
    if (addressing == TextureAddressing::Clamp) {
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    } else {
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }
    if (filtering == TextureFiltering::Nearest) {
      glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
      glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    } else {
      glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }
    return tex;
  };

  texture = createAttachmentTex(attachmentConfigs.empty() ? Maybe<String>() : attachmentConfigs[0].optString("format"));

  glGenFramebuffers(1, &id);
  if (!id)
    throw RendererException("Failed to create OpenGL framebuffer");

  glBindFramebuffer(GL_FRAMEBUFFER, id);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture->glTextureId(), 0);

  if (attachmentConfigs.size() > 1) {
    List<GLenum> drawBuffers = {GL_COLOR_ATTACHMENT0};
    for (size_t i = 1; i < attachmentConfigs.size(); ++i) {
      auto extraTex = createAttachmentTex(attachmentConfigs[i].optString("format"));
      glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + (GLenum)i, GL_TEXTURE_2D, extraTex->glTextureId(), 0);
      extraAttachments.append(extraTex);
      drawBuffers.append(GL_COLOR_ATTACHMENT0 + (GLenum)i);
    }
    glDrawBuffers((GLsizei)drawBuffers.size(), drawBuffers.ptr());
  }

  auto framebufferStatus = glCheckFramebufferStatus(GL_FRAMEBUFFER);
  if (framebufferStatus != GL_FRAMEBUFFER_COMPLETE)
    throw RendererException("OpenGL framebuffer is not complete!");

  glClear(GL_COLOR_BUFFER_BIT);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

OpenGl20Renderer::GlFrameBuffer::~GlFrameBuffer() {
  if (id)
    glDeleteFramebuffers(1, &id);
  if (altId)
    glDeleteFramebuffers(1, &altId);
  extraAttachments.clear();
  altExtraAttachments.clear();
  texture.reset();
  altTexture.reset();
}

void OpenGl20Renderer::GlFrameBuffer::enableAlt() {
  if (hasAlt)
    return;

  auto addressing = TextureAddressingNames.getLeft(config.getString("textureAddressing", "clamp"));
  auto filtering = TextureFilteringNames.getLeft(config.getString("textureFiltering", "nearest"));

  auto createAttachmentTex = [&](Maybe<String> const& fmtOverride) -> RefPtr<GlLoneTexture> {
    auto tex = make_ref<GlLoneTexture>();
    tex->textureFiltering = filtering;
    tex->textureAddressing = addressing;
    tex->textureSize = currentSize;
    glGenTextures(1, &tex->textureId);
    if (tex->textureId == 0)
      throw RendererException("Could not generate alt OpenGL texture for framebuffer");

    glBindTexture(GL_TEXTURE_2D, tex->glTextureId());
    GLenum internalFormat, format, type;
    parseGlTextureFormat(fmtOverride ? fmtOverride : explicitFormat, hdr, alpha, internalFormat, format, type);
    glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, currentSize[0], currentSize[1], 0, format, type, NULL);
    if (addressing == TextureAddressing::Clamp) {
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    } else {
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }
    if (filtering == TextureFiltering::Nearest) {
      glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
      glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    } else {
      glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }
    return tex;
  };

  altTexture = createAttachmentTex(attachmentConfigs.empty() ? Maybe<String>() : attachmentConfigs[0].optString("format"));

  glGenFramebuffers(1, &altId);
  if (!altId)
    throw RendererException("Failed to create alt OpenGL framebuffer");

  glBindFramebuffer(GL_FRAMEBUFFER, altId);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, altTexture->glTextureId(), 0);

  if (attachmentConfigs.size() > 1) {
    List<GLenum> drawBuffers = {GL_COLOR_ATTACHMENT0};
    for (size_t i = 1; i < attachmentConfigs.size(); ++i) {
      auto extraTex = createAttachmentTex(attachmentConfigs[i].optString("format"));
      glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + (GLenum)i, GL_TEXTURE_2D, extraTex->glTextureId(), 0);
      altExtraAttachments.append(extraTex);
      drawBuffers.append(GL_COLOR_ATTACHMENT0 + (GLenum)i);
    }
    glDrawBuffers((GLsizei)drawBuffers.size(), drawBuffers.ptr());
  }

  auto framebufferStatus = glCheckFramebufferStatus(GL_FRAMEBUFFER);
  if (framebufferStatus != GL_FRAMEBUFFER_COMPLETE)
    throw RendererException("Alt OpenGL framebuffer is not complete!");

  glClear(GL_COLOR_BUFFER_BIT);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  hasAlt = true;
}

void OpenGl20Renderer::GlFrameBuffer::resize(Vec2U const& newSize) {
  Vec2U clamped(max<unsigned>(1, newSize[0]), max<unsigned>(1, newSize[1]));
  if (clamped == currentSize && texture && texture->textureSize == clamped)
    return;

  currentSize = clamped;

  reallocateTextures();

  GLint prevDrawFb = 0;
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDrawFb);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, id);
  glClear(GL_COLOR_BUFFER_BIT);
  if (hasAlt) {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, altId);
    glClear(GL_COLOR_BUFFER_BIT);
  }
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, prevDrawFb);
}

void OpenGl20Renderer::GlFrameBuffer::reallocateTextures() {
  auto reallocTex = [&](RefPtr<GlLoneTexture>& tex, Maybe<String> const& fmtOverride) {
    if (!tex)
      return;
    tex->textureSize = currentSize;
    GLenum internalFormat, format, type;
    parseGlTextureFormat(fmtOverride ? fmtOverride : explicitFormat, hdr, alpha, internalFormat, format, type);
    glBindTexture(GL_TEXTURE_2D, tex->glTextureId());
    glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, currentSize[0], currentSize[1], 0, format, type, NULL);
  };

  Maybe<String> firstFmt = attachmentConfigs.empty() ? Maybe<String>() : attachmentConfigs[0].optString("format");
  reallocTex(texture, firstFmt);
  for (size_t i = 0; i < extraAttachments.size(); ++i)
    reallocTex(extraAttachments[i], attachmentConfigs[i + 1].optString("format"));

  if (hasAlt) {
    reallocTex(altTexture, firstFmt);
    for (size_t i = 0; i < altExtraAttachments.size(); ++i)
      reallocTex(altExtraAttachments[i], attachmentConfigs[i + 1].optString("format"));
  }
}

// Only plain RGBA16F frame buffers that don't ask for HDR in their config can be reduced to RGBA8.
bool OpenGl20Renderer::GlFrameBuffer::canReducePrecision() const {
  return configuredFormat && configuredFormat->equalsIgnoreCase("RGBA16F") && attachmentConfigs.empty() && !config.contains("hdr");
}

void OpenGl20Renderer::GlFrameBuffer::setReducedPrecision(bool reduced) {
  reduced = reduced && canReducePrecision();
  if (reduced == reducedPrecision)
    return;
  reducedPrecision = reduced;
  explicitFormat = reduced ? Maybe<String>(String("RGBA8")) : configuredFormat;

  reallocateTextures();

  GLint prevDrawFb = 0;
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDrawFb);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, id);
  glClear(GL_COLOR_BUFFER_BIT);
  if (hasAlt) {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, altId);
    glClear(GL_COLOR_BUFFER_BIT);
  }
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, prevDrawFb);
}

GLuint OpenGl20Renderer::GlFrameBuffer::drawId() const {
  return (hasAlt && swapped) ? altId : id;
}

GLuint OpenGl20Renderer::GlFrameBuffer::readId(bool useAlt) const {
  if (!hasAlt)
    return id;
  return (swapped ^ useAlt) ? altId : id;
}

RefPtr<OpenGl20Renderer::GlLoneTexture> OpenGl20Renderer::GlFrameBuffer::resolveForSampling(bool useAlt, unsigned attachmentIdx) {
  bool pickAlt = hasAlt && (swapped ^ useAlt);
  if (attachmentIdx == 0)
    return pickAlt ? altTexture : texture;
  auto const& extras = pickAlt ? altExtraAttachments : extraAttachments;
  if (attachmentIdx - 1 < extras.size())
    return extras[attachmentIdx - 1];
  return pickAlt ? altTexture : texture;
}

void OpenGl20Renderer::GlFrameBuffer::swap() {
  if (hasAlt)
    swapped = !swapped;
}

Vec2U OpenGl20Renderer::targetFrameBufferSize(GlFrameBuffer const& fb) const {
  if (fb.sizeMode == GlFrameBuffer::SizeMode::Fixed && fb.overrideSize)
    return *fb.overrideSize;
  if (fb.sizeMode == GlFrameBuffer::SizeMode::TileGrid)
    return Vec2U(max<unsigned>(1, m_tileGridSize[0] * fb.sizeMul), max<unsigned>(1, m_tileGridSize[1] * fb.sizeMul));
  return Vec2U(max<unsigned>(1, m_screenSize[0] / fb.sizeDiv), max<unsigned>(1, m_screenSize[1] / fb.sizeDiv))
      + Vec2U::filled(2 * fb.sizeMargin);
}

void OpenGl20Renderer::updateFrameBufferSizes() {
  for (auto& pair : m_frameBuffers)
    pair.second->resize(targetFrameBufferSize(*pair.second));
}

void OpenGl20Renderer::loadConfig(Json const& config) {
  m_currentFrameBuffer.reset();
  m_frameBuffers.clear();
  m_textures.clear();

  for (auto& pair : config.getObject("frameBuffers", {})) {
    Logger::info("Creating framebuffer {}", pair.first);
    auto fb = make_ref<GlFrameBuffer>(pair.second);
    if (pair.second.getBool("double", false))
      fb->enableAlt();
    if (m_screenSize[0] > 0 && m_screenSize[1] > 0)
      fb->resize(targetFrameBufferSize(*fb));
    m_frameBuffers[pair.first] = fb;
  }

  for (auto& pair : config.getObject("textures", {})) {
    Logger::info("Creating texture {}", pair.first);
    auto const& texCfg = pair.second;
    auto addressing = TextureAddressingNames.getLeft(texCfg.getString("textureAddressing", "clamp"));
    auto filtering = TextureFilteringNames.getLeft(texCfg.getString("textureFiltering", "nearest"));
    m_textures[pair.first] = createGlTexture(Image(), addressing, filtering);
  }

  for (auto& effect : m_effects) {
    auto fbts = effect.second.config.optArray("frameBufferTextures");
    for (auto& texture : effect.second.textures) {
      bool fbTexture = false;
      if (fbts) {
        for (auto const& fbt : *fbts)
          fbTexture |= fbt.optString("texture") == texture.first;
      }
      if (!fbTexture) {
        if (auto tex = m_textures.ptr(texture.first))
          texture.second.textureValue = *tex;
      }
    }
  }
}

void OpenGl20Renderer::loadEffectConfig(String const& name, Json const& effectConfig, StringMap<String> const& shaders) {
  if (auto existing = m_effects.ptr(name)) {
    if (m_currentEffect == existing)
      m_currentEffect = nullptr;
    if (existing->program)
      glDeleteProgram(existing->program);
    m_effects.remove(name);
  }

  GLint status = 0;
  char logBuffer[2048];

  auto compileShader = [&](GLenum type, String const& shaderKey) -> GLuint {
    GLuint shader = glCreateShader(type);
    auto* source = shaders.ptr(shaderKey);
    if (!source)
      return 0;
    char const* sourcePtr = source->utf8Ptr();
    glShaderSource(shader, 1, &sourcePtr, NULL);
    glCompileShader(shader);

    glGetShaderiv(shader, GL_COMPILE_STATUS, &status);
    if (!status) {
      glGetShaderInfoLog(shader, sizeof(logBuffer), NULL, logBuffer);
      throw RendererException(strf("Failed to compile {} shader for effect '{}': {}\n", shaderKey, name, logBuffer));
    }

    return shader;
  };

  GLuint vertexShader = compileShader(GL_VERTEX_SHADER, "vertex");
  GLuint fragmentShader = compileShader(GL_FRAGMENT_SHADER, "fragment");

  GLuint program = glCreateProgram();

  if (vertexShader)
    glAttachShader(program, vertexShader);
  if (fragmentShader)
    glAttachShader(program, fragmentShader);
  glBindFragDataLocation(program, 0, "outColor");
  glBindFragDataLocation(program, 1, "outColor1");
  glBindFragDataLocation(program, 2, "outColor2");
  glBindFragDataLocation(program, 3, "outColor3");
  glLinkProgram(program);

  if (vertexShader)
    glDeleteShader(vertexShader);
  if (fragmentShader)
    glDeleteShader(fragmentShader);

  glGetProgramiv(program, GL_LINK_STATUS, &status);
  if (!status) {
    glGetProgramInfoLog(program, sizeof(logBuffer), NULL, logBuffer);
    glDeleteProgram(program);
    throw RendererException(strf("Failed to link program for effect '{}': {}\n", name, logBuffer));
  }

  glUseProgram(m_program = program);

  auto& effect = m_effects.emplace(name, Effect()).first->second;
  effect.name = name;
  effect.program = m_program;
  effect.config = effectConfig;
  effect.includeVBTextures = effectConfig.getBool("includeVBTextures", true);
  effect.blendMode = BlendModeNames.getLeft(effectConfig.getString("blendMode", "alpha"));
  m_currentEffect = &effect;
  setupGlUniforms(effect);

  for (auto const& p : effectConfig.getObject("effectParameters", {})) {
    EffectParameter effectParameter;

    effectParameter.parameterUniform = glGetUniformLocation(m_program, p.second.getString("uniform").utf8Ptr());
    if (effectParameter.parameterUniform == -1) {
      Logger::warn("OpenGL20 effect parameter '{}' in effect '{}' has no associated uniform, skipping", p.first, name);
    } else {
      String type = p.second.getString("type");
      if (type == "bool") {
        effectParameter.parameterType = RenderEffectParameter::typeIndexOf<bool>();
      } else if (type == "int") {
        effectParameter.parameterType = RenderEffectParameter::typeIndexOf<int>();
      } else if (type == "float") {
        effectParameter.parameterType = RenderEffectParameter::typeIndexOf<float>();
      } else if (type == "vec2") {
        effectParameter.parameterType = RenderEffectParameter::typeIndexOf<Vec2F>();
      } else if (type == "vec3") {
        effectParameter.parameterType = RenderEffectParameter::typeIndexOf<Vec3F>();
      } else if (type == "vec4") {
        effectParameter.parameterType = RenderEffectParameter::typeIndexOf<Vec4F>();
      } else {
        throw RendererException::format("Unrecognized effect parameter type '{}'", type);
      }

      effectParameter.scriptable = p.second.getBool("scriptable", false);
      effect.parameters[p.first] = effectParameter;

      if (Json def = p.second.get("default", {})) {
        if (type == "bool") {
          setEffectParameter(p.first, def.toBool());
        } else if (type == "int") {
          setEffectParameter(p.first, (int)def.toInt());
        } else if (type == "float") {
          setEffectParameter(p.first, def.toFloat());
        } else if (type == "vec2") {
          setEffectParameter(p.first, jsonToVec2F(def));
        } else if (type == "vec3") {
          setEffectParameter(p.first, jsonToVec3F(def));
        } else if (type == "vec4") {
          setEffectParameter(p.first, jsonToVec4F(def));
        }
      }
    }
  }

  unsigned parameterTextureUnit = effect.includeVBTextures ? MultiTextureCount : 0;
  auto fbts = effectConfig.optArray("frameBufferTextures");

  for (auto const& p : effectConfig.getObject("effectTextures", {})) {
    EffectTexture effectTexture;
    effectTexture.textureUniform = glGetUniformLocation(m_program, p.second.getString("textureUniform").utf8Ptr());
    if (effectTexture.textureUniform == -1) {
      Logger::warn("OpenGL20 effect texture '{}' in effect '{}' has no associated uniform, skipping", p.first, name);
    } else {
      effectTexture.textureUnit = parameterTextureUnit++;
      glUniform1i(effectTexture.textureUniform, effectTexture.textureUnit);

      effectTexture.textureAddressing = TextureAddressingNames.getLeft(p.second.getString("textureAddressing", "clamp"));
      effectTexture.textureFiltering = TextureFilteringNames.getLeft(p.second.getString("textureFiltering", "nearest"));
      if (auto tsu = p.second.optString("textureSizeUniform")) {
        effectTexture.textureSizeUniform = glGetUniformLocation(m_program, tsu->utf8Ptr());
        if (effectTexture.textureSizeUniform == -1)
          Logger::warn("OpenGL20 effect texture '{}' in effect '{}' has textureSizeUniform '{}' with no associated uniform", p.first, name, *tsu);
      }

      bool fbTexture = false;
      if (fbts) {
        for (auto const& fbt : *fbts)
          fbTexture |= fbt.optString("texture") == p.first;
      }
      if (!fbTexture) {
        if (auto sharedTex = m_textures.ptr(p.first))
          effectTexture.textureValue = *sharedTex;
      }

      effect.textures[p.first] = effectTexture;
    }
  }

  if (auto outFrameBufferId = effect.config.optString("frameBuffer")) {
    String resolvedOut = (*outFrameBufferId == "main" && !m_frameBuffers.contains("main") && m_frameBuffers.contains("world"))
                             ? String("world")
                             : *outFrameBufferId;
    if (auto blitFrameBufferId = effect.config.optString("blitFrameBuffer")) {
      String resolvedBlit = (*blitFrameBufferId == "main" && !m_frameBuffers.contains("main") && m_frameBuffers.contains("world"))
                                ? String("world")
                                : *blitFrameBufferId;
      if (resolvedOut == resolvedBlit)
        effect.doubleBuffered = true;
    }
    if (!effect.doubleBuffered && fbts) {
      for (auto const& fbt : *fbts) {
        if (auto inFrameBufferId = fbt.optString("framebuffer")) {
          String resolvedIn = (*inFrameBufferId == "main" && !m_frameBuffers.contains("main") && m_frameBuffers.contains("world"))
                                  ? String("world")
                                  : *inFrameBufferId;
          if (resolvedOut == resolvedIn) {
            effect.doubleBuffered = true;
            break;
          }
        }
      }
    }
  }

  if (DebugEnabled)
    logGlErrorSummary("OpenGL errors setting effect config");
}

void OpenGl20Renderer::setEffectParameter(String const& parameterName, RenderEffectParameter const& value) {
  if (!m_currentEffect)
    return;
  auto ptr = m_currentEffect->parameters.ptr(parameterName);
  if (!ptr || (ptr->parameterValue && *ptr->parameterValue == value))
    return;

  if (ptr->parameterType != value.typeIndex())
    throw RendererException::format("OpenGL20Renderer::setEffectParameter '{}' parameter type mismatch", parameterName);

  flushImmediatePrimitives();
  uploadUniformValue(ptr->parameterUniform, value);
  ptr->parameterValue = value;
}

void OpenGl20Renderer::setEffectScriptableParameter(String const& effectName, String const& parameterName, RenderEffectParameter const& value) {
  auto effect = m_effects.ptr(effectName);
  if (!effect)
    return;
  auto ptr = effect->parameters.ptr(parameterName);
  if (!ptr || !ptr->scriptable)
    return;
  if (ptr->parameterValue && *ptr->parameterValue == value)
    return;
  if (ptr->parameterType != value.typeIndex())
    throw RendererException::format("OpenGL20Renderer::setEffectScriptableParameter '{}.{}' parameter type mismatch", effectName, parameterName);

  flushImmediatePrimitives();
  GLuint prevProgram = m_program;
  if (prevProgram != effect->program)
    glUseProgram(effect->program);
  uploadUniformValue(ptr->parameterUniform, value);
  ptr->parameterValue = value;
  if (prevProgram != effect->program)
    glUseProgram(prevProgram);
}

Maybe<RenderEffectParameter> OpenGl20Renderer::getEffectScriptableParameter(String const& effectName, String const& parameterName) {
  if (auto effect = m_effects.ptr(effectName)) {
    if (auto ptr = effect->parameters.ptr(parameterName)) {
      if (ptr->scriptable)
        return ptr->parameterValue;
    }
  }
  return {};
}

Maybe<VariantTypeIndex> OpenGl20Renderer::getEffectScriptableParameterType(String const& effectName, String const& parameterName) {
  if (auto effect = m_effects.ptr(effectName)) {
    if (auto ptr = effect->parameters.ptr(parameterName)) {
      if (ptr->scriptable)
        return ptr->parameterType;
    }
  }
  return {};
}

void OpenGl20Renderer::setGlobalEffectParameter(String const& parameterName, RenderEffectParameter const& value) {
  auto existing = m_globalParameters.ptr(parameterName);
  if (existing && *existing == value)
    return;
  m_globalParameters[parameterName] = value;

  if (m_currentEffect) {
    GLint loc = m_currentEffect->getUniform(parameterName);
    if (loc != -1) {
      flushImmediatePrimitives();
      uploadUniformValue(loc, value);
    }
  }
}

Maybe<RenderEffectParameter> OpenGl20Renderer::getGlobalEffectParameter(String const& parameterName) const {
  if (auto ptr = m_globalParameters.ptr(parameterName))
    return *ptr;
  return {};
}

void OpenGl20Renderer::setEffectTexture(String const& textureName, Image const& image) {
  if (!m_currentEffect)
    return;
  auto ptr = m_currentEffect->textures.ptr(textureName);
  if (!ptr)
    return;

  flushImmediatePrimitives();

  if (!ptr->textureValue || ptr->textureValue->textureId == 0) {
    ptr->textureValue = createGlTexture(image, ptr->textureAddressing, ptr->textureFiltering);
    ptr->uploadedImage = image;
  } else if (!sameImageData(ptr->uploadedImage, image)) {
    glBindTexture(GL_TEXTURE_2D, ptr->textureValue->textureId);
    ptr->textureValue->textureSize = image.size();
    if (!image.empty())
      uploadTextureImage(image.pixelFormat(), image.size(), image.data());
    ptr->uploadedImage = image;
  }

  if (ptr->textureSizeUniform != -1) {
    auto textureSize = ptr->textureValue->glTextureSize();
    glUniform2f(ptr->textureSizeUniform, textureSize[0], textureSize[1]);
  }
}

void OpenGl20Renderer::setTexture(String const& textureName, Image const& image) {
  auto ptr = m_textures.ptr(textureName);
  if (!ptr) {
    auto tex = createGlTexture(image, TextureAddressing::Clamp, TextureFiltering::Nearest);
    m_textures[textureName] = tex;
    ptr = m_textures.ptr(textureName);
    m_uploadedImages[textureName] = image;
  } else {
    flushImmediatePrimitives();
    auto& uploaded = m_uploadedImages[textureName];
    if (!sameImageData(uploaded, image)) {
      glBindTexture(GL_TEXTURE_2D, (*ptr)->textureId);
      (*ptr)->textureSize = image.size();
      if (!image.empty())
        uploadTextureImage(image.pixelFormat(), image.size(), image.data());
      uploaded = image;
    }
  }

  if (m_currentEffect) {
    if (auto et = m_currentEffect->textures.ptr(textureName)) {
      et->textureValue = *ptr;
      if (et->textureSizeUniform != -1 && et->textureValue) {
        auto textureSize = et->textureValue->glTextureSize();
        glUniform2f(et->textureSizeUniform, textureSize[0], textureSize[1]);
      }
    }
  }
}

void OpenGl20Renderer::setTileGridSize(Vec2U tileGridSize) {
  Vec2U clamped(max<unsigned>(1, tileGridSize[0]), max<unsigned>(1, tileGridSize[1]));
  if (clamped == m_tileGridSize)
    return;
  m_tileGridSize = clamped;
  for (auto& pair : m_frameBuffers) {
    if (pair.second->sizeMode == GlFrameBuffer::SizeMode::TileGrid)
      pair.second->resize(targetFrameBufferSize(*pair.second));
  }
}

void OpenGl20Renderer::setFrameBufferHdr(String const& frameBufferId, bool hdr) {
  if (auto ptr = m_frameBuffers.ptr(frameBufferId))
    (*ptr)->setReducedPrecision(!hdr);
}

Vec2U OpenGl20Renderer::currentFrameBufferSize() const {
  return m_currentFrameBuffer ? m_currentFrameBuffer->currentSize : m_screenSize;
}

String OpenGl20Renderer::currentEffectName() const {
  return m_currentEffect ? m_currentEffect->name : String();
}

bool OpenGl20Renderer::switchEffectConfig(String const& name) {
  flushImmediatePrimitives();
  auto find = m_effects.find(name);
  if (find == m_effects.end())
    return false;

  Effect& effect = find->second;
  if (m_currentEffect == &effect && !effect.doubleBuffered)
    return true;

  auto outFrameBufferId = effect.config.optString("frameBuffer");
  String resolvedOutFb;
  if (outFrameBufferId) {
    resolvedOutFb = (*outFrameBufferId == "main" && !m_frameBuffers.contains("main") && m_frameBuffers.contains("world"))
                        ? String("world")
                        : *outFrameBufferId;
    auto outBuf = getGlFrameBuffer(resolvedOutFb);
    if (m_worldDirect && resolvedOutFb == "world") {
      // Draw the world straight to the screen. Mark the world buffer as already shown so the
      // interface effect does not copy it back over the frame.
      outBuf->blitted = true;
      m_currentFrameBuffer.reset();
      glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
      glViewport(0, 0, m_screenSize[0], m_screenSize[1]);
    } else {
      if (effect.doubleBuffered) {
        if (!outBuf->hasAlt)
          outBuf->enableAlt();
        outBuf->altUsed = true;
      }
      switchGlFrameBuffer(outBuf, effect.doubleBuffered);
    }
  } else {
    m_currentFrameBuffer.reset();
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glViewport(0, 0, m_screenSize[0], m_screenSize[1]);
  }

  applyBlendMode(effect.blendMode);
  m_blendModeOverride = {};

  glUseProgram(m_program = effect.program);
  setupGlUniforms(effect);
  m_currentEffect = &effect;

  if (auto fbts = effect.config.optArray("frameBufferTextures")) {
    for (auto const& fbt : *fbts) {
      if (auto frameBufferId = fbt.optString("framebuffer")) {
        String resolvedInFb = (*frameBufferId == "main" && !m_frameBuffers.contains("main") && m_frameBuffers.contains("world"))
                                  ? String("world")
                                  : *frameBufferId;
        auto texName = fbt.getString("texture");
        if (auto ptr = effect.textures.ptr(texName)) {
          bool useAlt = effect.doubleBuffered && !resolvedOutFb.empty() && (resolvedInFb == resolvedOutFb);
          unsigned attachmentIdx = fbt.getUInt("attachment", 0);
          auto buf = getGlFrameBuffer(resolvedInFb);
          ptr->textureValue = buf->resolveForSampling(useAlt, attachmentIdx);
          if (ptr->textureSizeUniform != -1 && ptr->textureValue) {
            auto textureSize = ptr->textureValue->glTextureSize();
            glUniform2f(ptr->textureSizeUniform, textureSize[0], textureSize[1]);
          }
        }
      }
    }
  }

  // Update texture values and size uniforms for shared non-FBO textures too
  for (auto& p : effect.textures) {
    if (!p.second.textureValue) {
      if (auto shared = m_textures.ptr(p.first))
        p.second.textureValue = *shared;
    }
    if (p.second.textureSizeUniform != -1 && p.second.textureValue) {
      auto textureSize = p.second.textureValue->glTextureSize();
      glUniform2f(p.second.textureSizeUniform, textureSize[0], textureSize[1]);
    }
  }

  if (auto blitFrameBufferId = effect.config.optString("blitFrameBuffer"))
    blitGlFrameBuffer(getGlFrameBuffer(*blitFrameBufferId), effect.doubleBuffered);

  return true;
}

bool OpenGl20Renderer::copyEffectState(String const& fromName, String const& toName) {
  Effect* from = m_effects.ptr(fromName);
  Effect* to = m_effects.ptr(toName);
  if (!from || !to)
    return false;

  flushImmediatePrimitives();
  GLuint prevProgram = m_program;
  if (prevProgram != to->program)
    glUseProgram(to->program);

  for (auto& p : to->parameters) {
    auto src = from->parameters.ptr(p.first);
    if (!src || !src->parameterValue || src->parameterType != p.second.parameterType)
      continue;
    uploadUniformValue(p.second.parameterUniform, *src->parameterValue);
    p.second.parameterValue = src->parameterValue;
  }
  for (auto& t : to->textures) {
    auto src = from->textures.ptr(t.first);
    if (!src || !src->textureValue)
      continue;
    t.second.textureValue = src->textureValue;
    if (t.second.textureSizeUniform != -1)
      glUniform2f(t.second.textureSizeUniform, src->textureValue->textureSize[0], src->textureValue->textureSize[1]);
  }

  if (prevProgram != to->program)
    glUseProgram(prevProgram);
  return true;
}

bool OpenGl20Renderer::clearFrameBuffer(String const& id) {
  auto ptr = m_frameBuffers.ptr(id);
  if (!ptr || !*ptr)
    return false;
  RefPtr<GlFrameBuffer> frameBuffer = *ptr;
  flushImmediatePrimitives();
  bool scissor = (bool)m_scissorRect;
  if (scissor)
    glDisable(GL_SCISSOR_TEST);
  GLint prevDraw = 0;
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDraw);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, frameBuffer->drawId());
  if (frameBuffer->clearColor)
    glClearColor((*frameBuffer->clearColor)[0], (*frameBuffer->clearColor)[1], (*frameBuffer->clearColor)[2], (*frameBuffer->clearColor)[3]);
  glClear(GL_COLOR_BUFFER_BIT);
  if (frameBuffer->clearColor)
    glClearColor(0.0, 0.0, 0.0, 1.0);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, prevDraw);
  if (scissor)
    glEnable(GL_SCISSOR_TEST);
  frameBuffer->needsClear = false;
  return true;
}

void OpenGl20Renderer::setScissorRect(Maybe<RectI> const& scissorRect) {
  if (scissorRect == m_scissorRect)
    return;

  flushImmediatePrimitives();

  m_scissorRect = scissorRect;
  if (m_scissorRect) {
    glEnable(GL_SCISSOR_TEST);
    glScissor(m_scissorRect->xMin(), m_scissorRect->yMin(), m_scissorRect->width(), m_scissorRect->height());
  } else {
    glDisable(GL_SCISSOR_TEST);
  }
}

TexturePtr OpenGl20Renderer::createTexture(Image const& texture, TextureAddressing addressing, TextureFiltering filtering) {
  return createGlTexture(texture, addressing, filtering);
}

void OpenGl20Renderer::setSizeLimitEnabled(bool enabled) {
  m_limitTextureGroupSize = enabled;
}

void OpenGl20Renderer::setMultiTexturingEnabled(bool enabled) {
  m_useMultiTexturing = enabled;
  // The immediate buffer is created before this is ever called, so it has to follow the setting too.
  if (m_immediateRenderBuffer)
    m_immediateRenderBuffer->useMultiTexturing = enabled;
}

TextureGroupPtr OpenGl20Renderer::createTextureGroup(TextureGroupSize textureSize, TextureFiltering filtering) {
  int maxTextureSize;
  glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTextureSize);

  // Large texture sizes are not always supported
  if (textureSize == TextureGroupSize::Large && (m_limitTextureGroupSize || maxTextureSize < 4096))
    textureSize = TextureGroupSize::Medium;

  unsigned atlasNumCells;
  if (textureSize == TextureGroupSize::Large)
    atlasNumCells = 256;
  else if (textureSize == TextureGroupSize::Medium)
    atlasNumCells = 128;
  else // TextureGroupSize::Small
    atlasNumCells = 64;

  Logger::info("detected supported OpenGL texture size {}, using atlasNumCells {}", maxTextureSize, atlasNumCells);

  auto glTextureGroup = make_shared<GlTextureGroup>(atlasNumCells);
  glTextureGroup->textureAtlasSet.textureFiltering = filtering;
  m_liveTextureGroups.append(glTextureGroup);
  return glTextureGroup;
}

RenderBufferPtr OpenGl20Renderer::createRenderBuffer() {
  return createGlRenderBuffer();
}

List<RenderPrimitive>& OpenGl20Renderer::immediatePrimitives() {
  return m_immediatePrimitives;
}

void OpenGl20Renderer::render(RenderPrimitive primitive) {
  m_immediatePrimitives.append(std::move(primitive));
}

void OpenGl20Renderer::renderBuffer(RenderBufferPtr const& renderBuffer, Mat3F const& transformation, bool replace) {
  flushImmediatePrimitives();
  renderGlBuffer(*convert<GlRenderBuffer>(renderBuffer.get()), transformation, replace);
}

void OpenGl20Renderer::flush() {
  flushImmediatePrimitives();
}

void OpenGl20Renderer::setScreenSize(Vec2U screenSize) {
  m_screenSize = screenSize;
  updateFrameBufferSizes();
  Vec2U activeSize = currentFrameBufferSize();
  glViewport(0, 0, activeSize[0], activeSize[1]);
  if (m_screenSizeUniform != -1)
    glUniform2f(m_screenSizeUniform, (float)activeSize[0], (float)activeSize[1]);
  if (m_renderTargetSizeUniform != -1)
    glUniform2f(m_renderTargetSizeUniform, (float)activeSize[0], (float)activeSize[1]);
  if (m_fullScreenSizeUniform != -1)
    glUniform2f(m_fullScreenSizeUniform, (float)m_screenSize[0], (float)m_screenSize[1]);
}

void OpenGl20Renderer::ensureGlFrameBufferCleared(GlFrameBuffer& frameBuffer) {
  if (!frameBuffer.needsClear)
    return;
  frameBuffer.needsClear = false;

  bool scissor = (bool)m_scissorRect;
  if (scissor)
    glDisable(GL_SCISSOR_TEST);

  if (frameBuffer.clearColor)
    glClearColor((*frameBuffer.clearColor)[0], (*frameBuffer.clearColor)[1], (*frameBuffer.clearColor)[2], (*frameBuffer.clearColor)[3]);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, frameBuffer.drawId());
  glClear(GL_COLOR_BUFFER_BIT);
  if (frameBuffer.hasAlt && frameBuffer.altUsed) {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, frameBuffer.readId(true));
    glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, frameBuffer.drawId());
  }
  if (frameBuffer.clearColor)
    glClearColor(0.0, 0.0, 0.0, 1.0);

  if (scissor)
    glEnable(GL_SCISSOR_TEST);
}

void OpenGl20Renderer::clearDefaultFramebuffer() {
  if (!m_defaultNeedsClear)
    return;
  m_defaultNeedsClear = false;

  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
  bool scissor = (bool)m_scissorRect;
  if (scissor)
    glDisable(GL_SCISSOR_TEST);
  glClear(GL_COLOR_BUFFER_BIT);
  if (scissor)
    glEnable(GL_SCISSOR_TEST);
}

void OpenGl20Renderer::startFrame() {
  if (m_scissorRect)
    glDisable(GL_SCISSOR_TEST);

  // Frame buffers are cleared the first time they are used in a frame, so buffers that are not
  // used (and the screen when a full-screen blit overwrites it) are not cleared at all.
  for (auto& frameBuffer : m_frameBuffers) {
    frameBuffer.second->needsClear = frameBuffer.second->clear;
    frameBuffer.second->blitted = false;
  }
  m_defaultNeedsClear = true;

  glBindFramebuffer(GL_FRAMEBUFFER, 0);

  if (m_currentFrameBuffer) {
    ensureGlFrameBufferCleared(*m_currentFrameBuffer);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_currentFrameBuffer->drawId());
    glViewport(0, 0, m_currentFrameBuffer->currentSize[0], m_currentFrameBuffer->currentSize[1]);
  } else {
    glViewport(0, 0, m_screenSize[0], m_screenSize[1]);
  }

  if (m_scissorRect)
    glEnable(GL_SCISSOR_TEST);

}

void OpenGl20Renderer::finishFrame() {
  flushImmediatePrimitives();
  // Make sure that the immediate render buffer doesn't needlessly lock texutres
  // from being compressed.
  List<RenderPrimitive> empty;
  m_immediateRenderBuffer->set(empty);

  filter(m_liveTextureGroups, [](auto const& p) {
    unsigned const CompressionsPerFrame = 1;

    if (!p.unique() || p->textureAtlasSet.totalTextures() > 0) {
      p->textureAtlasSet.compressionPass(CompressionsPerFrame);
      return true;
    }

    return false;
  });

  // Blit if another shader hasn't
  glBindFramebuffer(GL_FRAMEBUFFER, 0);

  if (DebugEnabled)
    logGlErrorSummary("OpenGL errors this frame");
}

OpenGl20Renderer::GlTextureAtlasSet::GlTextureAtlasSet(unsigned atlasNumCells)
    : TextureAtlasSet(16, atlasNumCells) {}

GLuint OpenGl20Renderer::GlTextureAtlasSet::createAtlasTexture(Vec2U const& size, PixelFormat pixelFormat) {
  GLuint glTextureId;
  glGenTextures(1, &glTextureId);
  if (glTextureId == 0)
    throw RendererException("Could not generate texture in OpenGL20Renderer::TextureGroup::createAtlasTexture()");

  glBindTexture(GL_TEXTURE_2D, glTextureId);

  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

  if (textureFiltering == TextureFiltering::Nearest) {
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  } else {
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  }

  uploadTextureImage(pixelFormat, size, nullptr);
  return glTextureId;
}

void OpenGl20Renderer::GlTextureAtlasSet::destroyAtlasTexture(GLuint const& glTexture) {
  glDeleteTextures(1, &glTexture);
}

void OpenGl20Renderer::GlTextureAtlasSet::copyAtlasPixels(
    GLuint const& glTexture, Vec2U const& bottomLeft, Image const& image) {
  glBindTexture(GL_TEXTURE_2D, glTexture);

  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  GLenum format;
  auto pixelFormat = image.pixelFormat();
  if (pixelFormat == PixelFormat::RGB24)
    format = GL_RGB;
  else if (pixelFormat == PixelFormat::RGBA32)
    format = GL_RGBA;
  else if (pixelFormat == PixelFormat::BGR24)
    format = GL_BGR;
  else if (pixelFormat == PixelFormat::BGRA32)
    format = GL_BGRA;
  else
    throw RendererException("Unsupported texture format in OpenGL20Renderer::TextureGroup::copyAtlasPixels");

  glTexSubImage2D(GL_TEXTURE_2D, 0, bottomLeft[0], bottomLeft[1], image.width(), image.height(), format, GL_UNSIGNED_BYTE, image.data());
}

OpenGl20Renderer::GlTextureGroup::GlTextureGroup(unsigned atlasNumCells)
    : textureAtlasSet(atlasNumCells) {}

OpenGl20Renderer::GlTextureGroup::~GlTextureGroup() {
  textureAtlasSet.reset();
}

TextureFiltering OpenGl20Renderer::GlTextureGroup::filtering() const {
  return textureAtlasSet.textureFiltering;
}

TexturePtr OpenGl20Renderer::GlTextureGroup::create(Image const& texture) {
  // If the image is empty, is large, or would not fit in the texture atlas with border
  // pixels, just create a regular texture. Large images (cinematic frames, big parallax layers)
  // skip the border copy into the shared atlas and the multi-megabyte atlas allocations.
  constexpr unsigned MaxAtlasImageSize = 256;
  Vec2U atlasTextureSize = textureAtlasSet.atlasTextureSize();
  if (texture.empty() || texture.width() > MaxAtlasImageSize || texture.height() > MaxAtlasImageSize
      || texture.width() + 2 > atlasTextureSize[0] || texture.height() + 2 > atlasTextureSize[1])
    return createGlTexture(texture, TextureAddressing::Clamp, textureAtlasSet.textureFiltering);

  auto glGroupedTexture = make_ref<GlGroupedTexture>();
  glGroupedTexture->parentGroup = shared_from_this();
  glGroupedTexture->parentAtlasTexture = textureAtlasSet.addTexture(texture);

  return glGroupedTexture;
}

OpenGl20Renderer::GlGroupedTexture::~GlGroupedTexture() {
  if (parentAtlasTexture)
    parentGroup->textureAtlasSet.freeTexture(parentAtlasTexture);
}

Vec2U OpenGl20Renderer::GlGroupedTexture::size() const {
  return parentAtlasTexture->imageSize();
}

TextureFiltering OpenGl20Renderer::GlGroupedTexture::filtering() const {
  return parentGroup->filtering();
}

TextureAddressing OpenGl20Renderer::GlGroupedTexture::addressing() const {
  return TextureAddressing::Clamp;
}

GLuint OpenGl20Renderer::GlGroupedTexture::glTextureId() const {
  return parentAtlasTexture->atlasTexture();
}

Vec2U OpenGl20Renderer::GlGroupedTexture::glTextureSize() const {
  return parentGroup->textureAtlasSet.atlasTextureSize();
}

Vec2U OpenGl20Renderer::GlGroupedTexture::glTextureCoordinateOffset() const {
  return parentAtlasTexture->atlasTextureCoordinates().min();
}

void OpenGl20Renderer::GlGroupedTexture::incrementBufferUseCount() {
  if (bufferUseCount == 0)
    parentAtlasTexture->setLocked(true);
  ++bufferUseCount;
}

void OpenGl20Renderer::GlGroupedTexture::decrementBufferUseCount() {
  starAssert(bufferUseCount != 0);
  if (bufferUseCount == 1)
    parentAtlasTexture->setLocked(false);
  --bufferUseCount;
}

OpenGl20Renderer::GlLoneTexture::~GlLoneTexture() {
  if (textureId != 0)
    glDeleteTextures(1, &textureId);
}

Vec2U OpenGl20Renderer::GlLoneTexture::size() const {
  return textureSize;
}

TextureFiltering OpenGl20Renderer::GlLoneTexture::filtering() const {
  return textureFiltering;
}

TextureAddressing OpenGl20Renderer::GlLoneTexture::addressing() const {
  return textureAddressing;
}

GLuint OpenGl20Renderer::GlLoneTexture::glTextureId() const {
  return textureId;
}

Vec2U OpenGl20Renderer::GlLoneTexture::glTextureSize() const {
  return textureSize;
}

Vec2U OpenGl20Renderer::GlLoneTexture::glTextureCoordinateOffset() const {
  return Vec2U();
}

OpenGl20Renderer::GlRenderBuffer::~GlRenderBuffer() {
  for (auto const& texture : usedTextures) {
    if (auto gt = as<GlGroupedTexture>(texture.get()))
      gt->decrementBufferUseCount();
  }
  for (auto const& vb : vertexBuffers)
    glDeleteBuffers(1, &vb.vertexBuffer);
}

void OpenGl20Renderer::GlRenderBuffer::set(List<RenderPrimitive>& primitives) {
  for (auto const& texture : usedTextures) {
    if (auto gt = as<GlGroupedTexture>(texture.get()))
      gt->decrementBufferUseCount();
  }
  usedTextures.clear();

  auto oldVertexBuffers = take(vertexBuffers);

  List<GLuint> currentTextures;
  List<Vec2U> currentTextureSizes;
  size_t currentVertexCount = 0;

  auto finishCurrentBuffer = [&]() {
    if (currentVertexCount > 0) {
      GlVertexBuffer vb;
      for (size_t i = 0; i < currentTextures.size(); ++i) {
        vb.textures.append(GlVertexBufferTexture{currentTextures[i], currentTextureSizes[i]});
      }
      vb.vertexCount = currentVertexCount;
      if (!oldVertexBuffers.empty()) {
        auto oldVb = oldVertexBuffers.takeLast();
        vb.vertexBuffer = oldVb.vertexBuffer;
        glBindBuffer(GL_ARRAY_BUFFER, vb.vertexBuffer);
        if (oldVb.vertexCount >= vb.vertexCount)
          glBufferSubData(GL_ARRAY_BUFFER, 0, accumulationBuffer.size(), accumulationBuffer.ptr());
        else
          glBufferData(GL_ARRAY_BUFFER, accumulationBuffer.size(), accumulationBuffer.ptr(), GL_STREAM_DRAW);
      } else {
        glGenBuffers(1, &vb.vertexBuffer);
        glBindBuffer(GL_ARRAY_BUFFER, vb.vertexBuffer);
        glBufferData(GL_ARRAY_BUFFER, accumulationBuffer.size(), accumulationBuffer.ptr(), GL_STREAM_DRAW);
      }

      vertexBuffers.emplace_back(std::move(vb));

      currentTextures.clear();
      currentTextureSizes.clear();
      accumulationBuffer.clear();
      currentVertexCount = 0;
    }
  };

  auto textureCount = useMultiTexturing ? MultiTextureCount : 1;
  auto addCurrentTexture = [&](TexturePtr texture) -> pair<uint8_t, Vec2F> {
    if (!texture)
      texture = whiteTexture;

    auto glTexture = as<GlTexture>(texture.get());
    GLuint glTextureId = glTexture->glTextureId();

    auto textureIndex = currentTextures.indexOf(glTextureId);
    if (textureIndex == NPos) {
      if (currentTextures.size() >= textureCount)
        finishCurrentBuffer();

      textureIndex = currentTextures.size();
      currentTextures.append(glTextureId);
      currentTextureSizes.append(glTexture->glTextureSize());
    }

    if (auto gt = as<GlGroupedTexture>(texture.get()))
      gt->incrementBufferUseCount();
    usedTextures.add(std::move(texture));

    return {float(textureIndex), Vec2F(glTexture->glTextureCoordinateOffset())};
  };

  auto appendBufferVertex = [&](RenderVertex const& v, float textureIndex, Vec2F textureCoordinateOffset) {
    GlRenderVertex glv{
        v.screenCoordinate,
        v.textureCoordinate + textureCoordinateOffset,
        textureIndex,
        v.color,
        v.param1};
    accumulationBuffer.append((char const*)&glv, sizeof(GlRenderVertex));
    ++currentVertexCount;
  };

  float textureIndex = 0.0f;
  Vec2F textureOffset = {};
  Texture* lastTexture = nullptr;
  for (auto& primitive : primitives) {
    if (auto tri = primitive.ptr<RenderTriangle>()) {
      tie(textureIndex, textureOffset) = addCurrentTexture(std::move(tri->texture));

      appendBufferVertex(tri->a, textureIndex, textureOffset);
      appendBufferVertex(tri->b, textureIndex, textureOffset);
      appendBufferVertex(tri->c, textureIndex, textureOffset);

    } else if (auto quad = primitive.ptr<RenderQuad>()) {
      tie(textureIndex, textureOffset) = addCurrentTexture(std::move(quad->texture));

      appendBufferVertex(quad->a, textureIndex, textureOffset);
      appendBufferVertex(quad->b, textureIndex, textureOffset);
      appendBufferVertex(quad->c, textureIndex, textureOffset);

      appendBufferVertex(quad->a, textureIndex, textureOffset);
      appendBufferVertex(quad->c, textureIndex, textureOffset);
      appendBufferVertex(quad->d, textureIndex, textureOffset);

    } else if (auto poly = primitive.ptr<RenderPoly>()) {
      if (poly->vertexes.size() > 2) {
        tie(textureIndex, textureOffset) = addCurrentTexture(std::move(poly->texture));

        for (size_t i = 1; i < poly->vertexes.size() - 1; ++i) {
          appendBufferVertex(poly->vertexes[0], textureIndex, textureOffset);
          appendBufferVertex(poly->vertexes[i], textureIndex, textureOffset);
          appendBufferVertex(poly->vertexes[i + 1], textureIndex, textureOffset);
        }
      }
    }
  }

  vertexBuffers.reserve(primitives.size() * 6);
  finishCurrentBuffer();

  for (auto const& vb : oldVertexBuffers)
    glDeleteBuffers(1, &vb.vertexBuffer);
}

bool OpenGl20Renderer::logGlErrorSummary(String prefix) {
  if (GLenum error = glGetError()) {
    Logger::error("{}: ", prefix);
    do {
      if (error == GL_INVALID_ENUM) {
        Logger::error("GL_INVALID_ENUM");
      } else if (error == GL_INVALID_VALUE) {
        Logger::error("GL_INVALID_VALUE");
      } else if (error == GL_INVALID_OPERATION) {
        Logger::error("GL_INVALID_OPERATION");
      } else if (error == GL_INVALID_FRAMEBUFFER_OPERATION) {
        Logger::error("GL_INVALID_FRAMEBUFFER_OPERATION");
      } else if (error == GL_OUT_OF_MEMORY) {
        Logger::error("GL_OUT_OF_MEMORY");
      } else if (error == GL_STACK_UNDERFLOW) {
        Logger::error("GL_STACK_UNDERFLOW");
      } else if (error == GL_STACK_OVERFLOW) {
        Logger::error("GL_STACK_OVERFLOW");
      } else {
        Logger::error("<UNRECOGNIZED GL ERROR>");
      }
    } while (error = glGetError());
    return true;
  }
  return false;
}

bool OpenGl20Renderer::sameImageData(Image const& a, Image const& b) {
  if (a.empty() != b.empty() || a.size() != b.size() || a.pixelFormat() != b.pixelFormat())
    return false;
  if (a.empty())
    return true;
  size_t bytes = (size_t)a.width() * (size_t)a.height() * (size_t)a.bytesPerPixel();
  return std::memcmp(a.data(), b.data(), bytes) == 0;
}

void OpenGl20Renderer::uploadTextureImage(PixelFormat pixelFormat, Vec2U size, uint8_t const* data) {
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

  GLenum internalFormat;
  GLenum format;
  GLenum type = GL_UNSIGNED_BYTE;
  if (pixelFormat == PixelFormat::RGB24) {
    internalFormat = GL_RGB8;
    format = GL_RGB;
  } else if (pixelFormat == PixelFormat::RGBA32) {
    internalFormat = GL_RGBA8;
    format = GL_RGBA;
  } else if (pixelFormat == PixelFormat::BGR24) {
    internalFormat = GL_RGB8;
    format = GL_BGR;
  } else if (pixelFormat == PixelFormat::BGRA32) {
    internalFormat = GL_RGBA8;
    format = GL_BGRA;
  } else if (pixelFormat == PixelFormat::RGB_F) {
    internalFormat = GL_RGB32F;
    format = GL_RGB;
    type = GL_FLOAT;
  } else if (pixelFormat == PixelFormat::RGBA_F) {
    internalFormat = GL_RGBA32F;
    format = GL_RGBA;
    type = GL_FLOAT;
  } else if (pixelFormat == PixelFormat::BGR_F) {
    internalFormat = GL_RGB32F;
    format = GL_BGR;
    type = GL_FLOAT;
  } else if (pixelFormat == PixelFormat::BGRA_F) {
    internalFormat = GL_RGBA32F;
    format = GL_BGRA;
    type = GL_FLOAT;
  } else {
    throw RendererException("Unsupported texture format in OpenGL20Renderer::uploadTextureImage");
  }

  glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, size[0], size[1], 0, format, type, data);
}

void OpenGl20Renderer::flushImmediatePrimitives() {
  if (m_immediatePrimitives.empty())
    return;

  m_immediateRenderBuffer->set(m_immediatePrimitives);
  m_immediatePrimitives.resize(0);
  renderGlBuffer(*m_immediateRenderBuffer, Mat3F::identity());
}

auto OpenGl20Renderer::createGlTexture(Image const& image, TextureAddressing addressing, TextureFiltering filtering)
    -> RefPtr<GlLoneTexture> {
  auto glLoneTexture = make_ref<GlLoneTexture>();
  glLoneTexture->textureFiltering = filtering;
  glLoneTexture->textureAddressing = addressing;
  glLoneTexture->textureSize = image.size();

  glGenTextures(1, &glLoneTexture->textureId);
  if (glLoneTexture->textureId == 0)
    throw RendererException("Could not generate texture in OpenGL20Renderer::createGlTexture");

  glBindTexture(GL_TEXTURE_2D, glLoneTexture->textureId);

  if (addressing == TextureAddressing::Clamp) {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  } else {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
  }

  if (filtering == TextureFiltering::Nearest) {
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  } else {
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  }


  if (!image.empty())
    uploadTextureImage(image.pixelFormat(), image.size(), image.data());

  return glLoneTexture;
}

auto OpenGl20Renderer::createGlRenderBuffer() -> shared_ptr<GlRenderBuffer> {
  auto glrb = make_shared<GlRenderBuffer>();
  glrb->whiteTexture = m_whiteTexture;
  glrb->useMultiTexturing = m_useMultiTexturing;
  return glrb;
}

void OpenGl20Renderer::renderGlBuffer(GlRenderBuffer const& renderBuffer, Mat3F const& transformation, bool replace) {
  if (!m_currentFrameBuffer)
    clearDefaultFramebuffer();
  bool overriddenBlend = (bool)m_blendModeOverride;
  if (overriddenBlend)
    applyBlendMode(*m_blendModeOverride);
  else if (replace)
    applyBlendMode(BlendMode::Replace);
  for (auto const& vb : renderBuffer.vertexBuffers) {
    if (m_vertexTransformUniform != -1)
      glUniformMatrix3fv(m_vertexTransformUniform, 1, GL_TRUE, transformation.ptr());

    if (m_currentEffect) {
      if (m_currentEffect->includeVBTextures) {
        for (size_t i = 0; i < std::min(vb.textures.size(), m_textureSizeUniforms.size()); ++i) {
          if (m_textureSizeUniforms[i] != -1)
            glUniform2f(m_textureSizeUniforms[i], vb.textures[i].size[0], vb.textures[i].size[1]);
          glActiveTexture(GL_TEXTURE0 + i);
          glBindTexture(GL_TEXTURE_2D, vb.textures[i].texture);
        }
      }

      for (auto const& p : m_currentEffect->textures) {
        if (p.second.textureValue) {
          glActiveTexture(GL_TEXTURE0 + p.second.textureUnit);
          glBindTexture(GL_TEXTURE_2D, p.second.textureValue->textureId);
        }
      }
    }

    glBindBuffer(GL_ARRAY_BUFFER, vb.vertexBuffer);

    if (m_positionAttribute != -1) {
      glEnableVertexAttribArray(m_positionAttribute);
      glVertexAttribPointer(m_positionAttribute, 2, GL_FLOAT, GL_FALSE, sizeof(GlRenderVertex), (GLvoid*)offsetof(GlRenderVertex, screenCoordinate));
    }
    if (m_texCoordAttribute != -1) {
      glEnableVertexAttribArray(m_texCoordAttribute);
      glVertexAttribPointer(m_texCoordAttribute, 2, GL_FLOAT, GL_FALSE, sizeof(GlRenderVertex), (GLvoid*)offsetof(GlRenderVertex, textureCoordinate));
    }
    if (m_texIndexAttribute != -1) {
      glEnableVertexAttribArray(m_texIndexAttribute);
      glVertexAttribPointer(m_texIndexAttribute, 1, GL_FLOAT, GL_FALSE, sizeof(GlRenderVertex), (GLvoid*)offsetof(GlRenderVertex, textureIndex));
    }
    if (m_colorAttribute != -1) {
      glEnableVertexAttribArray(m_colorAttribute);
      glVertexAttribPointer(m_colorAttribute, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GlRenderVertex), (GLvoid*)offsetof(GlRenderVertex, color));
    }
    if (m_param1Attribute != -1) {
      glEnableVertexAttribArray(m_param1Attribute);
      glVertexAttribPointer(m_param1Attribute, 1, GL_FLOAT, GL_FALSE, sizeof(GlRenderVertex), (GLvoid*)offsetof(GlRenderVertex, param1));
    }

    glDrawArrays(GL_TRIANGLES, 0, vb.vertexCount);

    if (m_positionAttribute != -1) glDisableVertexAttribArray(m_positionAttribute);
    if (m_texCoordAttribute != -1) glDisableVertexAttribArray(m_texCoordAttribute);
    if (m_texIndexAttribute != -1) glDisableVertexAttribArray(m_texIndexAttribute);
    if (m_colorAttribute != -1) glDisableVertexAttribArray(m_colorAttribute);
    if (m_param1Attribute != -1) glDisableVertexAttribArray(m_param1Attribute);
  }

  if ((overriddenBlend || replace) && m_currentEffect)
    applyBlendMode(m_currentEffect->blendMode);
}

//Assumes the passed effect program is currently in use.
void OpenGl20Renderer::setupGlUniforms(Effect& effect) {
  m_positionAttribute = effect.getAttribute("vertexPosition");
  m_texCoordAttribute = effect.getAttribute("vertexTextureCoordinate");
  m_texIndexAttribute = effect.getAttribute("vertexTextureIndex");
  m_colorAttribute = effect.getAttribute("vertexColor");
  m_param1Attribute = effect.getAttribute("vertexParam1");

  m_textureUniforms.clear();
  m_textureSizeUniforms.clear();
  if (effect.includeVBTextures) {
    for (size_t i = 0; i < MultiTextureCount; ++i) {
      m_textureUniforms.append(effect.getUniform(strf("texture{}", i).c_str()));
      m_textureSizeUniforms.append(effect.getUniform(strf("textureSize{}", i).c_str()));
      if (m_textureUniforms[i] != -1)
        glUniform1i(m_textureUniforms[i], i);
    }
  }
  m_screenSizeUniform = effect.getUniform("screenSize");
  m_renderTargetSizeUniform = effect.getUniform("renderTargetSize");
  m_fullScreenSizeUniform = effect.getUniform("fullScreenSize");
  m_vertexTransformUniform = effect.getUniform("vertexTransform");

  Vec2U activeSize = currentFrameBufferSize();
  if (m_screenSizeUniform != -1)
    glUniform2f(m_screenSizeUniform, (float)activeSize[0], (float)activeSize[1]);
  if (m_renderTargetSizeUniform != -1)
    glUniform2f(m_renderTargetSizeUniform, (float)activeSize[0], (float)activeSize[1]);
  if (m_fullScreenSizeUniform != -1)
    glUniform2f(m_fullScreenSizeUniform, (float)m_screenSize[0], (float)m_screenSize[1]);

  for (auto const& gp : m_globalParameters) {
    GLint loc = effect.getUniform(gp.first);
    if (loc != -1)
      uploadUniformValue(loc, gp.second);
  }
}

RefPtr<OpenGl20Renderer::GlFrameBuffer> OpenGl20Renderer::getGlFrameBuffer(String const& id) {
  if (auto ptr = m_frameBuffers.ptr(id))
    return *ptr;
  if (id == "main") {
    if (auto ptr = m_frameBuffers.ptr("world"))
      return *ptr;
  }
  throw RendererException::format("Frame buffer '{}' does not exist", id);
}

void OpenGl20Renderer::blitGlFrameBuffer(RefPtr<GlFrameBuffer> const& frameBuffer, bool useAlt) {
  if (frameBuffer->blitted)
    return;

  ensureGlFrameBufferCleared(*frameBuffer);

  Vec2U srcSize = frameBuffer->currentSize;
  Vec2U dstSize = m_currentFrameBuffer ? m_currentFrameBuffer->currentSize : m_screenSize;
  GLuint dstId = m_currentFrameBuffer ? m_currentFrameBuffer->drawId() : 0;
  if (dstId == 0) {
    // The blit covers the whole screen; it only needs a clear when scissoring limits the blit.
    if (m_scissorRect)
      clearDefaultFramebuffer();
    else
      m_defaultNeedsClear = false;
  }
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dstId);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, frameBuffer->readId(useAlt));
  glBlitFramebuffer(
      0, 0, srcSize[0], srcSize[1],
      0, 0, dstSize[0], dstSize[1],
      GL_COLOR_BUFFER_BIT, GL_NEAREST);

  if (dstId == 0)
    frameBuffer->blitted = true;
}

void OpenGl20Renderer::switchGlFrameBuffer(RefPtr<GlFrameBuffer> const& frameBuffer, bool swapBefore) {
  if (swapBefore && frameBuffer->hasAlt)
    frameBuffer->swap();
  else if (m_currentFrameBuffer == frameBuffer) {
    ensureGlFrameBufferCleared(*frameBuffer);
    return;
  }

  m_currentFrameBuffer = frameBuffer;
  ensureGlFrameBufferCleared(*frameBuffer);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, frameBuffer->drawId());
  glViewport(0, 0, frameBuffer->currentSize[0], frameBuffer->currentSize[1]);
}

GLint OpenGl20Renderer::Effect::getAttribute(String const& name) {
  auto find = attributes.find(name);
  if (find == attributes.end()) {
    GLint attrib = glGetAttribLocation(program, name.utf8Ptr());
    attributes[name] = attrib;
    return attrib;
  }
  return find->second;
}

GLint OpenGl20Renderer::Effect::getUniform(String const& name) {
  auto find = uniforms.find(name);
  if (find == uniforms.end()) {
    GLint uniform = glGetUniformLocation(program, name.utf8Ptr());
    uniforms[name] = uniform;
    return uniform;
  }
  return find->second;
}


} // namespace Star
