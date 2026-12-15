#include "ShadowMap.h"
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <cstdio>

bool ShadowMap::create(int size) {
    size_ = size;
    glGenFramebuffers(1, &fbo_);
    glGenTextures(1, &depthTex_);

    glBindTexture(GL_TEXTURE_2D, depthTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size_, size_, 0,
                 GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // 启用硬件深度比较（sampler2DShadow）：每次采样自带硬件 2x2 双线性 PCF，消除原始深度插值锯齿
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    // 边界外当作"最远"，否则树周围的地面会出现一条黑边
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float border[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);

    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthTex_, 0);
    glDrawBuffer(GL_NONE);      // 没有颜色附件
    glReadBuffer(GL_NONE);

    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);

    if (status != GL_FRAMEBUFFER_COMPLETE) {
        std::fprintf(stderr, "[ShadowMap] FBO incomplete: 0x%X\n", status);
        return false;
    }
    return true;
}

void ShadowMap::bindForWriting() const {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(0, 0, size_, size_);
}

void ShadowMap::bindTexture(int unit) const {
    glActiveTexture(GL_TEXTURE0 + (GLenum)unit);
    glBindTexture(GL_TEXTURE_2D, depthTex_);
}

glm::mat4 ShadowMap::lightMatrix(const glm::vec3& center, float halfExtent,
                                 const glm::vec3& lightDir) const {
    const glm::vec3 dir = glm::normalize(lightDir);
    // 太阳位置沿光线方向后退，保证整个正交框都落在近远平面之间
    const float  back = halfExtent * 2.0f + 6.0f;
    // ★ 加号！相机在"朝太阳"那一侧的天空里。写成减号会跑到地下，深度全反。
    const glm::vec3 eye = center + dir * back;
    const glm::vec3 up = std::fabs(dir.y) > 0.95f ? glm::vec3(0.0f, 0.0f, 1.0f)
                                                  : glm::vec3(0.0f, 1.0f, 0.0f);

    const glm::mat4 view = glm::lookAt(eye, center, up);
    // 正交范围要装下"场景里所有投影物 + 它们投在地上的影子"
    const float r     = halfExtent;
    const float nearZ = 0.5f;
    const float farZ  = back * 2.0f;
    const glm::mat4 proj = glm::ortho(-r, r, -r, r, nearZ, farZ);
    return proj * view;
}
