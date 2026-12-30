#version 140

in vec2 vertexPosition;

out vec2 fragmentUv;

void main() {
  fragmentUv = vertexPosition * 0.5 + 0.5;
  gl_Position = vec4(vertexPosition, 0.0, 1.0);
}
