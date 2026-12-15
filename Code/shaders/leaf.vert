#version 330 core
layout(location = 0) in vec3 aCorner;
layout(location = 2) in vec2 aUV;
layout(location = 1) in vec3 aNormal;

layout(location = 3) in vec3  aInstPos;
layout(location = 4) in vec3  aInstNormal;
layout(location = 5) in vec3  aInstTangent;
layout(location = 6) in float aInstSize;
layout(location = 7) in float aInstRot;
layout(location = 8) in float aInstThreshold;

uniform mat4 uModel;
uniform mat4 uViewProj;
uniform mat4 uLightSpace;
uniform vec3 uCameraPos;

// ===== 风效果（与 mesh.vert 同步：枝干位移函数一致）=====
uniform vec3  uWindDir;
uniform float uWindSpeed;
uniform float uTime;
uniform float uTreeHeight;
uniform float uCrownRadius;
uniform vec3  uCrownCenter;
uniform float uCrownSphereRadius;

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

// ===== 落叶：1 = CPU 物理飘落的叶子（坐标已是世界坐标，billboard 朝向相机）=====
uniform float uFalling;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;
out vec4 vLightSpacePos;
out float vThreshold;
out float vCrownAO;

void main() {
    if (uFalling > 1.5) {
        // 3D 立体堆积落叶：沿地形与叶堆坡面微倾、卷曲边缘略翘起，并用法线长度承载底层荫蔽/顶层受光层次
        float nLen = length(aInstNormal);
        float layerShade = clamp(nLen, 0.45, 1.20);
        vec3 N = (nLen > 1e-4) ? (aInstNormal / nLen) : vec3(0.0, 1.0, 0.0);
        vec3 T = normalize(aInstTangent - N * dot(aInstTangent, N));
        vec3 B = normalize(cross(N, T));
        float c = cos(aInstRot), s = sin(aInstRot);
        vec3 right =  c * T + s * B;
        vec3 fwd   = -s * T + c * B;
        vec2 centered = vec2(aCorner.x, aCorner.y - 0.5);
        vec3 world = aInstPos
                   + (right * centered.x + fwd * centered.y + N * (aCorner.z * 0.45)) * aInstSize;
        vec3 curledN = normalize(right * aNormal.x + fwd * aNormal.y + N * aNormal.z);

        vWorldPos = world;
        vNormal   = normalize(mix(N, curledN, 0.72));
        vUV       = aUV;
        vThreshold = aInstThreshold;
        vCrownAO  = layerShade * mix(0.76, 1.08, fract(aInstThreshold * 37.3 + 0.17));
        vLightSpacePos = uLightSpace * vec4(world, 1.0);
        gl_Position = uViewProj * vec4(world, 1.0);
        return;
    }

    if (uFalling > 0.5) {
        // 落叶：位置/翻滚角由 CPU 每帧算好（aInstPos=世界坐标）。
        // billboard：以视线为法线建屏面基，aInstRot 做绕视线轴的翻滚。
        vec3 center = aInstPos;
        vec3 toCam  = normalize(uCameraPos - center);
        vec3 right0 = cross(toCam, vec3(0.0, 1.0, 0.0));
        vec3 right  = (length(right0) > 1e-4) ? normalize(right0) : vec3(1.0, 0.0, 0.0);
        vec3 up     = cross(right, toCam);
        float c = cos(aInstRot), s = sin(aInstRot);
        vec3 r2 = c * right + s * up;
        vec3 u2 = -s * right + c * up;
        vec3 world = center + (r2 * aCorner.x + u2 * aCorner.y + toCam * aCorner.z) * aInstSize;

        vWorldPos = world;
        vNormal   = toCam;
        vUV       = aUV;
        vThreshold = aInstThreshold;
        vCrownAO  = 1.0;
        vLightSpacePos = uLightSpace * vec4(world, 1.0);
        gl_Position = uViewProj * vec4(world, 1.0);
        return;
    }

    vec3 N = normalize(aInstNormal);
    vec3 T = normalize(aInstTangent - N * dot(aInstTangent, N));
    vec3 B = normalize(cross(N, T));

    float c = cos(aInstRot), s = sin(aInstRot);
    vec3 right =  c * T + s * B;
    vec3 up    = -s * T + c * B;

    // ===== 三级分层自然叶风：叶柄(v=0)锚定枝梢，逐节顺风弯曲 + 沿主脉柔和扭转翻转 + 团簇协同波动 =====
    vec3 anchorWorld = (uModel * vec4(aInstPos, 1.0)).xyz;
    float v = clamp(aCorner.y, 0.0, 1.0);   // 0 = 叶柄着生点（不动），1 = 枝叶梢端（最大弯曲）
    vec3 bentRight = right;
    vec3 bentUp    = up;
    vec3 bentN     = N;
    vec3 tipPushWorld = vec3(0.0);

    if (uWindSpeed > 0.001) {
        // 每片叶子的温和相位差（不再做 30 rad/s 高频抖动）
        vec2 P = aInstPos.xz + vec2(aInstThreshold) * 7.31;
        float h1 = fract(sin(dot(P,       vec2(12.9898, 78.233))) * 43758.5453);
        float h2 = fract(sin(dot(P + 3.7, vec2(39.3467, 11.135))) * 57483.1123);

        float rExp = mix(0.40, 1.0, smoothstep(0.0, max(uCrownRadius, 0.5), length(aInstPos.xz)));
        float hExp = mix(0.40, 1.0, smoothstep(0.35, 0.95, clamp(aInstPos.y / max(uTreeHeight, 1e-3), 0.0, 1.0)));
        float exposure = max(rExp, hExp);

        // 统一行进阵风包络：相邻叶片同受一波阵风推涌，形成成片树冠风浪
        float windMag = clamp(uWindSpeed / 8.0, 0.0, 1.25);
        float waveSpd = 1.05 + 0.22 * uWindSpeed;
        float gustWave = dot(anchorWorld.xz, uWindDir.xz) * 0.45 - uTime * waveSpd;
        float gustEnv  = 0.42 + 0.58 * (0.55 + 0.45 * sin(uTime * 0.58 - dot(anchorWorld.xz, uWindDir.xz) * 0.14 + 0.6));

        // 二级枝簇协同摆动（1.7~2.5 rad/s，连续空间相位让同一小枝上的叶片整体同步摆动）
        float clusterPhase = dot(anchorWorld, vec3(0.65, 0.40, 0.55));
        float clusterSway  = sin(uTime * (1.75 + 0.18 * uWindSpeed) - clusterPhase) * 0.65
                           + sin(gustWave * 1.4 + clusterPhase * 0.4) * 0.35;

        // 三级柔和叶梢轻颤（3.0~5.0 rad/s 阻尼摆动，仅在阵风到来时活跃，静风时自然平息）
        float flutter = sin(uTime * (3.2 + h1 * 1.7 + 0.25 * uWindSpeed) + h2 * 6.2831 - dot(anchorWorld.xz, uWindDir.xz) * 0.8)
                      * (0.55 + 0.45 * sin(uTime * (1.6 + h2 * 0.9) + h1 * 6.2831));

        // 1) 沿叶脉方向的俯仰弯曲（up <-> N）：叶柄固定，越靠叶梢弯弧越大
        float flex = v * v;
        float pitchAng = (0.12 + 0.22 * clusterSway + 0.14 * flutter) * windMag * exposure * gustEnv * (0.35 + 0.65 * v);
        pitchAng = clamp(pitchAng, -0.58, 0.68);
        float pc = cos(pitchAng), ps = sin(pitchAng);
        vec3 upP =  pc * bentUp + ps * bentN;
        vec3 nP  = -ps * bentUp + pc * bentN;
        bentUp = upP;
        bentN  = nP;

        // 2) 绕叶柄主脉轴的柔和滚转翻叶（right <-> N）：让两侧小叶自然起伏翻光，不再做平面风车旋转
        float rollAng = (0.20 * flutter + 0.12 * clusterSway) * windMag * exposure * (0.45 + 0.55 * gustEnv)
                      * smoothstep(0.05, 0.90, v);
        rollAng = clamp(rollAng, -0.52, 0.52);
        float rc = cos(rollAng), rs = sin(rollAng);
        vec3 rR =  rc * bentRight + rs * bentN;
        vec3 nR = -rs * bentRight + rc * bentN;
        bentRight = rR;
        bentN     = nR;

        // 3) 顺风向柔顺飘拂（严格乘以 flex = v^2，保证 v=0 叶柄死锁枝条绝不脱离！）
        float pushAmp = aInstSize * (0.22 * windMag + 0.12 * windMag * windMag) * exposure * gustEnv;
        float pushWave = 0.52 + 0.48 * (0.60 * clusterSway + 0.40 * flutter);
        vec3  perp = vec3(-uWindDir.z, 0.0, uWindDir.x);
        tipPushWorld = (uWindDir * (pushWave * pushAmp) + perp * (flutter * pushAmp * 0.22)) * flex;
        tipPushWorld.y -= min(length(tipPushWorld.xz) * 0.18, aInstSize * 0.15) * flex;
    }

    vec3 localPos = aInstPos + (bentRight * aCorner.x + bentUp * aCorner.y + bentN * aCorner.z) * aInstSize;
    vec3 world = (uModel * vec4(localPos, 1.0)).xyz;

    // 叠加与树枝完全一致的一级枝干风位移 + 仅作用于叶梢的顺风飘拂
    world += windDisplacement(aInstPos, uModel[3].xz) + tipPushWorld;

    vWorldPos = world;
    vec3 leafN = normalize(mat3(uModel) * (bentRight * aNormal.x + bentUp * aNormal.y + bentN * aNormal.z));

    // 树冠球面偏转法线（Bent Normals）+ 冠心内部自遮蔽（Crown AO）：
    // 让整个树冠呈现蓬松连贯的受光/背光体块，同时保留单片叶片的翻转微光
    vec3 fromCenter = world - uCrownCenter;
    float radialLen = length(fromCenter);
    vec3 radialDir = (radialLen > 1e-4) ? (fromCenter / radialLen) : vec3(0.0, 1.0, 0.0);
    float sphereR = max(uCrownSphereRadius, 0.5);
    float radialNorm = clamp(radialLen / sphereR, 0.0, 1.0);
    float heightNorm = clamp((fromCenter.y / sphereR) * 0.5 + 0.5, 0.0, 1.0);
    vCrownAO = mix(0.46, 1.0, smoothstep(0.08, 0.92, radialNorm * 0.62 + heightNorm * 0.38));
    vNormal  = normalize(mix(leafN, radialDir, 0.45));

    vUV       = aUV;
    vThreshold = aInstThreshold;
    vLightSpacePos = uLightSpace * vec4(world, 1.0);
    gl_Position = uViewProj * vec4(world, 1.0);
}
