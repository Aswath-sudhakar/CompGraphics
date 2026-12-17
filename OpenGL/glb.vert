#version 410 core

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inTexcoord;

uniform mat4 modelMatrix;
uniform mat4 viewMatrix;
uniform mat4 projectionMatrix;

out vec3 worldPosition;
out vec3 worldNormal;
out vec2 fragTexcoord;

void main()
{
  worldPosition = vec3(modelMatrix * vec4(inPosition, 1.0));
  worldNormal = mat3(transpose(inverse(modelMatrix))) * inNormal;
  fragTexcoord = inTexcoord;
  gl_Position = projectionMatrix * viewMatrix * vec4(worldPosition, 1.0);
}
