#version 140

#include "/rendering/lib/worldspace.glsl"

uniform sampler2D ptDirectTex;
uniform vec2 ptDirectSize;
uniform sampler2D ptDirectFill;
uniform vec2 ptDirectFillSize;
uniform sampler2D ptStaticDirect;

uniform float ptRayCount;
uniform float ptBounceIntensity;
uniform float ptGiReach;
uniform float ptShaftLength;
uniform float ptSpectralDispersion;
uniform float ptPenetrationScale;
uniform float ptTranslucencyGlow;
uniform float ptSoftShadowScale;
uniform float ptWindowDiffusion;
uniform int ptSimplifiedLighting;
uniform int ptPreventOverlighting;
uniform int ptPerfFastTracing;
uniform int ptFeatGI;
uniform int ptFeatBounces;
uniform int ptFeatSpectral;

in vec2 fragmentUv;
in vec2 fragmentWorldPosition;

out vec4 outColor;

vec3 sampleDirectCache(ivec2 cell) {
  ivec2 maxC = max(ivec2(0), ivec2(ptDirectSize + vec2(0.5)) - ivec2(1));
  return texelFetch(ptDirectTex, clamp(cell, ivec2(0), maxC), 0).rgb;
}

void main() {
  vec2 worldPos = fragmentWorldPosition;
  vec2 gridPos = worldToGridPos(worldPos);
  ivec2 selfCell = ivec2(floor(gridPos));

  vec4 selfOpt = fetchSlopedOpticalAt(gridPos);
  vec4 selfEmit = fetchTileEmission(selfCell);

  bool inSolid = selfOpt.a >= 0.70;
  bool inTranslucent = (selfOpt.a > 0.01 && selfOpt.a < 0.70);
  vec2 surfNormal = inSolid ? estimateSurfaceNormal(selfCell) : vec2(0.0, 1.0);
  bool fastTrace = (ptPerfFastTracing != 0);
  bool spectralOn = (ptFeatSpectral != 0);
  float effDisp = spectralOn ? ptSpectralDispersion : -1.0;

  vec2 worldSeed = mod(floor(worldPos * 2.0), 256.0);
  int cyclicFrame = frameIndex & 3;
  float ign = interleavedGradientNoise(worldSeed, cyclicFrame);
  float halton4 = (cyclicFrame == 0) ? 0.125 : ((cyclicFrame == 1) ? 0.625 : ((cyclicFrame == 2) ? 0.375 : 0.875));

  // =========================================================================
  // 1) DIRECT LIGHTS: CACHED STATIC LIGHTS + LIVE DYNAMIC LIGHTS
  // =========================================================================
  vec2 staticUv = clamp(gridPos / max(tileGridSize, vec2(1.0)), vec2(0.0), vec2(1.0));
  vec3 staticDirect = texture(ptStaticDirect, staticUv).rgb;
  vec3 dynSum = vec3(0.0);
  vec3 dynMax = vec3(0.0);
  vec3 particleLight = vec3(0.0);
  int count = min(lightCount, 128);
  bool preventOver = (ptPreventOverlighting != 0);
  float attenCutoff = fastTrace ? 0.005 : 0.0035;

  if (ptSimplifiedLighting != 0 && count > 0) {
    int clusterIdx[5];
    float clusterFade[5];
    ivec2 clusterCoord;
    fetchClusterHeroLights(gridPos, clusterIdx, clusterFade, clusterCoord);
    for (int slot = 0; slot < 5; ++slot) {
      int idx = clusterIdx[slot];
      if (idx < 0 || idx >= count)
        break;
      float edgeFade = clusterFade[slot];
      if (edgeFade <= 0.001)
        continue;

      WorldLight l = fetchWorldLight(idx);
      vec2 targetPos;
      float areaW;
      resolveAreaLightTarget(l, gridPos, targetPos, areaW);
      vec2 toLight = targetPos - gridPos;
      float distSq = dot(toLight, toLight);
      if (distSq >= l.radius * l.radius)
        continue;

      float dist = sqrt(distSq);
      float atten = computeLightAttenuation(l, toLight, dist, distSq) * areaW * edgeFade;
      if (atten * l.intensity < attenCutoff)
        continue;

      vec3 trans;
      if (!fastTrace && slot < 3 && l.flags < 2.5 && ptSoftShadowScale > 0.05 && dist > 0.45) {
        vec2 lightDir = toLight / max(dist, 1e-4);
        vec2 perpDir = vec2(-lightDir.y, lightDir.x);
        float penRad = min(l.emitterRadius * 0.55 * ptSoftShadowScale, dist * 0.35);
        vec3 tA = traceSpectralTransmittance(gridPos, targetPos + perpDir * penRad, effDisp, ptPenetrationScale, 36);
        vec3 tB = traceSpectralTransmittance(gridPos, targetPos - perpDir * penRad, effDisp, ptPenetrationScale, 36);
        trans = 0.5 * (tA + tB);
      } else {
        trans = traceSpectralTransmittance(gridPos, targetPos, effDisp, ptPenetrationScale, 36);
      }

      float ndl = 1.0;
      if (inSolid && dist > 0.05) {
        vec2 lightDir = toLight / dist;
        ndl = mix(0.80, 1.12, clamp(dot(surfNormal, lightDir) * 0.5 + 0.5, 0.0, 1.0));
      }

      vec3 contrib = l.color * (atten * ndl) * trans;
      if (l.flags > 2.5) {
        particleLight = max(particleLight, contrib) + min(particleLight, contrib) * 0.25;
      } else {
        dynSum += contrib;
        dynMax = max(dynMax, contrib);
      }
    }

    vec3 dynLight = preventOver ? combineSoftMaxLight(dynMax, dynSum) : dynSum;
    if (clusterIdx[4] >= 0) {
      vec2 fillUv = clamp(gridPos / max(ptDirectFillSize, vec2(1.0)), vec2(0.0), vec2(1.0));
      vec3 fillVal = texture(ptDirectFill, fillUv).rgb;
      dynLight = preventOver ? blendAntiOverlight(dynLight, fillVal) : (dynLight + fillVal);
    }
    dynSum = dynLight;
    dynMax = dynLight;
  } else {
    for (int i = 0; i < count; ++i) {
      WorldLight l = fetchWorldLight(i);
      vec2 targetPos;
      float areaW;
      resolveAreaLightTarget(l, gridPos, targetPos, areaW);
      vec2 toLight = targetPos - gridPos;
      float distSq = dot(toLight, toLight);
      if (distSq >= l.radius * l.radius)
        continue;

      float dist = sqrt(distSq);
      float atten = computeLightAttenuation(l, toLight, dist, distSq) * areaW;
      if (atten * l.intensity < attenCutoff)
        continue;

      vec3 trans;
      if (!fastTrace && l.flags < 2.5 && ptSoftShadowScale > 0.05 && dist > 0.45) {
        vec2 lightDir = toLight / max(dist, 1e-4);
        vec2 perpDir = vec2(-lightDir.y, lightDir.x);
        float penRad = min(l.emitterRadius * 0.55 * ptSoftShadowScale, dist * 0.35);
        vec3 tA = traceSpectralTransmittance(gridPos, targetPos + perpDir * penRad, effDisp, ptPenetrationScale, 36);
        vec3 tB = traceSpectralTransmittance(gridPos, targetPos - perpDir * penRad, effDisp, ptPenetrationScale, 36);
        trans = 0.5 * (tA + tB);
      } else {
        trans = traceSpectralTransmittance(gridPos, targetPos, effDisp, ptPenetrationScale, 36);
      }

      float ndl = 1.0;
      if (inSolid && dist > 0.05) {
        vec2 lightDir = toLight / dist;
        ndl = mix(0.80, 1.12, clamp(dot(surfNormal, lightDir) * 0.5 + 0.5, 0.0, 1.0));
      }

      vec3 contrib = l.color * (atten * ndl) * trans;
      if (l.flags > 2.5) {
        particleLight = max(particleLight, contrib) + min(particleLight, contrib) * 0.25;
      } else {
        dynSum += contrib;
        dynMax = max(dynMax, contrib);
      }
    }
  }
  vec3 dynResolved = preventOver ? combineSoftMaxLight(dynMax, dynSum) : dynSum;
  vec3 directLight = preventOver
      ? blendAntiOverlight(blendAntiOverlight(staticDirect, dynResolved), particleLight)
      : (staticDirect + dynResolved + particleLight);

  // =========================================================================
  // 2) DIFFUSED ANGLED SUNLIGHT / MOONLIGHT (Hoisted localSky always lossless!)
  // =========================================================================
  vec3 skyLight = vec3(0.0);
  float worldY = tileGridOrigin.y + gridPos.y;
  float aboveGround = smoothstep(undergroundLevel - 5.0, undergroundLevel + 2.0, worldY);
  vec3 envLum = environmentLight + sunColor;
  if (aboveGround > 0.001 && max(envLum.r, max(envLum.g, envLum.b)) > 0.002) {
    vec3 localSky = evaluateLocalSkyFill(gridPos, selfOpt, effDisp, ptPenetrationScale);
    if (fastTrace) {
      float halfSpread = (0.16 + 0.14 * clamp(ptWindowDiffusion, 0.0, 2.0)) * max(0.35, ptSoftShadowScale);
      float tinyJitter = (halton4 - 0.5) * (halfSpread * 0.28);
      int skyFanSteps = clamp(int(14.0 * clamp(ptShaftLength, 0.5, 2.5) + 0.5), 10, 24);
      vec3 sunAccum = vec3(0.0);
      for (int s = 0; s < 2; ++s) {
        float a = ((s == 0) ? -0.65 : 0.65) * halfSpread + tinyJitter;
        float cs = cos(a);
        float sn = sin(a);
        vec2 sDir = vec2(sunDirection.x * cs - sunDirection.y * sn,
                         sunDirection.x * sn + sunDirection.y * cs);
        sunAccum += evaluateDirectionalSunRay(gridPos, sDir, effDisp, ptPenetrationScale, skyFanSteps);
      }
      skyLight = (localSky + sunAccum * 0.5) * aboveGround;
    } else {
      float halfSpread = (0.18 + 0.16 * clamp(ptWindowDiffusion, 0.0, 2.0)) * max(0.35, ptSoftShadowScale);
      float tinyJitter = (halton4 - 0.5) * (halfSpread * 0.18);
      int skyFanSteps = clamp(int(20.0 * clamp(ptShaftLength, 0.5, 2.5) + 0.5), 14, 40);
      const float fanOff[3] = float[3](-1.0, 0.0, 1.0);
      const float fanW[3]   = float[3](0.275, 0.45, 0.275);
      vec3 sunAccum = vec3(0.0);
      for (int s = 0; s < 3; ++s) {
        float a = fanOff[s] * halfSpread + tinyJitter;
        float cs = cos(a);
        float sn = sin(a);
        vec2 sDir = vec2(sunDirection.x * cs - sunDirection.y * sn,
                         sunDirection.x * sn + sunDirection.y * cs);
        sunAccum += evaluateDirectionalSunRay(gridPos, sDir, effDisp, ptPenetrationScale, skyFanSteps) * fanW[s];
      }
      skyLight = (localSky + sunAccum) * aboveGround;
    }
  }

  // =========================================================================
  // 3) MULTI-BOUNCE PATH-TRACED GI (Lazy-Fetch DDA always lossless!)
  // =========================================================================
  vec3 indirectLight = vec3(0.0);
  int numRays = fastTrace
      ? clamp(int(ptRayCount * 0.84 + 0.5), 4, 18)
      : clamp(int(ptRayCount + 0.5), 4, 24);
  float stratumStep = TWO_PI / float(numRays);
  float baseAngle = (ign * 0.35 + halton4 * 0.65) * stratumStep;

  int giMaxSteps = fastTrace
      ? clamp(int(ptGiReach + 0.5), 12, 26)
      : clamp(int(ptGiReach + 0.5), 12, 32);
  float giMaxDist = float(giMaxSteps);
  float minT = fastTrace ? 0.03 : 0.014;

  bool giOn = (ptFeatGI != 0);
  bool bouncesOn = (ptFeatBounces != 0);

  if (giOn && ptBounceIntensity > 0.01) {
    for (int r = 0; r < 24; ++r) {
      if (r >= numRays)
        break;

      float angle = baseAngle + float(r) * stratumStep;
      vec2 rayDir = vec2(cos(angle), sin(angle));

      ivec2 cell = selfCell;
      ivec2 stepDir = ivec2(rayDir.x >= 0.0 ? 1 : -1, rayDir.y >= 0.0 ? 1 : -1);
      vec2 invDir = vec2(
          abs(rayDir.x) > 1e-6 ? (1.0 / abs(rayDir.x)) : 1e6,
          abs(rayDir.y) > 1e-6 ? (1.0 / abs(rayDir.y)) : 1e6);
      vec2 nextBoundary = vec2(
          rayDir.x >= 0.0 ? (float(cell.x + 1) - gridPos.x) : (gridPos.x - float(cell.x)),
          rayDir.y >= 0.0 ? (float(cell.y + 1) - gridPos.y) : (gridPos.y - float(cell.y)));
      vec2 tMax = nextBoundary * invDir;

      vec3 T = vec3(1.0);
      vec3 rayRadi = vec3(0.0);
      float t = 0.0;
      ivec2 prevCell = cell;
      bool hitSkyWindow = false;
      bool hitSolidWall = false;

      for (int stepIdx = 0; stepIdx < 32; ++stepIdx) {
        if (stepIdx >= giMaxSteps)
          break;
        float tNext = min(tMax.x, tMax.y);
        float segLen = max(tNext - t, 0.0);
        if (!isCellInGrid(cell)) {
          if (tileGridOrigin.y + float(cell.y) > undergroundLevel && rayDir.y > -0.1) {
            rayRadi += T * environmentLight * 0.52;
          }
          break;
        }

        vec4 opt = fetchTileOptical(cell);
        if (opt.a > 0.01) {
          int fgMask = int(fetchTileShape(cell).r * 255.0 + 0.5);
          if (fgMask != 0) {
            vec2 midPos = gridPos + rayDir * (t + segLen * 0.5);
            opt *= evalSlopeMaskCoverage(fract(midPos), fgMask);
          }
        }

        if (stepIdx > 0 && (!fastTrace || stepIdx <= 4 || (stepIdx & 1) == 1)) {
          vec4 emit = fetchTileEmission(cell);
          if (max(emit.r, max(emit.g, emit.b)) > 0.008) {
            float distFade = 1.0 / (1.0 + t * 0.14);
            float emitW = (!fastTrace || stepIdx <= 4) ? 1.25 : 2.25;
            rayRadi += T * emit.rgb * min(segLen, 1.0) * (emitW * distFade);
          }
        }

        if (opt.a >= 0.70) {
          vec3 sigma = shapeSpectralAbsorption(opt.rgb, opt.a, effDisp, ptPenetrationScale);

          if (stepIdx == 0) {
            float entryFactor = 0.14 + 0.34 * clamp(segLen, 0.0, 1.0);
            T *= exp(-sigma * (segLen * entryFactor));
          } else {
            hitSolidWall = true;
            if (!bouncesOn)
              break;
            vec4 alb = fetchTileAlbedo(cell);
            vec3 hitAlbedo = spectralOn ? max(alb.rgb, vec3(0.06)) : vec3(max(luminance(alb.rgb), 0.06));
            float refl = 0.44 + 0.76 * alb.a;
            vec3 faceRad = max(sampleDirectCache(cell), sampleDirectCache(prevCell) * 0.90);
            float distAtten = 1.0 / (1.0 + t * 0.06);
            rayRadi += T * hitAlbedo * refl * faceRad * distAtten;

            T *= exp(-sigma * segLen);
            if (fastTrace && max(T.r, max(T.g, T.b)) < 0.08)
              break;
          }
        } else if (opt.a > 0.01) {
          vec3 sigma = shapeSpectralAbsorption(opt.rgb, opt.a, effDisp, ptPenetrationScale);
          float entryScale = (stepIdx == 0) ? 0.40 : 1.0;
          vec3 stepT = exp(-sigma * (segLen * entryScale));

          if (bouncesOn) {
            vec4 alb = fetchTileAlbedo(cell);
            vec3 mediumTint = spectralOn ? max(alb.rgb, vec3(0.18)) : vec3(max(luminance(alb.rgb), 0.18));
            vec3 mediumRad = sampleDirectCache(cell);
            vec3 absorbedFraction = max(vec3(1.0) - stepT, vec3(0.0));
            float scatterFactor = (opt.a > 0.25) ? (0.50 + 0.55 * alb.a) : (0.35 + 0.45 * alb.a);
            float distAtten = 1.0 / (1.0 + t * 0.075);

            rayRadi += T * mediumTint * mediumRad * absorbedFraction * (scatterFactor * distAtten * ptTranslucencyGlow);
          }
          T *= stepT;
        } else {
          if (stepIdx > 0) {
            float cellWorldY = tileGridOrigin.y + float(cell.y);
            bool needSkyCheck = (!hitSkyWindow && cellWorldY > undergroundLevel);
            bool doBgSample = bouncesOn && (!fastTrace || (stepIdx & 1) == 1);
            if (needSkyCheck || doBgSample) {
              vec4 bg = fastTrace
                  ? fetchTileBackground(cell)
                  : fetchSlopedBackgroundAt(gridPos + rayDir * (t + segLen * 0.5));
              if (needSkyCheck && bg.a < 0.92) {
                hitSkyWindow = true;
                bool isGlassWin = bg.a > 0.08;
                vec3 winTint = (isGlassWin && spectralOn)
                    ? mix(vec3(1.0), max(bg.rgb, vec3(0.22)), 0.65) * 0.78
                    : (isGlassWin ? vec3(0.78) : vec3(1.0));
                float skyDistAtten = exp(-t * 0.075) / (1.0 + t * 0.08);
                float diffBoost = 0.55 + 0.45 * clamp(ptWindowDiffusion, 0.0, 2.0);
                rayRadi += T * environmentLight * winTint * (skyDistAtten * diffBoost);
              } else if (doBgSample && bg.a >= 0.5) {
                vec3 bgRad = sampleDirectCache(cell);
                float bgDistAtten = 1.0 / (1.0 + t * 0.12);
                float bgW = fastTrace ? 0.19 : 0.095;
                vec3 bgColor = spectralOn ? max(bg.rgb, vec3(0.18)) : vec3(max(luminance(bg.rgb), 0.18));
                rayRadi += T * bgColor * bgRad * (bgW * segLen * bgDistAtten);
              }
            }
          }
          T *= max(vec3(0.0), vec3(1.0) - vec3(0.014, 0.015, 0.017) * segLen);
        }

        if (max(T.r, max(T.g, T.b)) < minT)
          break;

        prevCell = cell;
        t = tNext;
        if (t > giMaxDist)
          break;

        if (tMax.x < tMax.y) {
          tMax.x += invDir.x;
          cell.x += stepDir.x;
        } else {
          tMax.y += invDir.y;
          cell.y += stepDir.y;
        }
      }

      if (bouncesOn && !hitSolidWall && !hitSkyWindow && isCellInGrid(prevCell)) {
        vec3 farRad = sampleDirectCache(prevCell);
        rayRadi += T * farRad * 0.48;
      }

      indirectLight += min(rayRadi, vec3(4.5));
    }

    indirectLight = (indirectLight / float(numRays)) * (0.90 * ptBounceIntensity);
  }

  // =========================================================================
  // 4) LOCAL SELF-EMISSION & TRANSLUCENT INTERNAL GLOW
  // =========================================================================
  vec3 localEmission = selfEmit.rgb * 1.15;
  if (inTranslucent && ptTranslucencyGlow > 0.01) {
    vec4 selfAlb = fetchTileAlbedo(selfCell);
    vec3 internalScatter = max(selfAlb.rgb, vec3(0.22)) * (directLight + skyLight + indirectLight) * (0.18 * selfAlb.a * ptTranslucencyGlow);
    indirectLight += internalScatter;
  }

  vec3 baseDirect = preventOver
      ? blendAntiOverlight(blendAntiOverlight(directLight, skyLight), localEmission)
      : (directLight + skyLight + localEmission);
  float indirectScale = preventOver
      ? (1.0 / (1.0 + max(baseDirect.r, max(baseDirect.g, baseDirect.b)) * 0.45))
      : 1.0;
  vec3 totalLight = baseDirect + indirectLight * indirectScale;

  outColor = vec4(clamp(totalLight, vec3(0.0), vec3(12.0)), selfOpt.a);
}
