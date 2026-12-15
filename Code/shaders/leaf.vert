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

vec3 windDisplacement(vec3 pos) {
    if (uWindSpeed <= 0.001) return vec3(0.0);
    float h = clamp(pos.y / max(uTreeHeight, 1e-3), 0.0, 1.0);
    float heightFactor = pow(h, 1.6);
    vec2  cell = floor(pos.xz * 0.35);
    float phase = fract(sin(dot(cell, vec2(12.9898, 78.233))) * 43758.5453);
    float bend  = sin(uTime * 1.35 + phase * 6.2831 + dot(pos.xz, vec2(0.13, 0.23)));
    float gust  = 0.8 + 0.2 * sin(uTime * 0.35 + pos.x * 0.5);
    return uWindDir * (bend * uWindSpeed * 0.02 * heightFactor * gust);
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
        // 实体堆积落叶：平贴起伏地形坡面，沿随机法线微倾与旋转形成蓬松落叶层
        vec3 N = normalize(aInstNormal);
        vec3 T = normalize(aInstTangent - N * dot(aInstTangent, N));
        vec3 B = normalize(cross(N, T));
        float c = cos(aInstRot), s = sin(aInstRot);
        vec3 right =  c * T + s * B;
        vec3 fwd   = -s * T + c * B;
        vec2 centered = vec2(aCorner.x, aCorner.y - 0.5);
        vec3 world = aInstPos + (right * centered.x + fwd * centered.y) * aInstSize;

        vWorldPos = world;
        vNormal   = N;
        vUV       = aUV;
        vThreshold = aInstThreshold;
        // 落地叶片按随机种子拉开深浅（底层/陈叶更暗褐，新落叶片偏暖金），避免整堆发亮发平
        vCrownAO  = mix(0.45, 0.78, fract(aInstThreshold * 37.3 + 0.17));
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

    // ===== 每片叶子独立摇晃：位置哈希种子 + 阵风包络 + 叠频湍流 + 绕叶柄扭转 =====
    vec2 P = aInstPos.xz + vec2(aInstThreshold) * 7.31;
    float h1 = fract(sin(dot(P,          vec2(12.9898, 78.233))) * 43758.5453);
    float h2 = fract(sin(dot(P + 3.7,    vec2(39.3467, 11.135))) * 57483.1123);
    float h3 = fract(sin(dot(P + 8.1,    vec2(63.2311, 41.713))) * 28913.0581);

    float flutter = 0.0, turb = 0.0, flapAmp = 0.0, turbAmp = 0.0;
    vec3  perp = vec3(1.0, 0.0, 0.0);
    if (uWindSpeed > 0.001) {
        // 慢速阵风包络：每片叶子强弱节奏互不相同
        float env = 0.55 + 0.45 * sin(uTime * (1.1 + h3 * 1.6) + h2 * 6.2831);
        // 中频叠频：两个错相位正弦互相调制 -> 忽大忽小的非周期扑动
        float f1 = sin(uTime * (7.0 + h1 * 5.0) + h2 * 6.2831);
        float f2 = sin(uTime * (11.0 + h3 * 4.0) + h1 * 6.2831 + 1.3);
        flutter = f1 * (0.6 + 0.4 * f2) * env;
        // 快频湍流微颤（另一组独立相位，像被气流弹一下）
        turb = sin(uTime * (23.0 + h2 * 9.0) + h3 * 6.2831)
             * sin(uTime * (31.0 + h1 * 7.0) + h2 * 6.2831 + 2.2);
        // 微风静息 + 沿风非线性振幅（风越大越猛）
        float windWell = smoothstep(0.0, 2.0, uWindSpeed);
        // 树冠径向暴露度：离树干轴越远（树冠外层）越被风吹得明显，内部受荫蔽
        // 树冠暴露度：径向离轴越远或越高（冠面/树冠外层）风越明显，内部荫蔽 —— 两个通道取最大
        float rExp = mix(0.25, 1.0, smoothstep(0.0, uCrownRadius, length(aInstPos.xz)));
        float hExp = mix(0.25, 1.0, smoothstep(0.55, 1.0, clamp(aInstPos.y / max(uTreeHeight, 1e-3), 0.0, 1.0)));
        float exposure = max(rExp, hExp);
        flapAmp = (0.012 * uWindSpeed + 0.0006 * uWindSpeed * uWindSpeed) * windWell * exposure;
        turbAmp = uWindSpeed * 0.007 * windWell * exposure;
        perp = normalize(cross(uWindDir, vec3(0.0, 1.0, 0.0)));
        if (dot(perp, perp) < 1e-6) perp = T;                 // 风向接近垂直时回退
        // 绕叶柄扭转：叶片随风翻面，法线随扭转变化 -> 明暗起伏（外层翻得更明显）
        float twist = (f1 + f2) * 0.5 * min(uWindSpeed * 0.07, 0.85) * windWell * exposure;
        float tc = cos(twist), ts = sin(twist);
        vec3 rightT = tc * right + ts * up;
        vec3 upT    = -ts * right + tc * up;
        right = rightT;
        up    = upT;
    }

    vec3 world = aInstPos + (right * aCorner.x + up * aCorner.y) * aInstSize
                           + N * aCorner.z * aInstSize;

    // 风：先随附着点做枝干摇摆（保持连枝），再加叶片自身独立摇晃
    world += windDisplacement(aInstPos);
    if (uWindSpeed > 0.001) {
        world += uWindDir * (flutter * flapAmp)
               + perp      * (turb * turbAmp)
               + vec3(0.0, flutter * uWindSpeed * 0.0025, 0.0);
    }

    vWorldPos = world;
    vec3 leafN = normalize(right * aNormal.x + up * aNormal.y + N * aNormal.z);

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
