#version 140

// Draws the cached unlit background tiles (premultiplied alpha) and applies the classic light map.
// The sampling functions must stay identical to the ones in world.frag.

uniform sampler2D cacheTex;
uniform vec2 lightMapSize;
uniform sampler2D lightMap;
uniform sampler2D tileLightMap;
uniform bool hasTileLightMap;
uniform bool fastLightMap;
uniform float lightMapMultiplier;

in vec2 fragmentUv;
in vec2 fragmentLightMapCoordinate;

out vec4 outColor;

vec4 cubic(float v) {
  vec4 n = vec4(1.0, 2.0, 3.0, 4.0) - v;
  vec4 s = n * n * n;
  float x = s.x;
  float y = s.y - 4.0 * s.x;
  float z = s.z - 4.0 * s.y + 6.0 * s.x;
  float w = 6.0 - x - y - z;
  return vec4(x, y, z, w);
}

vec4 bicubicSample(sampler2D tex, vec2 texcoord, vec2 texscale) {
  texcoord = texcoord - vec2(0.5, 0.5);

  float fx = fract(texcoord.x);
  float fy = fract(texcoord.y);
  texcoord.x -= fx;
  texcoord.y -= fy;

  vec4 xcubic = cubic(fx);
  vec4 ycubic = cubic(fy);

  vec4 c = vec4(texcoord.x - 0.5, texcoord.x + 1.5, texcoord.y - 0.5, texcoord.y + 1.5);
  vec4 s = vec4(xcubic.x + xcubic.y, xcubic.z + xcubic.w, ycubic.x + ycubic.y, ycubic.z + ycubic.w);
  vec4 offset = c + vec4(xcubic.y, xcubic.w, ycubic.y, ycubic.w) / s;

  vec4 sample0 = texture(tex, vec2(offset.x, offset.z) * texscale);
  vec4 sample1 = texture(tex, vec2(offset.y, offset.z) * texscale);
  vec4 sample2 = texture(tex, vec2(offset.x, offset.w) * texscale);
  vec4 sample3 = texture(tex, vec2(offset.y, offset.w) * texscale);

  float sx = s.x / (s.x + s.y);
  float sy = s.z / (s.z + s.w);

  return mix(
    mix(sample3, sample2, sx),
    mix(sample1, sample0, sx), sy);
}

vec3 sampleClassicLightMap(vec2 texcoord, vec2 texscale) {
  vec4 a = fastLightMap ? texture(lightMap, texcoord * texscale) : bicubicSample(lightMap, texcoord, texscale);

  // The tile light map is only filled in by tile placement previews; otherwise it's a 1x1 empty
  // texture, so skip its extra taps.
  if (!hasTileLightMap)
    return a.rgb;

  vec4 b = fastLightMap ? texture(tileLightMap, texcoord * texscale) : bicubicSample(tileLightMap, texcoord, texscale);
  if (b.a <= 0.0)
    return a.rgb;

  return mix(a.rgb, b.rgb / b.a, b.a);
}

void main() {
  vec4 color = texture(cacheTex, fragmentUv);
  if (color.a <= 0.0)
    discard;
  if (color.r != 0.0 || color.g != 0.0 || color.b != 0.0)
    color.rgb *= sampleClassicLightMap(fragmentLightMapCoordinate, 1.0 / max(lightMapSize, vec2(1.0))) * lightMapMultiplier;
  outColor = color;
}
