#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in vec4 vLightSpacePos;
in float vThreshold;
out vec4 FragColor;

uniform sampler2D uTexA;
uniform sampler2D uTexB;
uniform float uBlend;
uniform float uAlphaCutoff;
uniform float uLeafDensity;    // 四季：1=满树，0=光秃
uniform vec3  uBaseColor;

uniform vec3  uLightDir;
uniform vec3  uLightColor;
uniform vec3  uCameraPos;
uniform vec3  uAmbient;

uniform sampler2D uShadowMap;
uniform int   uShadowEnabled;
uniform float uShadowBias;
uniform float uShadowTexel;
uniform int   uPCFRadius;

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
    // 落叶：每片叶子有随机阈值，密度低于它就消失
    if (vThreshold > uLeafDensity) discard;

    vec4 texA = texture(uTexA, vUV);
    vec4 texB = texture(uTexB, vUV);
    vec4 texel = mix(texA, texB, uBlend);
    if (texel.a < uAlphaCutoff) discard;

    vec3 albedo = texel.rgb * uBaseColor;

    vec3 N = normalize(vNormal);
    if (!gl_FrontFacing) N = -N;
    vec3 L = normalize(uLightDir);

    float shadow  = shadowFactor(N);
    float wrapped = clamp((dot(N, L) + 0.30) / 1.30, 0.0, 1.0);

    vec3 ambient = uAmbient * albedo;
    vec3 diffuse = albedo * uLightColor * wrapped * shadow;

    FragColor = vec4(ambient + diffuse, 1.0);
}
