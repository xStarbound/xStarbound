#version 140

// Sun rays are untextured triangles with a vertex colour and no light map contribution. This is the
// same output as world.frag for that case, without the texture lookup and unused interpolants.

uniform bool lightMapEnabled;
uniform vec3 param1;
uniform vec3 param2;
uniform vec3 param3;

in vec4 fragmentColor;

out vec4 outColor;

vec4 applyColourAdjustments(vec4 inputColourRaw, vec3 tripleSettings, float rgbMultiply, vec3 rgbMultiplier) {
  float brightness = tripleSettings[0];
  float contrast = tripleSettings[1];
  float desaturation = tripleSettings[2];

  vec3 inputColour = vec3(inputColourRaw);
  float alpha = inputColourRaw.a;

  inputColour = inputColour * (brightness + 1.0);
  inputColour = mix(inputColour, vec3(0.5), contrast);

  vec3 monochromeBalance = vec3(0.2126, 0.7152, 0.0722);
  vec3 grey = vec3(dot(monochromeBalance, inputColour));
  inputColour = mix(inputColour, grey, desaturation);

  if (rgbMultiply != 0.0) {
    inputColour *= rgbMultiplier;
  }

  return vec4(inputColour, alpha);
}

void main() {
  vec4 finalColor = fragmentColor;
  if (lightMapEnabled && (param1.r != 0.0 || param1.g != 0.0 || param1.b != 0.0 || param3.x != 0.0))
    finalColor = applyColourAdjustments(finalColor, param1, param3[0], param2);
  outColor = finalColor;
}
