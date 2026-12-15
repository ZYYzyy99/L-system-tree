#version 330 core
// 地面扩散水花涟漪：贴合起伏地形法线铺开
layout(location = 0) in vec2 aCorner;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec3 aInstPos;
layout(location = 3) in vec3 aInstNormal;
layout(location = 4) in vec3 aInstParams;  // x=进度 0..1, y=最大半径, z=透明度

uniform mat4 uViewProj;

out vec2  vLocal;
out float vProgress;
out float vAlpha;

void main() {
    vec3 N = normalize(aInstNormal);
    vec3 ref = (abs(N.x) < 0.9) ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 0.0, 1.0);
    vec3 T = normalize(ref - N * dot(ref, N));
    vec3 B = cross(N, T);

    float rad = aInstParams.y * (0.25 + 0.85 * aInstParams.x);
    vec3 world = aInstPos + (T * aCorner.x + B * aCorner.y) * (rad * 2.0);

    vLocal    = aCorner * 2.0;
    vProgress = aInstParams.x;
    vAlpha    = aInstParams.z;
    gl_Position = uViewProj * vec4(world, 1.0);
}
