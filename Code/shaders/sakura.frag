#version 330 core
in vec2 vUV;
in vec4 vShadow;
uniform sampler2DShadow uShadowMap;
uniform int uShadowEnabled;
uniform float uShadowTexel;
in float vTint;
in vec3 vNormal;
flat in int vPart;
uniform vec3 uLightDir;
uniform vec3 uLightColor;
out vec4 FragColor;
uniform vec3 uCameraPos;
in vec3 vWorldPos;
#include "fog.glsl"
void main() {
    float t = vUV.y;
    vec3 color;
    if (vPart == 1) {
        color = mix(vec3(0.35,0.27,0.14),vec3(0.60,0.25,0.31),t);
    } else if (vPart == 2) {
        color = vec3(1.0,0.86,0.74);
    } else if (vPart == 3) {
        color = vec3(1.0,0.68,0.19);
    } else {
        vec3 tip = mix(vec3(1.0,0.69,0.79),vec3(1.0,0.96,0.97),vTint);
        float veins = 0.024*cos(22.0*vUV.x+2.5*t)*(1.0-t);
        color = mix(vec3(0.85,0.34,0.46),tip,smoothstep(0.0,0.65,t)+veins);
    }
    vec3 normal = normalize(vNormal);
    if (!gl_FrontFacing && vPart == 0) normal = -normal;
    float ndl = dot(normal,normalize(uLightDir));
    float light = 0.76 + 0.27*max(ndl,0.0) + 0.15*max(-ndl,0.0);
    float shade = 0.0;
    if (uShadowEnabled != 0) {
        vec3 q = vShadow.xyz/vShadow.w*0.5 + 0.5;
        for (int i=-1; i<=1; ++i)
            for (int j=-1; j<=1; ++j)
                shade += (1.0 - texture(uShadowMap, vec3(q.xy + vec2(i,j)*uShadowTexel, q.z-0.0015)))/9.0;
    }
    FragColor = vec4(atmosphere(color*light*mix(vec3(1),vec3(0.78,0.67,0.81),shade),vWorldPos),1.0);
}
