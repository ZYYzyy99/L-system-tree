#version 330 core
// 阴影 pass：点缀的 alpha 裁剪（灌木叶卡是带透明边缘的方形薄片，
// 不裁掉边角会在阴影里留下整齐的方块）
in vec2 vUV;

uniform sampler2D uTex;
uniform float uAlphaCutoff;
uniform int   uKind;          // 1=灌木：只有叶卡需要 alpha test

void main() {
    if (uKind == 1 && vUV.y < 1.0) {
        if (texture(uTex, vUV).a < uAlphaCutoff) discard;
    }
}