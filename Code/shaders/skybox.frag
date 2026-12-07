#version 330 core
in vec3 vDir;
out vec4 FragColor;

uniform samplerCube uSky;
uniform vec3 uTint;

void main() {
    FragColor = vec4(texture(uSky, normalize(vDir)).rgb * uTint, 1.0);
}
