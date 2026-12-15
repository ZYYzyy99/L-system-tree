#version 330 core
// 阴影 pass：叶子（实例化 + alpha test）——与 leaf.vert 一致的风位移与独立摇晃，阴影跟随叶片
layout(location = 0) in vec3 aCorner;
layout(location = 2) in vec2 aUV;

layout(location = 3) in vec3  aInstPos;
layout(location = 4) in vec3  aInstNormal;
layout(location = 5) in vec3  aInstTangent;
layout(location = 6) in float aInstSize;
layout(location = 7) in float aInstRot;
layout(location = 8) in float aInstThreshold;

uniform mat4 uModel;
uniform mat4 uLightSpace;

// ===== 风效果（与 leaf.vert 同步）=====
uniform vec3  uWindDir;
uniform float uWindSpeed;
uniform float uTime;
uniform float uTreeHeight;
uniform float uCrownRadius;

vec3 windDisplacement(vec3 localPos, vec2 treeOriginXZ) {
    if (uWindSpeed <= 0.001) return vec3(0.0);
    float h = clamp(localPos.y / max(uTreeHeight, 1e-3), 0.0, 1.0);
    float bendWeight = pow(h, 1.75);
    vec2  worldXZ = localPos.xz + treeOriginXZ;
    float waveSpeed = 1.05 + 0.22 * uWindSpeed;
    float travel    = dot(worldXZ, uWindDir.xz) * 0.32 - uTime * waveSpeed;
    float gustEnv   = 0.55 + 0.45 * sin(uTime * 0.52 + dot(treeOriginXZ, vec2(0.19, 0.13))
                                        - dot(worldXZ, uWindDir.xz) * 0.10);
    float primary   = 0.42 + 0.58 * (0.68 * sin(travel) + 0.32 * sin(travel * 1.73 + 1.1));
    float lateral   = sin(travel * 0.87 + 1.9 + dot(worldXZ, vec2(0.27, -0.19))) * 0.18;
    vec3  perp      = vec3(-uWindDir.z, 0.0, uWindDir.x);
    float amp       = uWindSpeed * (0.018 + 0.0014 * min(uWindSpeed, 12.0))
                    * bendWeight * (0.55 + 0.65 * gustEnv);
    vec3  disp      = uWindDir * (primary * amp) + perp * (lateral * amp);
    float horiz     = length(disp.xz);
    disp.y         -= min(horiz * horiz * 0.14, 0.12 * uTreeHeight);
    return disp;
}

out vec2 vUV;
out float vThreshold;

void main() {
    vec3 N = normalize(aInstNormal);
    vec3 T = normalize(aInstTangent - N * dot(aInstTangent, N));
    vec3 B = normalize(cross(N, T));

    float c = cos(aInstRot), s = sin(aInstRot);
    vec3 right =  c * T + s * B;
    vec3 up    = -s * T + c * B;

    // ===== 与 leaf.vert 完全同步的三级分层自然叶风，确保阴影与叶片逐像素贴合 =====
    vec3 anchorWorld = (uModel * vec4(aInstPos, 1.0)).xyz;
    float v = clamp(aCorner.y, 0.0, 1.0);
    vec3 bentRight = right;
    vec3 bentUp    = up;
    vec3 bentN     = N;
    vec3 tipPushWorld = vec3(0.0);

    if (uWindSpeed > 0.001) {
        vec2 P = aInstPos.xz + vec2(aInstThreshold) * 7.31;
        float h1 = fract(sin(dot(P,       vec2(12.9898, 78.233))) * 43758.5453);
        float h2 = fract(sin(dot(P + 3.7, vec2(39.3467, 11.135))) * 57483.1123);

        float rExp = mix(0.40, 1.0, smoothstep(0.0, max(uCrownRadius, 0.5), length(aInstPos.xz)));
        float hExp = mix(0.40, 1.0, smoothstep(0.35, 0.95, clamp(aInstPos.y / max(uTreeHeight, 1e-3), 0.0, 1.0)));
        float exposure = max(rExp, hExp);

        float windMag  = clamp(uWindSpeed / 8.0, 0.0, 1.25);
        float waveSpd  = 1.05 + 0.22 * uWindSpeed;
        float gustWave = dot(anchorWorld.xz, uWindDir.xz) * 0.45 - uTime * waveSpd;
        float gustEnv  = 0.42 + 0.58 * (0.55 + 0.45 * sin(uTime * 0.58 - dot(anchorWorld.xz, uWindDir.xz) * 0.14 + 0.6));

        float clusterPhase = dot(anchorWorld, vec3(0.65, 0.40, 0.55));
        float clusterSway  = sin(uTime * (1.75 + 0.18 * uWindSpeed) - clusterPhase) * 0.65
                           + sin(gustWave * 1.4 + clusterPhase * 0.4) * 0.35;

        float flutter = sin(uTime * (3.2 + h1 * 1.7 + 0.25 * uWindSpeed) + h2 * 6.2831 - dot(anchorWorld.xz, uWindDir.xz) * 0.8)
                      * (0.55 + 0.45 * sin(uTime * (1.6 + h2 * 0.9) + h1 * 6.2831));

        float flex = v * v;
        float pitchAng = (0.12 + 0.22 * clusterSway + 0.14 * flutter) * windMag * exposure * gustEnv * (0.35 + 0.65 * v);
        pitchAng = clamp(pitchAng, -0.58, 0.68);
        float pc = cos(pitchAng), ps = sin(pitchAng);
        vec3 upP =  pc * bentUp + ps * bentN;
        vec3 nP  = -ps * bentUp + pc * bentN;
        bentUp = upP;
        bentN  = nP;

        float rollAng = (0.20 * flutter + 0.12 * clusterSway) * windMag * exposure * (0.45 + 0.55 * gustEnv)
                      * smoothstep(0.05, 0.90, v);
        rollAng = clamp(rollAng, -0.52, 0.52);
        float rc = cos(rollAng), rs = sin(rollAng);
        vec3 rR =  rc * bentRight + rs * bentN;
        vec3 nR = -rs * bentRight + rc * bentN;
        bentRight = rR;
        bentN     = nR;

        float pushAmp  = aInstSize * (0.22 * windMag + 0.12 * windMag * windMag) * exposure * gustEnv;
        float pushWave = 0.52 + 0.48 * (0.60 * clusterSway + 0.40 * flutter);
        vec3  perp = vec3(-uWindDir.z, 0.0, uWindDir.x);
        tipPushWorld = (uWindDir * (pushWave * pushAmp) + perp * (flutter * pushAmp * 0.22)) * flex;
        tipPushWorld.y -= min(length(tipPushWorld.xz) * 0.18, aInstSize * 0.15) * flex;
    }

    vec3 localPos = aInstPos + (bentRight * aCorner.x + bentUp * aCorner.y + bentN * aCorner.z) * aInstSize;
    vec3 world = (uModel * vec4(localPos, 1.0)).xyz;
    world += windDisplacement(aInstPos, uModel[3].xz) + tipPushWorld;

    vUV = aUV;
    vThreshold = aInstThreshold;
    gl_Position = uLightSpace * vec4(world, 1.0);
}
