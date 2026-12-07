#version 330 core
in vec2 vUV;
in float vThreshold;
uniform sampler2D uTexture;
uniform float uAlphaCutoff;
uniform float uLeafDensity;

void main() {
    if (vThreshold > uLeafDensity) discard;   // 掉光的叶子不该有影子
    if (texture(uTexture, vUV).a < uAlphaCutoff) discard;
}
