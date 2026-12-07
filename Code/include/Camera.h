#pragma once
#include <glm/glm.hpp>

// ---------------------------------------------------------------------------
//  轨道相机：观察中心固定为树，鼠标拖拽旋转、滚轮缩放
// ---------------------------------------------------------------------------
class Camera {
public:
    glm::vec3 target{0.0f, 4.0f, 0.0f};
    float distance = 18.0f;
    float yawDeg   = 35.0f;
    float pitchDeg = 12.0f;
    float fovDeg   = 45.0f;
    float nearZ    = 0.1f;
    float farZ     = 600.0f;

    glm::vec3 position() const;
    glm::mat4 view() const;
    glm::mat4 projection(float aspect) const;

    void orbit(float dx, float dy);
    void zoom(float amount);
};
