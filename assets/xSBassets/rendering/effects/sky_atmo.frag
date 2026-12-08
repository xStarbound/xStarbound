#version 140

#include "/rendering/lib/worldspace.glsl"

uniform sampler2D skySceneTex;
uniform float ptSkyAtmosphere;
uniform float ptHighlightCap;
uniform int ptFeatSky;

in vec2 fragmentUv;
in vec2 fragmentWorldPosition;

out vec4 outColor;

void main() {
  vec4 scene = texture(skySceneTex, fragmentUv);
  if (ptFeatSky == 0) {
    outColor = scene;
    return;
  }

  vec3 color = scene.rgb;

  float aboveGround = smoothstep(undergroundLevel - 16.0, undergroundLevel + 8.0, cameraWorldPosition.y);
  float atmoActive = (inSpace ? 0.0 : 1.0) * clamp(skyAlpha, 0.0, 1.0) * aboveGround * clamp(ptSkyAtmosphere, 0.0, 2.0);
  if (atmoActive <= 0.002) {
    outColor = scene;
    return;
  }

  vec2 uv = fragmentUv;
  float aspect = worldScreenSize.x / max(worldScreenSize.y, 0.001);

  float distToDusk = abs(dayCycle - 2.0);
  float distToDawn = min(dayCycle, 4.0 - dayCycle);
  float sunsetFactor = max(exp(-distToDusk * distToDusk * 2.8), exp(-distToDawn * distToDawn * 3.2));
  float dayFactor = clamp(dayLevel, 0.0, 1.0);
  float nightFactor = clamp(1.0 - dayFactor - sunsetFactor * 0.5, 0.0, 1.0);

  vec2 toSun = uv - sunScreenUv;
  toSun.x *= aspect;
  float sunDist = length(toSun);
  float sunVis = clamp(sunVisible, 0.0, 1.0);

  float horizonBand = pow(clamp(1.0 - uv.y, 0.0, 1.0), 1.85);
  float midBand = exp(-pow((uv.y - 0.36) * 2.8, 2.0));
  float zenithBand = pow(clamp(uv.y, 0.0, 1.0), 1.6);

  if (sunsetFactor > 0.01) {
    float sunSide = clamp(1.0 - sunDist * 0.85, 0.0, 1.0) * sunVis;
    vec3 sunsetHorizon = vec3(1.28, 0.44, 0.14);
    vec3 sunsetRose    = vec3(0.88, 0.28, 0.46);
    vec3 sunsetZenith  = vec3(0.18, 0.16, 0.44);

    vec3 sunsetGrad = sunsetHorizon * horizonBand * (0.65 + 0.70 * sunSide)
                    + sunsetRose    * midBand * 0.55
                    + sunsetZenith  * zenithBand * 0.35;

    float sunGlow = (exp(-sunDist * 3.8) * 0.70 + exp(-sunDist * 11.5) * 0.72) * sunVis;
    vec3 corona = vec3(1.45, 0.78, 0.30) * sunGlow;

    float sMix = clamp(sunsetFactor * 0.58 * atmoActive, 0.0, 0.78);
    color = mix(color, color * 0.45 + sunsetGrad, sMix) + corona * (sunsetFactor * 0.68 * atmoActive);
  }

  if (dayFactor > 0.01) {
    float capT = clamp((clamp(ptHighlightCap, 0.45, 1.60) - 0.50) / 1.00, 0.0, 1.0);
    float skyGlowScale = mix(0.35, 1.25, capT);
    float daySunHalo = (exp(-sunDist * 3.4) * 0.22 + exp(-sunDist * 11.0) * 0.34) * sunVis;
    float airyHorizon = horizonBand * 0.14;
    vec3 warmDaySun = vec3(1.12, 1.06, 0.96);
    vec3 skyTint = max(color, vec3(0.35, 0.55, 0.85));

    vec3 dayGlow = skyTint * airyHorizon + warmDaySun * daySunHalo;
    color = color * (1.0 + 0.05 * skyGlowScale * dayFactor * atmoActive) + dayGlow * (dayFactor * 0.45 * skyGlowScale * atmoActive);
  }

  if (nightFactor > 0.01) {
    float moonHalo = 0.0;
    if (moonVisible > 0.01) {
      vec2 toMoon = uv - moonScreenUv;
      toMoon.x *= aspect;
      float moonDist = length(toMoon);
      moonHalo = exp(-moonDist * 7.0) * 0.16 * clamp(moonVisible, 0.0, 1.0);
    }
    color += vec3(0.28, 0.42, 0.72) * (horizonBand * 0.06 + moonHalo) * (nightFactor * atmoActive);
  }

  outColor = vec4(max(color, vec3(0.0)), scene.a);
}

