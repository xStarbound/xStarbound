#version 140

uniform sampler2D overlayTex;

in vec2 fragmentUv;

out vec4 outColor;

void main() {
  outColor = texture(overlayTex, fragmentUv);
}
