#version 140

#include "/rendering/lib/worldspace.glsl"

uniform sampler2D sceneTexture;
uniform vec2 sceneTextureSize;
uniform sampler2D ptShaftsTex;
uniform vec2 ptShaftsTexSize;
uniform sampler2D ptLightMap;

uniform float ptBloomIntensity;
uniform float ptBloomThreshold;
uniform float ptEdgeBlur;
uniform float ptLightShafts;
uniform float ptSunShafts;
uniform float ptHighlightCap;
uniform int ptPerfFastBloom;
uniform int ptPerfFastCaustics;
uniform int ptFeatShafts;
uniform int ptFeatBloom;
uniform int ptFeatCaustics;

in vec2 fragmentUv;
in vec2 fragmentWorldPosition;

out vec4 outColor;

// Fast analytical dual-wave caustic web (zero 3x3 Voronoi loops)
float fastCausticWeb(vec2 p, float t) {
  float a = sin(p.x * 2.7 + p.y * 1.9 + t * 1.45 + 0.75 * cos(p.y * 2.1 - t * 1.1));
  float b = cos(p.x * 2.3 - p.y * 2.6 - t * 1.25 + 0.70 * sin(p.x * 1.8 + t * 0.95));
  float c = sin((p.x - p.y) * 3.1 + t * 1.65);
  float r1 = 1.0 - abs(a + b) * 0.52;
  float r2 = 1.0 - abs(b - c) * 0.52;
  float ridge = clamp(max(r1, r2), 0.0, 1.0);
  float web = ridge * ridge;
  return web * web;
}

// Original 2D Voronoi ridge caustic web
float causticRidge(vec2 p, float t) {
  vec2 i = floor(p);
  vec2 f = fract(p);
  float d1 = 2.0;
  float d2 = 2.0;
  for (int y = -1; y <= 1; ++y) {
    for (int x = -1; x <= 1; ++x) {
      vec2 nb = vec2(float(x), float(y));
      vec2 cell = mod(i + nb, 256.0);
      vec2 h = hash22(cell);
      vec2 pt = nb + 0.5 + 0.42 * sin(t + TWO_PI * h) - f;
      float d = length(pt);
      if (d < d1) {
        d2 = d1;
        d1 = d;
      } else if (d < d2) {
        d2 = d;
      }
    }
  }
  float ridge = clamp(1.0 - (d2 - d1) * 3.2, 0.0, 1.0);
  return pow(ridge, 2.3);
}

vec3 extractBright(vec3 color, float threshold) {
  float lum = max(color.r, max(color.g, color.b));
  float soft = clamp((lum - threshold + 0.22) / 0.46, 0.0, 1.0);
  float contrib = max(lum - threshold, 0.0) + soft * soft * 0.10;
  contrib = contrib / (1.0 + contrib * 0.85);
  return color * (contrib / max(lum, 1e-4));
}

vec3 softFilmicToneMap(vec3 color) {
  float cap = clamp(ptHighlightCap, 0.45, 1.60);
  float t = clamp((cap - 0.50) / 1.00, 0.0, 1.0);
  float shoulderStart = mix(0.60, 0.88, t);
  float peakWhite = mix(0.93, 1.00, t);
  float head = max(peakWhite - shoulderStart, 0.05);
  float k = mix(0.50, 1.05, t);
  vec3 base = min(color, vec3(shoulderStart));
  vec3 over = max(color - vec3(shoulderStart), vec3(0.0));
  vec3 scaledOver = over * k;
  vec3 compressed = (head * scaledOver) / (vec3(head) + scaledOver);
  return base + compressed;
}

void main() {
  vec2 texel = 1.0 / max(sceneTextureSize, vec2(1.0));
  vec2 baseUv = fragmentUv;
  vec4 scene = texture(sceneTexture, baseUv);
  vec3 color = scene.rgb;

  vec2 gridPos = worldToGridPos(fragmentWorldPosition);
  ivec2 cell = ivec2(floor(gridPos));
  float fgSolid = fetchSlopedOpticalAt(gridPos).a > 0.72 ? 1.0 : 0.0;

  // 0) Underwater Refraction Distortion + Caustics
  if (fancyLightingEnabled && !worldFullbright) {
    float cellLiq = fetchTileEmission(cell).a;
    if (cellLiq > 0.05) {
      float cellAboveLiq = fetchTileEmission(cell + ivec2(0, 1)).a;
      float subY = fract(gridPos.y);
      float waterMask = (cellAboveLiq > 0.08)
          ? smoothstep(0.05, 0.25, cellLiq)
          : smoothstep(0.05, 0.20, cellLiq) * (1.0 - smoothstep(cellLiq - 0.07, cellLiq + 0.02, subY));

      if (waterMask > 0.01) {
        bool enableCaustics = (ptFeatCaustics != 0);
        bool fastCaustics = (ptPerfFastCaustics != 0);
        vec2 wPos = fragmentWorldPosition;
        float wx = sin(wPos.y * 2.5 + worldTime * 2.6 + sin(wPos.x * 1.2 - worldTime * 1.3));
        float wy = cos(wPos.x * 2.3 - worldTime * 2.1 + cos(wPos.y * 1.6 + worldTime * 1.45));
        if (!fastCaustics) {
          wx += 0.45 * cos(wPos.y * 5.0 - wPos.x * 2.1 - worldTime * 3.3);
          wy += 0.45 * sin(wPos.x * 4.6 + wPos.y * 2.2 + worldTime * 2.9);
        }

        float amp = (1.05 * max(1.0, cameraPixelRatio * 0.44)) * waterMask;
        vec2 refractOff = vec2(wx, wy * 0.62) * amp * texel;
        vec2 refractUv = clamp(fragmentUv + refractOff, vec2(0.0), vec2(1.0));

        vec2 sGrid = worldToGridPos(screenUvToWorld(refractUv));
        ivec2 sCell = ivec2(floor(sGrid));
        float sLiq = fetchTileEmission(sCell).a;
        bool sampleInWater;
        if (fastCaustics) {
          sampleInWater = (sLiq > 0.05);
        } else {
          float sAbove = fetchTileEmission(sCell + ivec2(0, 1)).a;
          sampleInWater = (sAbove > 0.08 && sLiq > 0.05) || (sLiq > 0.08 && fract(sGrid.y) <= sLiq + 0.02);
        }

        if (sampleInWater) {
          baseUv = refractUv;
          if (fastCaustics) {
            vec3 refracted = texture(sceneTexture, refractUv).rgb;
            color = mix(color, refracted, waterMask * 0.94);
          } else {
            vec3 refracted;
            refracted.r = texture(sceneTexture, clamp(refractUv + refractOff * 0.26, vec2(0.0), vec2(1.0))).r;
            refracted.g = texture(sceneTexture, refractUv).g;
            refracted.b = texture(sceneTexture, clamp(refractUv - refractOff * 0.26, vec2(0.0), vec2(1.0))).b;
            color = mix(color, refracted, waterMask * 0.94);
          }
        }

        if (enableCaustics) {
          vec3 localLight = texture(ptLightMap, baseUv).rgb;
          float lightStrength = clamp(luminance(localLight) * 1.15, 0.0, 1.35);
          if (lightStrength > 0.04) {
            vec2 warpedPos = wPos + vec2(wx, wy) * 0.14;
            vec3 chromaWeb;
            if (fastCaustics) {
              vec2 cUv = vec2(warpedPos.x * 0.55 + warpedPos.y * 0.12, warpedPos.y * 0.68);
              float web = fastCausticWeb(cUv, worldTime);
              chromaWeb = vec3(web * 0.92, web * 1.04, web * 1.15);
            } else {
              vec2 cUv1 = vec2(warpedPos.x * 0.44 + warpedPos.y * 0.10, warpedPos.y * 0.56)
                        + vec2(worldTime * 0.16, -worldTime * 0.08);
              vec2 cUv2 = vec2(warpedPos.x * 0.82 - warpedPos.y * 0.14, warpedPos.y * 0.96)
                        + vec2(-worldTime * 0.22, worldTime * 0.11);
              float webA = causticRidge(cUv1, worldTime * 0.95);
              float webB = causticRidge(cUv2, worldTime * 1.25);
              float webShifted = causticRidge(cUv1 + vec2(0.045, 0.02), worldTime * 0.95);
              float webCombined = webA * 0.68 + webB * 0.42 + (webA * webB) * 0.65;
              chromaWeb = vec3(webCombined * 0.94, webCombined * 1.04, mix(webCombined, webShifted, 0.55) * 1.14);
            }

            float meniscus = (cellAboveLiq < 0.06)
                ? exp(-pow((subY - cellLiq) * 16.0, 2.0)) * 0.42
                : 0.0;

            vec3 causticTint = max(localLight, vec3(0.20, 0.55, 0.70));
            float causticIntensity = (0.19 + 0.09 * fgSolid) * waterMask * lightStrength;
            color += (chromaWeb * causticIntensity + vec3(0.75, 0.96, 1.05) * (meniscus * lightStrength * waterMask)) * causticTint;
          }
        }
      }
    }
  }

  // 1) Peripheral Lens Softness is now handled by separable 2-pass Gaussian (pt_edge_h -> pt_edge_v)
  if (ptEdgeBlur < -100.0)
    color = vec3(0.0);

  // 2) HDR Bloom: Fast 4-Tap Wide Kawase vs Original 8-Tap Dual-Ring
  if (ptFeatBloom != 0 && ptBloomIntensity > 0.002) {
    float skyDayBoost = (!inSpace && skyAlpha > 0.1) ? (0.04 * clamp(dayLevel, 0.0, 1.0)) : 0.0;
    float effThreshold = max(0.76, ptBloomThreshold - skyDayBoost);

    vec3 bloom;
    if (ptPerfFastBloom != 0) {
      float scale = max(1.0, cameraPixelRatio * 0.95) * 2.6;
      vec2 off = texel * scale;
      bloom = extractBright(color, effThreshold) * 0.28
        + extractBright(texture(sceneTexture, clamp(baseUv + vec2( off.x,  off.y), vec2(0.0), vec2(1.0))).rgb, effThreshold) * 0.18
        + extractBright(texture(sceneTexture, clamp(baseUv + vec2(-off.x,  off.y), vec2(0.0), vec2(1.0))).rgb, effThreshold) * 0.18
        + extractBright(texture(sceneTexture, clamp(baseUv + vec2( off.x, -off.y), vec2(0.0), vec2(1.0))).rgb, effThreshold) * 0.18
        + extractBright(texture(sceneTexture, clamp(baseUv + vec2(-off.x, -off.y), vec2(0.0), vec2(1.0))).rgb, effThreshold) * 0.18;
    } else {
      float scale = max(1.0, cameraPixelRatio * 0.85);
      const vec2 ring1[4] = vec2[4](
        vec2( 1.8,  1.8), vec2(-1.8,  1.8),
        vec2( 1.8, -1.8), vec2(-1.8, -1.8)
      );
      const vec2 ring2[4] = vec2[4](
        vec2( 5.0,  0.0), vec2(-5.0,  0.0),
        vec2( 0.0,  5.0), vec2( 0.0, -5.0)
      );
      bloom = extractBright(color, effThreshold) * 0.22;
      for (int i = 0; i < 4; ++i) {
        vec3 s1 = texture(sceneTexture, clamp(baseUv + ring1[i] * texel * scale, vec2(0.0), vec2(1.0))).rgb;
        vec3 s2 = texture(sceneTexture, clamp(baseUv + ring2[i] * texel * scale, vec2(0.0), vec2(1.0))).rgb;
        bloom += extractBright(s1, effThreshold) * 0.13;
        bloom += extractBright(s2, effThreshold) * 0.065;
      }
    }

    color += bloom * ptBloomIntensity;
  }

  // 3) Silky 5-tap upsampled Volumetric Light Shafts
  if (ptFeatShafts != 0 && (ptLightShafts > 0.005 || ptSunShafts > 0.005) && fancyLightingEnabled && !worldFullbright && !inSpace) {
    vec2 sTexel = 1.0 / max(ptShaftsTexSize, vec2(1.0));
    vec2 d = sTexel * 1.15;
    vec3 shafts = texture(ptShaftsTex, baseUv).rgb * 0.36
      + texture(ptShaftsTex, clamp(baseUv + vec2( d.x,  d.y), vec2(0.0), vec2(1.0))).rgb * 0.16
      + texture(ptShaftsTex, clamp(baseUv + vec2(-d.x,  d.y), vec2(0.0), vec2(1.0))).rgb * 0.16
      + texture(ptShaftsTex, clamp(baseUv + vec2( d.x, -d.y), vec2(0.0), vec2(1.0))).rgb * 0.16
      + texture(ptShaftsTex, clamp(baseUv + vec2(-d.x, -d.y), vec2(0.0), vec2(1.0))).rgb * 0.16;
    // Continuous bilinear solid-tile mask: zero 1px hard jump across foreground block outer overhangs
    // and concave L-corners (so volumetric shafts never light up 1-4px foreground rock overhangs!).
    vec2 bp = gridPos - vec2(0.5);
    ivec2 bc0 = ivec2(floor(bp));
    vec2 bf = fract(bp);
    float s00 = fetchTileOptical(bc0).a > 0.72 ? 1.0 : 0.0;
    float s10 = fetchTileOptical(bc0 + ivec2(1, 0)).a > 0.72 ? 1.0 : 0.0;
    float s01 = fetchTileOptical(bc0 + ivec2(0, 1)).a > 0.72 ? 1.0 : 0.0;
    float s11 = fetchTileOptical(bc0 + ivec2(1, 1)).a > 0.72 ? 1.0 : 0.0;
    float bilinearSolid = mix(mix(s00, s10, bf.x), mix(s01, s11, bf.x), bf.y);
    float smoothSolid = smoothstep(0.04, 0.62, max(bilinearSolid, fgSolid * 0.75));
    float shaftMask = mix(1.0, 0.10, smoothSolid);
    color += shafts * shaftMask;
  }

  color = softFilmicToneMap(max(color, vec3(0.0)));
  outColor = vec4(color, scene.a);
}
