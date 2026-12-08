#version 140

#include "/rendering/lib/worldspace.glsl"

uniform sampler2D bgSceneTex;
uniform vec2 bgSceneSize;
uniform float ptSunShafts;
uniform int ptFeatShafts;

in vec2 fragmentUv;
in vec2 fragmentWorldPosition;

out vec4 outColor;

void main() {
  if (ptFeatShafts == 0 || ptSunShafts <= 0.005 || inSpace || sunVisible <= 0.01 || worldFullbright || !fancyLightingEnabled) {
    outColor = vec4(0.0);
    return;
  }
  // Exact 4-tap 3x3 box downsample of PostParallax sky + sun + parallax (matched 1:1 in pt_shafts.frag!)
  vec2 d = 0.75 / max(bgSceneSize, vec2(1.0));
  vec3 skyBox = 0.25 * (
      texture(bgSceneTex, clamp(fragmentUv + vec2( d.x,  d.y), vec2(0.0), vec2(1.0))).rgb
    + texture(bgSceneTex, clamp(fragmentUv + vec2(-d.x,  d.y), vec2(0.0), vec2(1.0))).rgb
    + texture(bgSceneTex, clamp(fragmentUv + vec2( d.x, -d.y), vec2(0.0), vec2(1.0))).rgb
    + texture(bgSceneTex, clamp(fragmentUv + vec2(-d.x, -d.y), vec2(0.0), vec2(1.0))).rgb);
  outColor = vec4(skyBox, 1.0);
}
