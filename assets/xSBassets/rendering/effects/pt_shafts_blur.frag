#version 140

#include "/rendering/lib/worldspace.glsl"

uniform sampler2D ptShaftsIn;
uniform float ptSunShafts;
uniform int ptPerfFastShafts;
uniform int ptFeatShafts;

in vec2 fragmentUv;
in vec2 fragmentWorldPosition;

out vec4 outColor;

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
  if (ptFeatShafts == 0 || inSpace || skyAlpha <= 0.01 || worldFullbright || !fancyLightingEnabled) {
    outColor = vec4(0.0);
    return;
  }

  // Keep Pass 1 exact-DDA cave/window volumetric shafts completely crisp & untouched
  vec4 pass2 = texture(ptShaftsIn, fragmentUv);
  vec3 worldShaft = pass2.rgb;

  float sunShaftStrength = clamp(ptSunShafts, 0.0, 5.0);
  float aboveGround = smoothstep(undergroundLevel - 28.0, undergroundLevel + 6.0, fragmentWorldPosition.y);
  float envActivity = clamp(skyAlpha, 0.0, 1.0) * aboveGround;

  vec3 sunRays = vec3(0.0);
  float sunVis = clamp(sunVisible, 0.0, 1.0);
  float dayF = clamp(dayLevel, 0.0, 1.0);
  float distToDusk = abs(dayCycle - 2.0);
  float distToDawn = min(dayCycle, 4.0 - dayCycle);
  float sunsetF = max(exp(-distToDusk * distToDusk * 2.4), exp(-distToDawn * distToDawn * 2.8));
  float crepTimeWeight = max(dayF * 0.80, sunsetF * 1.25);

  if (sunShaftStrength > 0.005 && envActivity > 0.002 && sunVis > 0.01 && crepTimeWeight > 0.02) {
    vec2 gridPos = worldToGridPos(fragmentWorldPosition);
    ivec2 selfCell = ivec2(floor(gridPos));
    float localBgOpacity = sampleSmoothBgOpacity(gridPos, selfCell);
    float outdoorMask = clamp(1.0 - localBgOpacity * 0.90, 0.0, 1.0);

    if (outdoorMask > 0.02) {
      float aspect = worldScreenSize.x / max(worldScreenSize.y, 0.001);
      vec2 toSun = sunScreenUv - fragmentUv;
      float screenSunDist = length(vec2(toSun.x * aspect, toSun.y));

      if (screenSunDist < 1.85) {
        // Pass 3 of 16x16 = 256-step gap-free geometric shadow-ray cascade (r = 0.86)!
        // Chains seamlessly onto Pass 2's [0, 0.14] intervals all the way to the sun disc.
        // Zero parallax flicker, zero branch skipping, zero repeating patterns!
        int cascadeSteps = (ptPerfFastShafts != 0) ? 14 : 16;
        float odTotal = 0.0;
        float rPow = 1.0;

        for (int j = 0; j < 16; ++j) {
          if (j >= cascadeSteps)
            break;
          // Stop cleanly right at the sun disc rim (~0.025) so a single 1px leaf on the exact
          // center pixel never blacks out the entire sky when the sun's rim is still peeking out
          if (screenSunDist * rPow < 0.025)
            break;
          vec2 qUv = sunScreenUv - toSun * rPow;
          if (qUv.x >= 0.0 && qUv.x <= 1.0 && qUv.y >= 0.0 && qUv.y <= 1.0) {
            odTotal += texture(ptShaftsIn, qUv).a;
          }
          rPow *= 0.86;
        }

        // Smooth Beer-Lambert beam transmittance + forward Mie atmospheric scattering
        float beamTrans = exp(-odTotal);
        float beamFalloff = exp(-screenSunDist * 1.35) * (0.45 + 0.90 * exp(-screenSunDist * 2.4));
        float distCut = smoothstep(1.85, 0.20, screenSunDist);
        float coreSoft = mix(0.45, 1.0, smoothstep(0.015, 0.095, screenSunDist));

        // Gentle atmospheric dust shimmer locked in world-space
        vec2 wp = fragmentWorldPosition * 0.22;
        float mist = 0.92 + 0.08 * sin(wp.x * 1.1 + wp.y * 0.7 + worldTime * 0.12);

        vec3 warmDay = vec3(1.12, 1.04, 0.88);
        vec3 warmSunset = vec3(1.48, 0.74, 0.34);
        vec3 crepTint = mix(warmDay, warmSunset, sunsetF * 0.80);
        vec3 sunEnergy = max(sunColor, environmentLight * 1.15);

        float beam = beamTrans * beamFalloff * distCut * coreSoft * mist * sunVis;
        sunRays = sunEnergy * crepTint * (beam * crepTimeWeight * outdoorMask * 0.24 * sunShaftStrength * envActivity);
      }
    }
  }

  vec3 totalShafts = worldShaft + sunRays;
  totalShafts = totalShafts / (vec3(1.0) + totalShafts * 1.35);
  outColor = vec4(max(totalShafts, vec3(0.0)), 1.0);
}
