#version 140

#include "/rendering/lib/worldspace.glsl"

uniform sampler2D sceneTexture;
uniform vec2 sceneTextureSize;
uniform sampler2D skySnapTex;

uniform float ptLightShafts;
uniform float ptSunShafts;
uniform float ptShaftLength;
uniform float ptPenetrationScale;
uniform float ptSpectralDispersion;
uniform int ptPerfFastShafts;
uniform int ptFeatShafts;
uniform int ptFeatSpectral;

in vec2 fragmentUv;
in vec2 fragmentWorldPosition;

out vec4 outColor;

// True continuous bilinear background opacity: zero hard step along background wall edges
float sampleSmoothBgOpacity(vec2 gridPos, ivec2 selfCell) {
  vec2 p = gridPos - vec2(0.5);
  ivec2 c0 = ivec2(floor(p));
  vec2 f = fract(p);
  float b00 = fetchTileBackground(c0).a;
  float b10 = fetchTileBackground(c0 + ivec2(1, 0)).a;
  float b01 = fetchTileBackground(c0 + ivec2(0, 1)).a;
  float b11 = fetchTileBackground(c0 + ivec2(1, 1)).a;
  float bil = mix(mix(b00, b10, f.x), mix(b01, b11, f.x), f.y);
  if (fetchTileShape(selfCell).g > 0.002)
    return mix(bil, fetchSlopedBackgroundAt(gridPos).a, 0.65);
  return bil;
}

void main() {
  float shaftStrength = clamp(ptLightShafts, 0.0, 2.0);
  float sunShaftStrength = clamp(ptSunShafts, 0.0, 5.0);
  if (ptFeatShafts == 0 || (shaftStrength <= 0.005 && sunShaftStrength <= 0.005) || inSpace || skyAlpha <= 0.01 || worldFullbright || !fancyLightingEnabled) {
    outColor = vec4(0.0);
    return;
  }

  vec2 worldPos = fragmentWorldPosition;
  vec2 gridPos = worldToGridPos(worldPos);
  ivec2 selfCell = ivec2(floor(gridPos));

  float aboveGround = smoothstep(undergroundLevel - 28.0, undergroundLevel + 6.0, worldPos.y);
  float envActivity = clamp(skyAlpha, 0.0, 1.0) * aboveGround;
  if (envActivity <= 0.002) {
    outColor = vec4(0.0);
    return;
  }

  float dayF = clamp(dayLevel, 0.0, 1.0);
  float distToDusk = abs(dayCycle - 2.0);
  float distToDawn = min(dayCycle, 4.0 - dayCycle);
  float sunsetF = max(exp(-distToDusk * distToDusk * 2.4), exp(-distToDawn * distToDawn * 2.8));

  float localBgOpacity = sampleSmoothBgOpacity(gridPos, selfCell);
  float localLiquid = clamp(fetchTileEmission(selfCell).a, 0.0, 1.0);

  // =========================================================================
  // 1) NOISE-FREE EXACT 2D DDA VOLUMETRIC SHAFTS (CAVES / WINDOWS / WATER)
  // =========================================================================
  float smoothAbsX = sqrt(sunDirection.x * sunDirection.x + 0.04);
  float slantX = sunDirection.x * 0.92 + 0.30 * max(1.0 - smoothAbsX, 0.0);
  vec2 airShaftDir = normalize(vec2(slantX, max(sunDirection.y, 0.38)));
  vec2 waterShaftDir = normalize(vec2(airShaftDir.x * 0.62, max(airShaftDir.y, 0.78)));

  float shelter = max(smoothstep(0.18, 0.88, localBgOpacity), smoothstep(0.05, 0.40, localLiquid));

  bool fastShafts = (ptPerfFastShafts != 0);
  vec3 worldShaft = vec3(0.0);
  if (shaftStrength > 0.005 && shelter > 0.02) {
    float lenScale = clamp(ptShaftLength, 0.5, 2.5);
    float maxDist = 24.0 * lenScale;
    float decayRate = 0.115 / lenScale;
    float penInv = 1.0 / max(ptPenetrationScale, 0.35);
    float disp = clamp(ptSpectralDispersion, 0.0, 2.0);
    int maxDdaSteps = fastShafts ? 32 : 44;

    vec2 rayDir = normalize(mix(airShaftDir, waterShaftDir, smoothstep(0.05, 0.35, localLiquid)));
    ivec2 cell = selfCell;
    ivec2 stepDir = ivec2(rayDir.x >= 0.0 ? 1 : -1, rayDir.y >= 0.0 ? 1 : -1);
    vec2 invDir = vec2(
      abs(rayDir.x) > 1e-5 ? (1.0 / abs(rayDir.x)) : 1e5,
      abs(rayDir.y) > 1e-5 ? (1.0 / abs(rayDir.y)) : 1e5);
    vec2 nextBoundary = vec2(
      rayDir.x >= 0.0 ? (float(cell.x + 1) - gridPos.x) : (gridPos.x - float(cell.x)),
      rayDir.y >= 0.0 ? (float(cell.y + 1) - gridPos.y) : (gridPos.y - float(cell.y)));
    vec2 tMax = nextBoundary * invDir;

    vec3 transmittance = vec3(1.0);
    vec3 accum = vec3(0.0);
    float t = 0.0;

    for (int i = 0; i < 44; ++i) {
      if (i >= maxDdaSteps || t >= maxDist)
        break;
      if (!isCellInGrid(cell)) {
        if (tileGridOrigin.y + float(cell.y) > undergroundLevel && rayDir.y > 0.0) {
          float wTail = (exp(-t * decayRate) - exp(-maxDist * decayRate)) / decayRate;
          accum += transmittance * wTail;
        }
        break;
      }

      float tNext = min(tMax.x, tMax.y);
      float tEnd = min(tNext, maxDist);
      float segLen = max(tEnd - t, 0.0);

      if (segLen > 1e-4) {
        vec2 midPos = gridPos + rayDir * (t + segLen * 0.5);

        vec4 opt = fetchTileOptical(cell);
        if (opt.a > 0.01) {
          int fgMask = int(fetchTileShape(cell).r * 255.0 + 0.5);
          if (fgMask != 0)
            opt *= evalSlopeMaskCoverage(fract(midPos), fgMask);
        }

        vec3 segAtten = vec3(1.0);
        if (opt.a > 0.72) {
          segAtten = exp(-vec3(3.6) * segLen);
        } else if (opt.a > 0.04) {
          vec3 sigma = opt.rgb * (0.48 * penInv);
          float avgS = (sigma.r + sigma.g + sigma.b) * 0.333333;
          sigma = (ptFeatSpectral != 0) ? mix(vec3(avgS), sigma, disp) : vec3(avgS);
          segAtten = exp(-sigma * (segLen * 0.78));
        }

        vec4 bg = fetchTileBackground(cell);
        if (bg.a > 0.01) {
          int bgMask = int(fetchTileShape(cell).g * 255.0 + 0.5);
          if (bgMask != 0) {
            float cov = evalSlopeMaskCoverage(fract(midPos), bgMask);
            if (cov < 0.99) {
              vec2 luv = fract(midPos);
              ivec2 offX = ivec2(luv.x < 0.5 ? -1 : 1, 0);
              ivec2 offY = ivec2(0, luv.y < 0.5 ? -1 : 1);
              bg = mix(0.5 * (fetchTileBackground(cell + offX) + fetchTileBackground(cell + offY)), bg, cov);
            }
          }
        }

        float bgOp = bg.a;
        float skyOpen = clamp(1.0 - bgOp, 0.0, 1.0);

        if (ptFeatSpectral != 0 && bgOp > 0.05 && bgOp < 0.65) {
          vec3 glassTint = clamp(bg.rgb * 1.45 + 0.15, vec3(0.0), vec3(1.35));
          transmittance = mix(transmittance, transmittance * glassTint, clamp(0.35 * segLen, 0.0, 0.55));
        }

        vec3 midTrans = transmittance * sqrt(segAtten);
        if (skyOpen > 0.02) {
          float w = (exp(-t * decayRate) - exp(-tEnd * decayRate)) / decayRate;
          accum += midTrans * (w * skyOpen);
        }

        transmittance *= segAtten;
        if (max(transmittance.r, max(transmittance.g, transmittance.b)) < 0.015)
          break;
      }

      t = tNext;
      if (tMax.x < tMax.y) {
        tMax.x += invDir.x;
        cell.x += stepDir.x;
      } else {
        tMax.y += invDir.y;
        cell.y += stepDir.y;
      }
    }

    float normBase = 5.83 * lenScale * (0.75 + 0.35 * lenScale);
    accum /= max(normBase, 0.5);

    vec2 wp = worldPos * 0.35;
    float drift1 = sin(wp.x * 1.35 + wp.y * 0.85 + worldTime * 0.14);
    float drift2 = cos(wp.x * 0.65 - wp.y * 1.15 - worldTime * 0.09);
    float modulation = 0.86 + 0.14 * (drift1 * drift2);
    if (localLiquid > 0.08) {
      if (fastShafts) {
        float w1 = sin(wp.x * 2.40 + wp.y * 0.65 + worldTime * 0.55);
        float w2 = cos(wp.x * 5.20 - wp.y * 1.15 - worldTime * 0.85);
        float dappled = 0.62 + 0.45 * clamp(0.5 + 0.5 * (0.62 * w1 + 0.38 * w2), 0.0, 1.0);
        modulation = mix(modulation, dappled * 1.15, localLiquid);
      } else {
        float w1 = sin(wp.x * 2.40 + wp.y * 0.65 + worldTime * 0.55 + sin(wp.y * 0.70 - worldTime * 0.35));
        float w2 = sin(wp.x * 4.80 - wp.y * 1.10 - worldTime * 0.80);
        float w3 = cos(wp.x * 7.60 + wp.y * 1.45 + worldTime * 1.05);
        float dappled = 0.58 + 0.50 * pow(clamp(0.5 + 0.5 * (0.52 * w1 + 0.32 * w2 + 0.16 * w3), 0.0, 1.0), 1.65);
        modulation = mix(modulation, dappled * 1.15, localLiquid);
      }
    }

    vec3 warmDay = vec3(1.12, 1.04, 0.88);
    vec3 warmSunset = vec3(1.48, 0.76, 0.34);
    vec3 coolMoon = vec3(0.45, 0.62, 0.96);
    vec3 tint = mix(mix(coolMoon * 0.32, warmDay, dayF), warmSunset, sunsetF * 0.78);
    vec3 sunEnergy = max(sunColor, environmentLight);

    float timeWeight = mix(0.24, 1.0, max(dayF, sunsetF * 0.90));
    worldShaft = accum * sunEnergy * tint * (shelter * modulation * timeWeight * 0.35 * shaftStrength * envActivity);
  }

  // =========================================================================
  // 2) PASS 1 OF 256-STEP SHADOW-RAY SUN GOD RAYS: CLEAN ANTI-ALIASED OCCLUDER MASK
  // =========================================================================
  // Uses the EXACT SAME 4-tap 3x3 box average as pt_sky_snap.frag + 1:1 texelFetch so sky,
  // clouds, moons, and parallax hills cancel to 0.0000 even while sprinting (zero flicker!),
  // while foreground blocks, background walls, trees, leaves, and entities read cleanly.
  float localOcc = 0.0;
  float sunVis = clamp(sunVisible, 0.0, 1.0);
  if (sunShaftStrength > 0.005 && sunVis > 0.01) {
    // Continuous bilinear foreground + background tile occlusion
    vec2 bp = gridPos - vec2(0.5);
    ivec2 bc0 = ivec2(floor(bp));
    vec2 bf = fract(bp);
    float fg00 = smoothstep(0.25, 0.72, fetchTileOptical(bc0).a);
    float fg10 = smoothstep(0.25, 0.72, fetchTileOptical(bc0 + ivec2(1, 0)).a);
    float fg01 = smoothstep(0.25, 0.72, fetchTileOptical(bc0 + ivec2(0, 1)).a);
    float fg11 = smoothstep(0.25, 0.72, fetchTileOptical(bc0 + ivec2(1, 1)).a);
    float fgOcc = mix(mix(fg00, fg10, bf.x), mix(fg01, fg11, bf.x), bf.y);
    float tileOcc = max(fgOcc, localBgOpacity * 0.92);

    localOcc = tileOcc;
    if (tileOcc < 0.95) {
      vec2 d = 0.75 / max(sceneTextureSize, vec2(1.0));
      vec3 sceneBox = 0.25 * (
          texture(sceneTexture, clamp(fragmentUv + vec2( d.x,  d.y), vec2(0.0), vec2(1.0))).rgb
        + texture(sceneTexture, clamp(fragmentUv + vec2(-d.x,  d.y), vec2(0.0), vec2(1.0))).rgb
        + texture(sceneTexture, clamp(fragmentUv + vec2( d.x, -d.y), vec2(0.0), vec2(1.0))).rgb
        + texture(sceneTexture, clamp(fragmentUv + vec2(-d.x, -d.y), vec2(0.0), vec2(1.0))).rgb);
      vec3 skyBox = texelFetch(skySnapTex, ivec2(gl_FragCoord.xy), 0).rgb;
      float objDiff = length(sceneBox - skyBox);
      float objOcc = smoothstep(0.03, 0.14, objDiff);
      localOcc = max(tileOcc, objOcc * 0.85);
    }
  }

  outColor = vec4(max(worldShaft, vec3(0.0)), localOcc);
}
