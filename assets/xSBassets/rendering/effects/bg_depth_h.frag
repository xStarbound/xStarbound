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

bool isCellOpaqueWall(ivec2 c) {
  if (!isCellInGrid(c))
    return false;
  vec4 shape = fetchTileShape(c);
  return (fetchTileBackground(c).a >= 0.95 && shape.g < 0.002)
      || (fetchTileOptical(c).a >= 0.70 && shape.r < 0.002);
}

void main() {
  vec4 center = texture(bgSceneTex, fragmentUv);
  if (ptFeatBlurs == 0 || ptDepthBlur <= 0.01) {
    outColor = center;
    return;
  }

  // Lossless occlusion cull with 1-tile vertical margin so vertical pass never reads unblurred hidden pixels
  if (fancyLightingEnabled && tileGridSize.x > 1.0 && tileGridSize.y > 1.0) {
    ivec2 cell = ivec2(floor(worldToGridPos(fragmentWorldPosition)));
    if (isCellOpaqueWall(cell) && isCellOpaqueWall(cell + ivec2(0, 1)) && isCellOpaqueWall(cell + ivec2(0, -1))) {
      outColor = center;
      return;
    }
  }

  float depthVal = clamp(ptDepthBlur, 0.0, 10.0);
  float sigma = depthVal * 0.72 * max(1.0, cameraPixelRatio * 0.42);
  if (sigma < 0.20) {
    outColor = center;
    return;
  }

  int maxPairs = (ptPerfFastBloom != 0) ? 5 : 6;
  int pairs = (sigma <= 1.8) ? 2 : ((sigma <= 3.6) ? 4 : maxPairs);
  float maxReach = float(pairs * 2);
  float stepPx = max(1.0, (sigma * 2.75) / maxReach);
  float sigSteps = max(sigma / stepPx, 0.35);
  float invTwoSig2 = 0.5 / (sigSteps * sigSteps);
  float invW = 1.0 / max(bgSceneSize.x, 1.0);

  vec3 accum = center.rgb;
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
    float du = offPx * invW;
    accum += (texture(bgSceneTex, vec2(clamp(fragmentUv.x + du, 0.0, 1.0), fragmentUv.y)).rgb
            + texture(bgSceneTex, vec2(clamp(fragmentUv.x - du, 0.0, 1.0), fragmentUv.y)).rgb) * wPair;
    wSum += 2.0 * wPair;
  }

  outColor = vec4(accum / wSum, center.a);
}

