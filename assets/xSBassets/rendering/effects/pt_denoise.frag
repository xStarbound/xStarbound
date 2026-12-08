#version 140

#include "/rendering/lib/worldspace.glsl"

uniform sampler2D ptTemporalTex;
uniform vec2 ptTemporalSize;

uniform float ptDenoiseStrength;
uniform int ptPerfFastDenoise;

in vec2 fragmentUv;
in vec2 fragmentWorldPosition;

out vec4 outColor;

void main() {
  vec4 centerSample = texture(ptTemporalTex, fragmentUv);
  if (ptDenoiseStrength <= 0.01) {
    outColor = vec4(centerSample.rgb, 1.0);
    return;
  }

  bool fastDenoise = (ptPerfFastDenoise != 0);
  vec2 texel = 1.0 / max(ptTemporalSize, vec2(1.0));
  vec2 worldStepPerTexel = worldScreenSize * texel;
  vec2 centerGridPos = worldToGridPos(fragmentWorldPosition);

  vec4 centerOpt = fetchSlopedOpticalAt(centerGridPos);
  float centerOptA = centerOpt.a;
  float centerBgA = fastDenoise
      ? fetchTileBackground(ivec2(floor(centerGridPos))).a
      : fetchSlopedBackgroundAt(centerGridPos).a;
  float centerLum = luminance(centerSample.rgb);

  vec3 accum = centerSample.rgb;
  float wSum = 1.0;
  bool centerOpaque = centerOptA >= 0.70;
  float lumWeightScale = 3.2 / max(ptDenoiseStrength, 0.25);

  if (fastDenoise) {
    // Fast 8-tap à-trous cross-bilateral filter with exact sloped optical edge-stopping
    const vec2 offsets[8] = vec2[8](
      vec2( 1.0,  0.0), vec2(-1.0,  0.0), vec2( 0.0,  1.0), vec2( 0.0, -1.0),
      vec2( 1.85, 1.85), vec2(-1.85, 1.85), vec2( 1.85, -1.85), vec2(-1.85, -1.85)
    );
    const float spatialW[8] = float[8](
      0.85, 0.85, 0.85, 0.85,
      0.52, 0.52, 0.52, 0.52
    );

    float radius = mix(0.75, 1.80, clamp(ptDenoiseStrength, 0.0, 1.5) / 1.5);
    for (int i = 0; i < 8; ++i) {
      vec2 off = offsets[i] * radius;
      vec2 uv = clamp(fragmentUv + off * texel, vec2(0.0), vec2(1.0));
      vec3 sRgb = texture(ptTemporalTex, uv).rgb;

      vec2 sampleGridPos = centerGridPos + off * worldStepPerTexel;
      float sOptA = fetchSlopedOpticalAt(sampleGridPos).a;
      bool sampleOpaque = sOptA >= 0.70;

      float opticalEdge = 1.0;
      if (centerOpaque != sampleOpaque) {
        float maxClass = max(centerOptA, sOptA);
        opticalEdge = mix(0.18, 0.04, clamp((maxClass - 0.70) / 0.25, 0.0, 1.0));
      }

      float sampleBgA = fetchTileBackground(ivec2(floor(sampleGridPos))).a;
      float bgDiff = abs(centerBgA - sampleBgA);
      opticalEdge *= mix(1.0, 0.45, smoothstep(0.35, 0.85, bgDiff));

      float sLum = luminance(sRgb);
      float lumDiff = abs(centerLum - sLum) / (0.24 + max(centerLum, sLum));
      float lumEdge = exp(-(lumDiff * lumDiff) * lumWeightScale);

      float w = spatialW[i] * opticalEdge * lumEdge;
      accum += sRgb * w;
      wSum += w;
    }
  } else {
    // Original 12-tap wide à-trous cross-bilateral filter with sloped background check
    const vec2 offsets[12] = vec2[12](
      vec2( 1.0,  0.0), vec2(-1.0,  0.0), vec2( 0.0,  1.0), vec2( 0.0, -1.0),
      vec2( 1.0,  1.0), vec2(-1.0,  1.0), vec2( 1.0, -1.0), vec2(-1.0, -1.0),
      vec2( 2.2,  0.0), vec2(-2.2,  0.0), vec2( 0.0,  2.2), vec2( 0.0, -2.2)
    );
    const float spatialW[12] = float[12](
      0.85, 0.85, 0.85, 0.85,
      0.62, 0.62, 0.62, 0.62,
      0.38, 0.38, 0.38, 0.38
    );

    float radius = mix(0.75, 1.85, clamp(ptDenoiseStrength, 0.0, 1.5) / 1.5);
    for (int i = 0; i < 12; ++i) {
      vec2 off = offsets[i] * radius;
      vec2 uv = clamp(fragmentUv + off * texel, vec2(0.0), vec2(1.0));
      vec3 sRgb = texture(ptTemporalTex, uv).rgb;

      vec2 sampleGridPos = centerGridPos + off * worldStepPerTexel;
      float sOptA = fetchSlopedOpticalAt(sampleGridPos).a;
      bool sampleOpaque = sOptA >= 0.70;

      float opticalEdge = 1.0;
      if (centerOpaque != sampleOpaque) {
        float maxClass = max(centerOptA, sOptA);
        opticalEdge = mix(0.18, 0.04, clamp((maxClass - 0.70) / 0.25, 0.0, 1.0));
      }

      float sampleBgA = fetchSlopedBackgroundAt(sampleGridPos).a;
      float bgDiff = abs(centerBgA - sampleBgA);
      opticalEdge *= mix(1.0, 0.45, smoothstep(0.35, 0.85, bgDiff));

      float sLum = luminance(sRgb);
      float lumDiff = abs(centerLum - sLum) / (0.24 + max(centerLum, sLum));
      float lumEdge = exp(-(lumDiff * lumDiff) * lumWeightScale);

      float w = spatialW[i] * opticalEdge * lumEdge;
      accum += sRgb * w;
      wSum += w;
    }
  }

  vec3 denoised = accum / max(wSum, 1e-4);
  outColor = vec4(max(denoised, vec3(0.0)), 1.0);
}
