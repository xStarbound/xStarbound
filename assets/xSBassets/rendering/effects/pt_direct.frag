#version 140

#include "/rendering/lib/worldspace.glsl"

uniform sampler2D prevDirect;
uniform vec2 prevDirectSize;
uniform sampler2D ptStaticDirect;

uniform float ptSpectralDispersion;
uniform float ptPenetrationScale;
uniform float ptBounceIntensity;
uniform float ptGiReach;
uniform float ptShaftLength;
uniform int ptSimplifiedLighting;
uniform int ptPreventOverlighting;
uniform int ptFeatGI;
uniform int ptFeatBounces;
uniform int ptFeatSpectral;

in vec2 fragmentUv;
in vec2 fragmentWorldPosition;

out vec4 outColor;
out vec4 outColor1;

vec3 fetchPrevDirect(ivec2 prevCell) {
  ivec2 pSize = ivec2(prevDirectSize + vec2(0.5));
  if (prevCell.x < 0 || prevCell.y < 0 || prevCell.x >= pSize.x || prevCell.y >= pSize.y)
    return vec3(0.0);
  return texelFetch(prevDirect, prevCell, 0).rgb;
}

void main() {
  ivec2 cell = ivec2(floor(gl_FragCoord.xy));
  vec2 gridPos = vec2(cell) + vec2(0.5);

  vec4 selfOpt = fetchTileOptical(cell);
  vec4 selfBg  = fetchTileBackground(cell);
  vec4 selfEmit = fetchTileEmission(cell);

  vec2 staticUv = clamp(gridPos / max(tileGridSize, vec2(1.0)), vec2(0.0), vec2(1.0));
  vec3 staticDirect = texture(ptStaticDirect, staticUv).rgb;
  vec3 dynSum = vec3(0.0);
  vec3 dynMax = vec3(0.0);
  vec3 fillSum = vec3(0.0);
  vec3 fillMax = vec3(0.0);
  vec3 particleAccum = vec3(0.0);
  vec3 fillParticle = vec3(0.0);
  int count = min(lightCount, 128);
  bool preventOver = (ptPreventOverlighting != 0);
  bool spectralOn = (ptFeatSpectral != 0);
  float effDisp = spectralOn ? ptSpectralDispersion : -1.0;

  if (ptSimplifiedLighting != 0 && count > 0) {
    int clusterIdx[16];
    float clusterFade[16];
    fetchClusterLights(gridPos, clusterIdx, clusterFade);
    for (int slot = 0; slot < 16; ++slot) {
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
      if (atten * l.intensity < 0.003)
        continue;

      vec3 trans = traceSpectralTransmittance(gridPos, targetPos, effDisp, ptPenetrationScale, 38);
      vec3 contrib = l.color * atten * trans;

      if (l.flags > 2.5) {
        particleAccum = max(particleAccum, contrib) + min(particleAccum, contrib) * 0.25;
        if (slot >= 5)
          fillParticle = max(fillParticle, contrib) + min(fillParticle, contrib) * 0.25;
      } else {
        dynSum += contrib;
        dynMax = max(dynMax, contrib);
        if (slot >= 5) {
          fillSum += contrib;
          fillMax = max(fillMax, contrib);
        }
      }
    }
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
      if (atten * l.intensity < 0.005)
        continue;

      vec3 trans = traceSpectralTransmittance(gridPos, targetPos, effDisp, ptPenetrationScale, 38);
      vec3 contrib = l.color * atten * trans;

      if (l.flags > 2.5) {
        particleAccum = max(particleAccum, contrib) + min(particleAccum, contrib) * 0.25;
      } else {
        dynSum += contrib;
        dynMax = max(dynMax, contrib);
      }
    }
  }

  vec3 dynLight = preventOver ? combineSoftMaxLight(dynMax, dynSum) : dynSum;
  vec3 fillDirect = preventOver ? combineSoftMaxLight(fillMax, fillSum) : fillSum;
  vec3 direct = preventOver
      ? blendAntiOverlight(blendAntiOverlight(staticDirect, dynLight), particleAccum)
      : (staticDirect + dynLight + particleAccum);
  vec3 fillOut = preventOver
      ? blendAntiOverlight(fillDirect, fillParticle)
      : (fillDirect + fillParticle);

  // 2) Sky & diffusing window emitter injection (faster step budget)
  int skySteps = clamp(int(16.0 * clamp(ptShaftLength, 0.5, 2.5) + 0.5), 10, 28);
  vec3 sky = evaluateSkyContribution(gridPos, sunDirection, effDisp, ptPenetrationScale, skySteps);
  float cellWorldY = tileGridOrigin.y + gridPos.y;
  float aboveGround = smoothstep(undergroundLevel - 4.0, undergroundLevel + 2.0, cellWorldY);
  if (aboveGround > 0.01 && selfBg.a < 0.92 && selfOpt.a < 0.70) {
    int bgMask = int(fetchTileShape(cell).g * 255.0 + 0.5);
    float areaWeight = ((bgMask & 15) != 0) ? 0.50 : (((bgMask & 240) != 0) ? 0.82 : 1.0);
    vec3 winTint = (selfBg.a < 0.08 || !spectralOn)
        ? vec3(1.0)
        : mix(vec3(1.0), max(selfBg.rgb, vec3(0.25)), 0.65) * 0.75;
    sky = max(sky, environmentLight * winTint * (0.72 * aboveGround * areaWeight));
  }

  // 3) Tile self-emission
  vec3 emit = selfEmit.rgb * 1.35;

  vec3 baseDirect = preventOver
      ? blendAntiOverlight(blendAntiOverlight(direct, sky), emit)
      : (direct + sky + emit);
  float reachNorm = clamp((ptGiReach - 12.0) / 20.0, 0.0, 1.0);
  float airFeedback = clamp(ptBounceIntensity * mix(0.56, 0.72, reachNorm), 0.0, 0.84);
  float solidFeedback = clamp(ptBounceIntensity * 0.46, 0.0, 0.65);
  float feedbackGain = (selfOpt.a >= 0.70) ? solidFeedback : airFeedback;
  float bounceAtten = preventOver
      ? (1.0 / (1.0 + max(baseDirect.r, max(baseDirect.g, baseDirect.b)) * 0.40))
      : 1.0;
  float effGain = feedbackGain * bounceAtten;

  // 4) Fast 4-neighbor cardinal infinite-bounce GI feedback + wipe-recovery cold start!
  //    When tileGridSize changes by +/-16 tiles while panning the camera, GlFrameBuffer::resize()
  //    clears prevDirect to (0, 0, 0, 1). Valid pt_direct frames write alpha = 0.5 so we can
  //    detect the wipe immediately and seed multiBounce from ptStaticDirect + baseDirect instead
  //    of letting GI plummet to zero for 10+ frames!
  ivec2 originShift = ivec2(round(tileGridOriginDelta));
  vec3 multiBounce = vec3(0.0);
  float bounceW = 0.0;

  if (ptFeatGI != 0 && ptFeatBounces != 0 && ptBounceIntensity > 0.01 && prevDirectSize.x > 1.0 && prevDirectSize.y > 1.0) {
    ivec2 pSize = ivec2(prevDirectSize + vec2(0.5));
    vec4 prevProbe = texelFetch(prevDirect, clamp(cell + originShift, ivec2(0), pSize - ivec2(1)), 0);
    bool prevWiped = (abs(prevProbe.a - 0.5) > 0.15);

    if (prevWiped) {
      if (selfOpt.a >= 0.70) {
        // Never pull open-air radiance into solid blocks on cold-start recovery
        multiBounce = baseDirect * 0.35;
      } else {
        vec2 invGrid = 1.0 / max(tileGridSize, vec2(1.0));
        vec3 airSum = staticDirect;
        float airW = 1.0;
        const vec2 seedOff[4] = vec2[4](
          vec2( 1.5,  0.0), vec2(-1.5,  0.0),
          vec2( 0.0,  1.5), vec2( 0.0, -1.5)
        );
        for (int s = 0; s < 4; ++s) {
          vec2 sp = gridPos + seedOff[s];
          ivec2 sc = ivec2(floor(sp));
          if (isCellInGrid(sc) && fetchTileOptical(sc).a < 0.70) {
            airSum += texture(ptStaticDirect, clamp(sp * invGrid, vec2(0.0), vec2(1.0))).rgb * 0.65;
            airW += 0.65;
          }
        }
        vec3 seedSource = max(baseDirect, (airSum / airW) + sky + emit);
        float steadyScale = 0.55 / max(1.0 - effGain * 0.55, 0.45);
        multiBounce = seedSource * steadyScale;
      }
    } else {
      const ivec2 offsets[8] = ivec2[8](
        ivec2( 1,  0), ivec2(-1,  0), ivec2( 0,  1), ivec2( 0, -1),
        ivec2( 1,  1), ivec2(-1,  1), ivec2( 1, -1), ivec2(-1, -1)
      );
      const float weights[8] = float[8](
        1.0, 1.0, 1.0, 1.0,
        0.70, 0.70, 0.70, 0.70
      );

      for (int k = 0; k < 8; ++k) {
        ivec2 nCell = cell + offsets[k];
        if (!isCellInGrid(nCell))
          continue;
        vec3 prevRad = fetchPrevDirect(nCell + originShift);
        if (max(prevRad.r, max(prevRad.g, prevRad.b)) < 0.002)
          continue;

        vec4 nOpt = fetchTileOptical(nCell);
        vec3 transfer = vec3(1.0);
        if (nOpt.a >= 0.70) {
          vec4 nAlb = fetchTileAlbedo(nCell);
          vec3 s = shapeSpectralAbsorption(nOpt.rgb, nOpt.a, effDisp, ptPenetrationScale);
          vec3 albTint = spectralOn ? nAlb.rgb : vec3(luminance(nAlb.rgb));
          vec3 bounceTint = albTint * (0.36 + 0.48 * nAlb.a);
          vec3 penetrateTint = exp(-s * 0.80) * 0.50;
          transfer = (selfOpt.a >= 0.70) ? penetrateTint : bounceTint;
        } else if (nOpt.a > 0.01) {
          vec4 nAlb = fetchTileAlbedo(nCell);
          vec3 s = shapeSpectralAbsorption(nOpt.rgb, nOpt.a, effDisp, ptPenetrationScale);
          vec3 albTint = spectralOn ? max(nAlb.rgb, vec3(0.25)) : vec3(max(luminance(nAlb.rgb), 0.25));
          transfer = exp(-s * 0.72) * mix(vec3(1.0), albTint, 0.38);
        } else {
          vec4 nBg = fetchTileBackground(nCell);
          vec3 bgTint = (spectralOn && nBg.a > 0.5) ? mix(vec3(1.0), max(nBg.rgb, vec3(0.32)), 0.16) : vec3(1.0);
          transfer = bgTint * 0.94;
        }

        multiBounce += prevRad * transfer * weights[k];
        bounceW += weights[k];
      }

      if (bounceW > 0.0)
        multiBounce /= bounceW;
    }
  }

  vec3 totalRadiance = baseDirect + multiBounce * effGain;

  // Store alpha = 0.5 sentinel so we can detect GlFrameBuffer::resize() clearing prevDirect to (0,0,0,1)
  outColor = vec4(clamp(totalRadiance, vec3(0.0), vec3(10.0)), 0.5);
  outColor1 = vec4(clamp(fillOut, vec3(0.0), vec3(10.0)), 1.0);
}

