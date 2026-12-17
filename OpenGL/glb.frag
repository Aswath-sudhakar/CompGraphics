#version 410 core

in vec3 worldPosition;
in vec3 worldNormal;
in vec2 fragTexcoord;

uniform sampler2D baseTexture;
uniform sampler2D mirrorTexture;
uniform vec3 cameraPosition;
uniform int mirrorMode;

out vec4 fragmentColor;

void main()
{
  if (mirrorMode == 1) {
    vec2 mirrorUv = fragTexcoord;
    vec3 reflectedImage = texture(mirrorTexture, mirrorUv).rgb;
    fragmentColor = vec4(mix(reflectedImage, vec3(0.12, 0.15, 0.20), 0.08), 1.0);
    return;
  }

  vec3 normal = normalize(worldNormal);
  vec3 viewDirection = normalize(cameraPosition - worldPosition);
  vec3 lightDirection = normalize(vec3(-0.5, 1.0, 0.75));

  float diffuse = max(dot(normal, lightDirection), 0.0);
  vec3 halfDirection = normalize(lightDirection + viewDirection);
  float specular = pow(max(dot(normal, halfDirection), 0.0), 32.0);

  vec3 albedo = texture(baseTexture, fragTexcoord).rgb;
  vec3 color = albedo * (0.24 + 0.76 * diffuse) + vec3(0.15) * specular;
  fragmentColor = vec4(color, 1.0);
}
