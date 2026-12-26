#version 140

uniform vec2 screenSize;
uniform vec2 lightMapSize;
uniform vec2 lightMapScale;
uniform vec2 lightMapOffset;
// Part of the cache buffer (which is larger than the screen) that is on screen this frame.
uniform vec2 cacheScale;
uniform vec2 cacheOffset;

in vec2 vertexPosition;

out vec2 fragmentUv;
out vec2 fragmentLightMapCoordinate;

void main() {
  vec2 screenUv = vertexPosition * 0.5 + 0.5;
  fragmentUv = screenUv * cacheScale + cacheOffset;
  // Same light map coordinates as world.vert uses for this screen position.
  vec2 screenPosition = screenUv * screenSize;
  fragmentLightMapCoordinate = (screenPosition / lightMapScale) - lightMapOffset * lightMapSize / screenSize;
  gl_Position = vec4(vertexPosition, 0.0, 1.0);
}
