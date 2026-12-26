#version 140

uniform sampler2D debrisTex;

in vec2 fragmentUv;

out vec4 outColor;

void main() {
  outColor = texture(debrisTex, fragmentUv);
}
