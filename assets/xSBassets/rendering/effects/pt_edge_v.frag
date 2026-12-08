#version 140

#include "/rendering/lib/worldspace.glsl"

uniform sampler2D sceneTexture;
uniform vec2 sceneTextureSize;
uniform float ptEdgeBlur;
uniform int ptPerfFastBloom;
uniform int ptFeatBlurs;

in vec2 fragmentUv;
in vec2 fragmentWorldPosition;

out vec4 outColor;

void main() {
  vec4 center = texture(sceneTexture, fragmentUv);
  if (ptFeatBlurs == 0 || ptEdgeBlur <= 0.01) {
    outColor = center;
    return;
  }

  float eb = clamp(ptEdgeBlur, 0.0, 10.0);
  float edgeGrow = clamp(eb / 10.0, 0.0, 1.0);
  float growCurve = pow(edgeGrow, 0.85);

  vec2 centered = (fragmentUv - vec2(0.5)) * vec2(1.75, 2.05);
  float edgeDist = length(centered);
  float edgeStart = mix(0.90, 0.22, growCurve);
  float edgeEnd   = mix(1.44, 0.88, growCurve);
  float edgeMask  = smoothstep(edgeStart, edgeEnd, edgeDist);
  if (edgeMask <= 0.005) {
    outColor = center;
    return;
  }

  float sigma = edgeMask * eb * 0.65 * max(1.0, cameraPixelRatio * 0.38);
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
  float invH = 1.0 / max(sceneTextureSize.y, 1.0);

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
    float dv = offPx * invH;
    accum += (texture(sceneTexture, vec2(fragmentUv.x, clamp(fragmentUv.y + dv, 0.0, 1.0))).rgb
            + texture(sceneTexture, vec2(fragmentUv.x, clamp(fragmentUv.y - dv, 0.0, 1.0))).rgb) * wPair;
    wSum += 2.0 * wPair;
  }

  outColor = vec4(accum / wSum, center.a);
}

