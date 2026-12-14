#pragma once
#include <array>
#include <vector>
#include <glm/glm.hpp>

// ---------------------------------------------------------------------------
//  程序化贴图：不用素材文件也能出效果
//  variant = 0春 1夏 2秋 3冬
// ---------------------------------------------------------------------------
namespace proc {

std::vector<unsigned char> fogVolume(int size); // single-channel periodic 3D fBm

std::vector<unsigned char> bark(int size, int variant);   // RGB，可无缝平铺
std::vector<unsigned char> barkNormal(int size, int variant); // RGB 切线空间法线贴图，与 bark 共用高度场
std::vector<unsigned char> leaf(int size, int variant);   // RGBA，带 alpha
std::vector<unsigned char> ground(int size);              // RGB
std::array<std::vector<unsigned char>, 6> sky(int size, const glm::vec3& sunDirection); // RGBA，A=云量

} // namespace proc
