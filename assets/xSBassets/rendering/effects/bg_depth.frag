#version 140

#include "/rendering/lib/worldspace.glsl"

uniform sampler2D bgSceneTex;
uniform vec2 bgSceneSize;
uniform float ptDepthBlur;
uniform int ptPerfFastBloom;
uniform int ptFeatBlurs;

in vec2 fragmentUv;
in vec2 fragmentWorldPosition;

out vec4 outColor;

void main() {
  vec4 center = texture(bgSceneTex, fragmentUv);
  if (ptFeatBlurs == 0 || ptDepthBlur <= 0.01) {
    outColor = center;
    return;
  }

  // Always-on lossless occlusion cull: skip vertical pass behind opaque non-sloped walls & blocks
  if (fancyLightingEnabled && tileGridSize.x > 1.0 && tileGridSize.y > 1.0) {
    ivec2 cell = ivec2(floor(worldToGridPos(fragmentWorldPosition)));
    if (isCellInGrid(cell)) {
      vec4 shape = fetchTileShape(cell);
      bool solidBg = (fetchTileBackground(cell).a >= 0.95 && shape.g < 0.002);
      bool solidFg = (fetchTileOptical(cell).a >= 0.70 && shape.r < 0.002);
      if (solidBg || solidFg) {
        outColor = center;
        return;
      }
    }
  }

  float depthVal = clamp(ptDepthBlur, 0.0, 10.0);
  float sigma = depthVal * 0.72 * max(1.0, cameraPixelRatio * 0.42);
  vec3 accum = center.rgb;

  if (sigma >= 0.20) {
    int maxPairs = (ptPerfFastBloom != 0) ? 5 : 6;
    int pairs = (sigma <= 1.8) ? 2 : ((sigma <= 3.6) ? 4 : maxPairs);
    float maxReach = float(pairs * 2);
    float stepPx = max(1.0, (sigma * 2.75) / maxReach);
    float sigSteps = max(sigma / stepPx, 0.35);
    float invTwoSig2 = 0.5 / (sigSteps * sigSteps);
    float invH = 1.0 / max(bgSceneSize.y, 1.0);

    float wSum = 1.0;
    for (int p = 0; p < 6; ++p) {
      if (p >= pairs)
        break;
      float kA = float(p * 2 + 1);
      float kB = kA + 1.0;
      float wA = exp(-(kA * kA) * invTwoSig2);
      float wB = exp(-(kB * kB) * invTwoSig2);
      float wPair = wA + wB;
      if (wPair < 0.0005)
        break;
      float offPx = ((kA * wA + kB * wB) / wPair) * stepPx;
      float dv = offPx * invH;
      accum += (texture(bgSceneTex, vec2(fragmentUv.x, clamp(fragmentUv.y + dv, 0.0, 1.0))).rgb
              + texture(bgSceneTex, vec2(fragmentUv.x, clamp(fragmentUv.y - dv, 0.0, 1.0))).rgb) * wPair;
      wSum += 2.0 * wPair;
    }
    accum /= wSum;
  }

  float aboveGround = smoothstep(undergroundLevel - 6.0, undergroundLevel + 6.0, fragmentWorldPosition.y);
  if (!inSpace && aboveGround > 0.01) {
    float distToDusk = abs(dayCycle - 2.0);
    float distToDawn = min(dayCycle, 4.0 - dayCycle);
    float sunsetFactor = max(exp(-distToDusk * distToDusk * 2.5), exp(-distToDawn * distToDawn * 2.8));
    vec3 hazeColor = mix(environmentLight * 0.95 + vec3(0.05, 0.09, 0.16), vec3(1.05, 0.52, 0.28), sunsetFactor * 0.65);
    float hazeStrength = clamp(0.06 * min(depthVal, 3.0) * aboveGround * skyAlpha, 0.0, 0.18);
    accum = mix(accum, hazeColor, hazeStrength);
  }

  outColor = vec4(accum, center.a);
}
