#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in vec4 vLightSpacePos;
out vec4 FragColor;

uniform sampler2D uTexA;
uniform sampler2D uTexB;
uniform float uBlend;          // 0 -> A, 1 -> B（四季过渡）
uniform vec3  uBaseColor;

uniform vec3  uLightDir;
uniform vec3  uLightColor;
uniform vec3  uCameraPos;
uniform vec3  uAmbient;
uniform float uShininess;

uniform sampler2D uShadowMap;
uniform int   uShadowEnabled;
uniform float uShadowBias;
uniform float uShadowTexel;
uniform int   uPCFRadius;

uniform vec3  uFogColor;
uniform float uFogDensity;

float shadowFactor(vec3 N) {
    if (uShadowEnabled == 0) return 1.0;
    vec3 proj = vLightSpacePos.xyz / vLightSpacePos.w;
    proj = proj * 0.5 + 0.5;
    if (proj.z > 1.0 || proj.x < 0.0 || proj.x > 1.0 ||
        proj.y < 0.0 || proj.y > 1.0) return 1.0;

    float bias = max(uShadowBias * (1.0 - dot(N, uLightDir)), uShadowBias * 0.2);

    float sum = 0.0;
    int count = 0;
    for (int x = -uPCFRadius; x <= uPCFRadius; ++x) {
        for (int y = -uPCFRadius; y <= uPCFRadius; ++y) {
            float d = texture(uShadowMap, proj.xy + vec2(x, y) * uShadowTexel).r;
            sum += (proj.z - bias > d) ? 0.0 : 1.0;
            count++;
        }
    }
    return sum / float(count);
}

void main() {
    vec3 albedo = mix(texture(uTexA, vUV).rgb, texture(uTexB, vUV).rgb, uBlend) * uBaseColor;

    vec3 N = normalize(vNormal);
    vec3 L = normalize(uLightDir);
    vec3 V = normalize(uCameraPos - vWorldPos);
    vec3 H = normalize(L + V);

    float ndl    = max(dot(N, L), 0.0);
    float shadow = shadowFactor(N);

    vec3 ambient = uAmbient * albedo;
    vec3 diffuse = albedo * uLightColor * ndl * shadow;
    float spec   = pow(max(dot(N, H), 0.0), uShininess) * 0.12 * shadow * ndl;

    vec3 color = ambient + diffuse + uLightColor * spec;

    float dist = length(uCameraPos - vWorldPos);
    float fog  = 1.0 - exp(-uFogDensity * dist);
    color = mix(color, uFogColor, clamp(fog, 0.0, 0.85));

    FragColor = vec4(color, 1.0);
}
