#version 140

uniform vec2 textureSize0;
uniform vec2 textureSize1;
uniform vec2 textureSize2;
uniform vec2 textureSize3;
uniform vec2 screenSize;
uniform mat3 vertexTransform;

in vec2 vertexPosition;
in vec2 vertexTextureCoordinate;
in float vertexTextureIndex;
in vec4 vertexColor;

out vec2 fragmentTextureCoordinate;
flat out int fragmentTextureIndex;
out vec4 fragmentColor;

void main() {
  vec2 screenPosition = (vertexTransform * vec3(vertexPosition, 1.0)).xy;
  int texIdx = int(vertexTextureIndex + 0.5);
  if (texIdx == 3)
    fragmentTextureCoordinate = vertexTextureCoordinate / textureSize3;
  else if (texIdx == 2)
    fragmentTextureCoordinate = vertexTextureCoordinate / textureSize2;
  else if (texIdx == 1)
    fragmentTextureCoordinate = vertexTextureCoordinate / textureSize1;
  else
    fragmentTextureCoordinate = vertexTextureCoordinate / textureSize0;

  fragmentTextureIndex = texIdx;
  fragmentColor = vertexColor;
  gl_Position = vec4(screenPosition / screenSize * 2.0 - 1.0, 0.0, 1.0);
}
