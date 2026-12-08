#version 140

#include "/rendering/lib/worldspace.glsl"

uniform sampler2D ptShaftsIn;
uniform float ptSunShafts;
uniform int ptPerfFastShafts;
uniform int ptFeatShafts;

in vec2 fragmentUv;
in vec2 fragmentWorldPosition;

out vec4 outColor;

void main() {
  vec4 pass1 = texture(ptShaftsIn, fragmentUv);
  if (ptFeatShafts == 0 || ptSunShafts <= 0.005 || inSpace || sunVisible <= 0.01 || worldFullbright || !fancyLightingEnabled) {
    outColor = vec4(pass1.rgb, 0.0);
    return;
  }

  // Pass 2 of 256-step gap-free shadow-ray cascade (r = 0.86, 1 - r = 0.14):
  // Integrates 12-16 dense micro-steps across the clean anti-aliased local occluder mask (ptShaftsIn.a)
  // over [0, 0.14] toward sunScreenUv.
  float aspect = worldScreenSize.x / max(worldScreenSize.y, 0.001);
  vec2 toSun = sunScreenUv - fragmentUv;
  float segAspectLen = length(vec2(toSun.x * aspect, toSun.y)) * 0.14;

  float od1 = 0.0;
  if (segAspectLen > 1e-4) {
    int subSteps = (ptPerfFastShafts != 0) ? 12 : 16;
    float invSub = 1.0 / float(subSteps);
    float odSum = 0.0;

    for (int k = 0; k < 16; ++k) {
      if (k >= subSteps)
        break;
      float frac = (float(k) + 0.5) * invSub * 0.14;
      vec2 sUv = fragmentUv + toSun * frac;
      if (sUv.x <= 0.0 || sUv.x >= 1.0 || sUv.y <= 0.0 || sUv.y >= 1.0)
        break;
      odSum += texture(ptShaftsIn, sUv).a;
    }

    od1 = (odSum * invSub) * segAspectLen * 85.0;
  }

  outColor = vec4(pass1.rgb, od1);
}

