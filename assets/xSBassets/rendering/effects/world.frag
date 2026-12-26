#version 140

uniform sampler2D texture0;
uniform sampler2D texture1;
uniform sampler2D texture2;
uniform sampler2D texture3;
uniform vec2 textureSize0;
uniform vec2 textureSize1;
uniform vec2 textureSize2;
uniform vec2 textureSize3;
uniform bool lightMapEnabled;
uniform vec2 lightMapSize;
uniform sampler2D lightMap;
uniform sampler2D tileLightMap;
uniform bool hasTileLightMap;
uniform float lightMapMultiplier;
// xStarbound: one hardware-bilinear tap instead of a four-tap bicubic lookup for the classic light map.
uniform bool fastLightMap;

// xStarbound: Custom scriptable shader parameters.
uniform vec3 param1;
uniform vec3 param2;
uniform vec3 param3;
uniform vec3 param4;
uniform vec3 param5;
uniform vec3 param6;

// World-space path-traced lighting & normal shading inputs
uniform sampler2D ptLightMap;
uniform vec2 ptLightMapSize;
uniform sampler2D worldTileShape;
uniform sampler2D worldTileOptical;
uniform sampler2D worldTileBackground;
uniform sampler2D worldTilePreview;
uniform bool hasTilePreview;
uniform int tileRenderLayer;
uniform int renderLayer;
uniform vec2 tileGridOrigin;
uniform vec2 tileGridSize;
uniform vec2 worldSize;
uniform vec2 worldScreenSize;
uniform vec2 sunDirection;
uniform vec3 environmentLight;
uniform bool fancyLightingEnabled;
uniform bool monochromeLighting;
uniform float ptExposure;
uniform float ptHighlightCap;
uniform float ptNormalStrength;

// FezzedOne: Toggle for Futara-style alpha fullbright.
uniform bool futaraFullbright;
uniform int ptPerfFastUpsample;

in vec2 fragmentTextureCoordinate;
flat in int fragmentTextureIndex;
in vec4 fragmentColor;
in float fragmentLightMapMultiplier;
in vec2 fragmentLightMapCoordinate;
in vec2 fragmentScreenUv;
in vec2 fragmentWorldPosition;

out vec4 outColor;

vec4 sampleAtlas(vec2 uv) {
  if (fragmentTextureIndex == 3)
    return texture(texture3, uv);
  else if (fragmentTextureIndex == 2)
    return texture(texture2, uv);
  else if (fragmentTextureIndex == 1)
    return texture(texture1, uv);
  else
    return texture(texture0, uv);
}

vec2 activeTextureSize() {
  if (fragmentTextureIndex == 3)
    return textureSize3;
  else if (fragmentTextureIndex == 2)
    return textureSize2;
  else if (fragmentTextureIndex == 1)
    return textureSize1;
  else
    return textureSize0;
}

vec4 cubic(float v) {
  vec4 n = vec4(1.0, 2.0, 3.0, 4.0) - v;
  vec4 s = n * n * n;
  float x = s.x;
  float y = s.y - 4.0 * s.x;
  float z = s.z - 4.0 * s.y + 6.0 * s.x;
  float w = 6.0 - x - y - z;
  return vec4(x, y, z, w);
}

vec4 bicubicSample(sampler2D tex, vec2 texcoord, vec2 texscale) {
  texcoord = texcoord - vec2(0.5, 0.5);

  float fx = fract(texcoord.x);
  float fy = fract(texcoord.y);
  texcoord.x -= fx;
  texcoord.y -= fy;

  vec4 xcubic = cubic(fx);
  vec4 ycubic = cubic(fy);

  vec4 c = vec4(texcoord.x - 0.5, texcoord.x + 1.5, texcoord.y - 0.5, texcoord.y + 1.5);
  vec4 s = vec4(xcubic.x + xcubic.y, xcubic.z + xcubic.w, ycubic.x + ycubic.y, ycubic.z + ycubic.w);
  vec4 offset = c + vec4(xcubic.y, xcubic.w, ycubic.y, ycubic.w) / s;

  vec4 sample0 = texture(tex, vec2(offset.x, offset.z) * texscale);
  vec4 sample1 = texture(tex, vec2(offset.y, offset.z) * texscale);
  vec4 sample2 = texture(tex, vec2(offset.x, offset.w) * texscale);
  vec4 sample3 = texture(tex, vec2(offset.y, offset.w) * texscale);

  float sx = s.x / (s.x + s.y);
  float sy = s.z / (s.z + s.w);

  return mix(
    mix(sample3, sample2, sx),
    mix(sample1, sample0, sx), sy);
}

vec3 sampleClassicLightMap(vec2 texcoord, vec2 texscale) {
  vec4 a = fastLightMap ? texture(lightMap, texcoord * texscale) : bicubicSample(lightMap, texcoord, texscale);

  // The tile light map is only filled in by tile placement previews; otherwise it's a 1x1 empty
  // texture, so skip its extra taps.
  if (!hasTileLightMap)
    return a.rgb;

  vec4 b = fastLightMap ? texture(tileLightMap, texcoord * texscale) : bicubicSample(tileLightMap, texcoord, texscale);
  if (b.a <= 0.0)
    return a.rgb;

  return mix(a.rgb, b.rgb / b.a, b.a);
}

vec4 applyColourAdjustments(vec4 inputColourRaw, vec3 tripleSettings, float rgbMultiply, vec3 rgbMultiplier) {
  float brightness = tripleSettings[0];
  float contrast = tripleSettings[1];
  float desaturation = tripleSettings[2];

  vec3 inputColour = vec3(inputColourRaw);
  float alpha = inputColourRaw.a;

  inputColour = inputColour * (brightness + 1.0);
  inputColour = mix(inputColour, vec3(0.5), contrast);

  vec3 monochromeBalance = vec3(0.2126, 0.7152, 0.0722);
  vec3 grey = vec3(dot(monochromeBalance, inputColour));
  inputColour = mix(inputColour, grey, desaturation);

  if (rgbMultiply != 0.0) {
    inputColour *= rgbMultiplier;
  }

  return vec4(inputColour, alpha);
}

// Toggleable 1-tap hardware bilinear (Fast) vs original 4-tap bicubic lightmap lookup
vec3 samplePathTracedLight(vec2 screenUv) {
  vec2 uv = clamp(screenUv, vec2(0.0), vec2(1.0));
  vec3 rawRgb;
  if (ptPerfFastUpsample != 0) {
    rawRgb = max(texture(ptLightMap, uv).rgb, vec3(0.0));
  } else {
    vec2 ptSize = max(ptLightMapSize, vec2(1.0));
    rawRgb = max(bicubicSample(ptLightMap, uv * ptSize, 1.0 / ptSize).rgb, vec3(0.0));
  }
  vec3 rgb = rawRgb * max(ptExposure, 0.05);
  if (monochromeLighting) {
    float l = dot(rgb, vec3(0.299, 0.587, 0.114));
    rgb = vec3(l);
  }
  float cap = clamp(ptHighlightCap, 0.45, 1.60);
  float t = clamp((cap - 0.50) / 1.00, 0.0, 1.0);
  float knee = mix(0.55, 1.12, t);
  float head = mix(0.14, 0.65, t);
  vec3 lower = min(rgb, vec3(knee));
  vec3 upper = max(rgb - vec3(knee), vec3(0.0));
  return lower + (head * upper) / (vec3(head) + upper);
}

float texLum(vec4 c, float centerH, float edgeDrop) {
  return (c.a > 0.35) ? dot(c.rgb, vec3(0.299, 0.587, 0.114)) : (centerH - edgeDrop);
}

// Always-on hotfix for wrongly shaded outer edges & 1-4px overhangs on foreground solid blocks:
// Starbound draws jagged foreground tile overhangs up to 4px outside the 8x8 tile cell into adjacent
// empty cells. Sampling ptLightMap directly at those coordinates pulls unattenuated open-air light
// (2-3x brighter and missing solid-block spectral tint), creating a harsh glowing rim on block edges.
// Projecting both overhangs and the outermost bilinear half-texel onto the owning solid edge keeps
// outer block edges seamlessly shaded with their parent block.
vec2 resolveForegroundLightUv(vec2 screenUv, vec2 worldPos) {
  if (tileRenderLayer != 2 || renderLayer != 6 || tileGridSize.x <= 1.0 || tileGridSize.y <= 1.0)
    return screenUv;

  vec2 gd = worldPos - tileGridOrigin;
  if (worldSize.x > 1.0) {
    float halfW = worldSize.x * 0.5;
    if (gd.x > halfW) gd.x -= worldSize.x;
    else if (gd.x < -halfW) gd.x += worldSize.x;
  }

  ivec2 maxCell = max(ivec2(0), ivec2(tileGridSize + vec2(0.5)) - ivec2(1));
  ivec2 cell = clamp(ivec2(floor(gd)), ivec2(0), maxCell);
  vec2 local = fract(gd);
  float selfOptA = texelFetch(worldTileOptical, cell, 0).a;

  vec2 ptTexelTiles = worldScreenSize / max(ptLightMapSize, vec2(1.0));
  vec2 inset = clamp(ptTexelTiles * 1.15, vec2(0.16), vec2(0.32));
  vec2 deltaTile = vec2(0.0);

  if (selfOptA >= 0.70) {
    int selfFgMask = int(texelFetch(worldTileShape, cell, 0).r * 255.0 + 0.5);
    if (selfFgMask == 0) {
      if (local.x < inset.x) {
        if (texelFetch(worldTileOptical, clamp(cell + ivec2(-1, 0), ivec2(0), maxCell), 0).a < 0.70)
          deltaTile.x = inset.x - local.x;
      } else if (local.x > 1.0 - inset.x) {
        if (texelFetch(worldTileOptical, clamp(cell + ivec2(1, 0), ivec2(0), maxCell), 0).a < 0.70)
          deltaTile.x = (1.0 - inset.x) - local.x;
      }
      if (local.y < inset.y) {
        if (texelFetch(worldTileOptical, clamp(cell + ivec2(0, -1), ivec2(0), maxCell), 0).a < 0.70)
          deltaTile.y = inset.y - local.y;
      } else if (local.y > 1.0 - inset.y) {
        if (texelFetch(worldTileOptical, clamp(cell + ivec2(0, 1), ivec2(0), maxCell), 0).a < 0.70)
          deltaTile.y = (1.0 - inset.y) - local.y;
      }
    }
  } else if (selfOptA <= 0.25) {
    int dx = (local.x < 0.5) ? -1 : 1;
    int dy = (local.y < 0.5) ? -1 : 1;
    float distX = (dx < 0) ? local.x : (1.0 - local.x);
    float distY = (dy < 0) ? local.y : (1.0 - local.y);

    ivec2 cellX = clamp(cell + ivec2(dx, 0), ivec2(0), maxCell);
    ivec2 cellY = clamp(cell + ivec2(0, dy), ivec2(0), maxCell);
    bool solidX = texelFetch(worldTileOptical, cellX, 0).a >= 0.70;
    bool solidY = texelFetch(worldTileOptical, cellY, 0).a >= 0.70;

    if (solidX && solidY) {
      if (distX <= distY) {
        deltaTile.x = float(dx) * (distX + inset.x);
        if (local.y < inset.y && texelFetch(worldTileOptical, clamp(cellX + ivec2(0, -1), ivec2(0), maxCell), 0).a < 0.70)
          deltaTile.y = inset.y - local.y;
        else if (local.y > 1.0 - inset.y && texelFetch(worldTileOptical, clamp(cellX + ivec2(0, 1), ivec2(0), maxCell), 0).a < 0.70)
          deltaTile.y = (1.0 - inset.y) - local.y;
      } else {
        deltaTile.y = float(dy) * (distY + inset.y);
        if (local.x < inset.x && texelFetch(worldTileOptical, clamp(cellY + ivec2(-1, 0), ivec2(0), maxCell), 0).a < 0.70)
          deltaTile.x = inset.x - local.x;
        else if (local.x > 1.0 - inset.x && texelFetch(worldTileOptical, clamp(cellY + ivec2(1, 0), ivec2(0), maxCell), 0).a < 0.70)
          deltaTile.x = (1.0 - inset.x) - local.x;
      }
    } else if (solidX) {
      deltaTile.x = float(dx) * (distX + inset.x);
      if (local.y < inset.y && texelFetch(worldTileOptical, clamp(cellX + ivec2(0, -1), ivec2(0), maxCell), 0).a < 0.70)
        deltaTile.y = inset.y - local.y;
      else if (local.y > 1.0 - inset.y && texelFetch(worldTileOptical, clamp(cellX + ivec2(0, 1), ivec2(0), maxCell), 0).a < 0.70)
        deltaTile.y = (1.0 - inset.y) - local.y;
    } else if (solidY) {
      deltaTile.y = float(dy) * (distY + inset.y);
      if (local.x < inset.x && texelFetch(worldTileOptical, clamp(cellY + ivec2(-1, 0), ivec2(0), maxCell), 0).a < 0.70)
        deltaTile.x = inset.x - local.x;
      else if (local.x > 1.0 - inset.x && texelFetch(worldTileOptical, clamp(cellY + ivec2(1, 0), ivec2(0), maxCell), 0).a < 0.70)
        deltaTile.x = (1.0 - inset.x) - local.x;
    } else {
      ivec2 cellD = clamp(cell + ivec2(dx, dy), ivec2(0), maxCell);
      if (texelFetch(worldTileOptical, cellD, 0).a >= 0.70) {
        deltaTile = vec2(float(dx) * (distX + inset.x), float(dy) * (distY + inset.y));
      }
    }
  }

  if (deltaTile.x == 0.0 && deltaTile.y == 0.0)
    return screenUv;

  return clamp(screenUv + deltaTile / max(worldScreenSize, vec2(0.0001)), vec2(0.0), vec2(1.0));
}

bool isTileCellOccupied(ivec2 c, ivec2 maxCell, int layer) {
  ivec2 cc = clamp(c, ivec2(0), maxCell);
  if (layer == 1)
    return texelFetch(worldTileBackground, cc, 0).a > 0.08;
  return texelFetch(worldTileOptical, cc, 0).a > 0.25;
}

// Exact symmetric 4-tap normal shading (zero directional bias on background walls!)
vec3 applyPerPixelNormalShading(vec4 centerTex, vec3 baseColor, vec3 lightRgb, vec2 screenUv) {
  float hC = dot(centerTex.rgb, vec3(0.299, 0.587, 0.114));
  if (ptNormalStrength <= 0.01 || centerTex.a < 0.35 || hC < 0.015 || max(lightRgb.r, max(lightRgb.g, lightRgb.b)) < 0.03)
    return baseColor * lightRgb;

  vec2 gd = fragmentWorldPosition - tileGridOrigin;
  if (worldSize.x > 1.0) {
    float halfW = worldSize.x * 0.5;
    if (gd.x > halfW) gd.x -= worldSize.x;
    else if (gd.x < -halfW) gd.x += worldSize.x;
  }
  ivec2 maxCell = max(ivec2(0), ivec2(tileGridSize + vec2(0.5)) - ivec2(1));
  ivec2 cell = clamp(ivec2(floor(gd)), ivec2(0), maxCell);
  vec4 shapeInfo = texelFetch(worldTileShape, cell, 0);
  float specHint = shapeInfo.b;

  vec2 invTexSize = 1.0 / max(activeTextureSize(), vec2(1.0));
  float hL, hR, hD, hU;
  bool connectedEdgeX = false;
  bool connectedEdgeY = false;

  if (tileRenderLayer > 0 && isTileCellOccupied(cell, maxCell, tileRenderLayer)) {
    int rawConn = int(shapeInfo.a * 255.0 + 0.5);
    int conn = (tileRenderLayer == 1) ? ((rawConn >> 4) & 15) : (rawConn & 15);
    bool connL = (conn & 1) != 0;
    bool connR = (conn & 2) != 0;
    bool connD = (conn & 4) != 0;
    bool connU = (conn & 8) != 0;

    ivec2 px = clamp(ivec2(floor(fract(fragmentWorldPosition) * 8.0)), ivec2(0), ivec2(7));
    bool atL = (px.x == 0);
    bool atR = (px.x == 7);
    bool atD = (px.y == 0);
    bool atU = (px.y == 7);

    if (atL) {
      if (connL) {
        hL = hC;
        connectedEdgeX = true;
      } else {
        bool airL = !isTileCellOccupied(cell + ivec2(-1, 0), maxCell, tileRenderLayer);
        hL = hC - (airL ? 0.07 : 0.025);
      }
    } else {
      hL = texLum(sampleAtlas(fragmentTextureCoordinate + vec2(-invTexSize.x, 0.0)), hC, 0.07);
    }

    if (atR) {
      if (connR) {
        hR = hC;
        connectedEdgeX = true;
      } else {
        bool airR = !isTileCellOccupied(cell + ivec2(1, 0), maxCell, tileRenderLayer);
        hR = hC - (airR ? 0.07 : 0.025);
      }
    } else {
      hR = texLum(sampleAtlas(fragmentTextureCoordinate + vec2(invTexSize.x, 0.0)), hC, 0.07);
    }

    if (atD) {
      if (connD) {
        hD = hC;
        connectedEdgeY = true;
      } else {
        bool airD = !isTileCellOccupied(cell + ivec2(0, -1), maxCell, tileRenderLayer);
        hD = hC - (airD ? 0.07 : 0.025);
      }
    } else {
      hD = texLum(sampleAtlas(fragmentTextureCoordinate + vec2(0.0, -invTexSize.y)), hC, 0.07);
    }

    if (atU) {
      if (connU) {
        hU = hC;
        connectedEdgeY = true;
      } else {
        bool airU = !isTileCellOccupied(cell + ivec2(0, 1), maxCell, tileRenderLayer);
        hU = hC - (airU ? 0.07 : 0.025);
      }
    } else {
      hU = texLum(sampleAtlas(fragmentTextureCoordinate + vec2(0.0, invTexSize.y)), hC, 0.07);
    }
  } else {
    float edgeDrop = (tileRenderLayer > 0) ? 0.065 : 0.12;
    hL = texLum(sampleAtlas(fragmentTextureCoordinate + vec2(-invTexSize.x,  0.0)), hC, edgeDrop);
    hR = texLum(sampleAtlas(fragmentTextureCoordinate + vec2( invTexSize.x,  0.0)), hC, edgeDrop);
    hD = texLum(sampleAtlas(fragmentTextureCoordinate + vec2( 0.0, -invTexSize.y)), hC, edgeDrop);
    hU = texLum(sampleAtlas(fragmentTextureCoordinate + vec2( 0.0,  invTexSize.y)), hC, edgeDrop);
  }

  float gx = hL - hR;
  float gy = hD - hU;
  if (connectedEdgeX)
    gx *= smoothstep(0.035, 0.12, abs(gx));
  if (connectedEdgeY)
    gy *= smoothstep(0.035, 0.12, abs(gy));

  // Fast lossless early-out for flat interior pixels: skips 4 RGBA16F ptLightMap fetches + normalize/pow!
  if (abs(gx) + abs(gy) < 0.012)
    return baseColor * lightRgb;

  float bgScale = (tileRenderLayer == 1) ? 0.72 : 1.0;
  float bumpScale = 2.6 * clamp(ptNormalStrength, 0.0, 2.0) * bgScale;
  vec3 N = normalize(vec3(gx * bumpScale, gy * bumpScale, 1.0));

  // Wider low-pass gradient step + relative-luminance normalization with deadzone:
  // ignores tiny 2-4% stray GI ripples in bright rooms (like Lighthaven) while keeping
  // strong, crisp directional relief near real lamps, windows, and shadow edges!
  vec2 ptStep = 3.2 / max(ptLightMapSize, vec2(1.0));
  float lL = dot(texture(ptLightMap, clamp(screenUv + vec2(-ptStep.x,  0.0), vec2(0.0), vec2(1.0))).rgb, vec3(0.299, 0.587, 0.114));
  float lR = dot(texture(ptLightMap, clamp(screenUv + vec2( ptStep.x,  0.0), vec2(0.0), vec2(1.0))).rgb, vec3(0.299, 0.587, 0.114));
  float lD = dot(texture(ptLightMap, clamp(screenUv + vec2( 0.0, -ptStep.y), vec2(0.0), vec2(1.0))).rgb, vec3(0.299, 0.587, 0.114));
  float lU = dot(texture(ptLightMap, clamp(screenUv + vec2( 0.0,  ptStep.y), vec2(0.0), vec2(1.0))).rgb, vec3(0.299, 0.587, 0.114));

  float lAvg = 0.25 * (lL + lR + lD + lU);
  vec2 relGrad = vec2(lR - lL, lU - lD) / (0.22 + lAvg);
  float relGradMag = length(relGrad);
  float gradTrust = smoothstep(0.04, 0.24, relGradMag);
  vec2 smoothGrad = relGrad * gradTrust;

  float envStrength = dot(environmentLight, vec3(0.299, 0.587, 0.114));
  vec2 calmFallbackDir = (envStrength > 0.05) ? sunDirection : vec2(0.0, 1.0);
  vec2 lightDir2D = smoothGrad * 8.5 + calmFallbackDir * (0.35 * envStrength + 0.18);
  float dirLen = length(lightDir2D);
  vec2 normDir2D = (dirLen > 0.001) ? (lightDir2D / dirLen) : vec2(0.0, 1.0);
  float directionalConfidence = clamp(relGradMag * gradTrust * 4.5 + envStrength * 0.50, 0.18, 1.0);

  vec3 L = normalize(vec3(normDir2D * 0.80, 0.78));
  float ndl = clamp(dot(N, L), 0.0, 1.0);

  float reliefAmount = clamp(0.45 * ptNormalStrength * directionalConfidence * ((tileRenderLayer == 1) ? 0.78 : 1.0), 0.0, 0.75);
  float diffuseFactor = mix(1.0, 0.74 + 0.42 * ndl, reliefAmount);

  vec3 V = vec3(0.0, 0.0, 1.0);
  vec3 H = normalize(L + V);
  float spec = pow(max(dot(N, H), 0.0), 18.0);
  float edgeDetail = clamp(length(vec2(gx, gy)) * 3.5, 0.0, 1.0);
  float specMask = smoothstep(0.03, 0.14, hC) * smoothstep(0.35, 0.85, centerTex.a);
  vec3 specular = lightRgb * (spec * specHint * edgeDetail * specMask * 0.34 * ptNormalStrength * directionalConfidence * bgScale);
  specular = specular / (vec3(1.0) + specular * 1.6);

  return baseColor * lightRgb * diffuseFactor + specular;
}

void main() {
  vec4 texColor = sampleAtlas(fragmentTextureCoordinate);

  if (texColor.a <= 0.0)
    discard;

  vec4 finalColor = texColor * fragmentColor;
  float finalLightMapMultiplier = fragmentLightMapMultiplier * lightMapMultiplier;

  if (futaraFullbright && abs(texColor.a - 0.99607843137) < 0.002) {
    finalColor.a = fragmentColor.a;
    if (fancyLightingEnabled)
      finalColor.rgb *= 1.18;
  } else if (lightMapEnabled && finalLightMapMultiplier > 0.0) {
    if (fancyLightingEnabled) {
      vec2 lightSampleUv = resolveForegroundLightUv(fragmentScreenUv, fragmentWorldPosition);
      vec3 lightRgb = samplePathTracedLight(lightSampleUv) * finalLightMapMultiplier;
      if (hasTilePreview) {
        vec2 gd = fragmentWorldPosition - tileGridOrigin;
        if (worldSize.x > 1.0) {
          float halfW = worldSize.x * 0.5;
          if (gd.x > halfW) gd.x -= worldSize.x;
          else if (gd.x < -halfW) gd.x += worldSize.x;
        }
        vec2 gSize = max(tileGridSize, vec2(1.0));
        if (gd.x >= -1.0 && gd.y >= -1.0 && gd.x <= gSize.x + 1.0 && gd.y <= gSize.y + 1.0) {
          vec4 prev = (ptPerfFastUpsample != 0)
              ? clamp(texture(worldTilePreview, gd / gSize), vec4(0.0), vec4(1.0))
              : clamp(bicubicSample(worldTilePreview, gd, 1.0 / gSize), vec4(0.0), vec4(1.0));
          float w = smoothstep(0.02, 0.92, prev.a);
          if (w > 0.002) {
            vec3 prevCol = clamp(prev.rgb / max(prev.a, 0.08), vec3(0.0), vec3(1.0));
            vec3 target = max(lightRgb * 0.48 + prevCol * 0.78, prevCol * 0.88);
            lightRgb = mix(lightRgb, target, w);
          }
        }
      }
      finalColor.rgb = applyPerPixelNormalShading(texColor, finalColor.rgb, lightRgb, lightSampleUv);
    } else if (finalColor.r != 0.0 || finalColor.g != 0.0 || finalColor.b != 0.0) {
      // Pure black stays black under any light map, so skip the light map fetch (alpha-only shadow overlays).
      finalColor.rgb *= sampleClassicLightMap(fragmentLightMapCoordinate, 1.0 / max(lightMapSize, vec2(1.0))) * finalLightMapMultiplier;
    }
  }
  // With all-zero settings the adjustments below return the colour unchanged; skip the math then.
  if (lightMapEnabled && (param1.r != 0.0 || param1.g != 0.0 || param1.b != 0.0 || param3.x != 0.0))
    finalColor = applyColourAdjustments(finalColor, param1, param3[0], param2);
  outColor = finalColor;
}

