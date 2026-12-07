#include "Camera.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

glm::vec3 Camera::position() const {
    const float yaw = glm::radians(yawDeg);
    const float pitch = glm::radians(pitchDeg);
    const glm::vec3 dir(std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw));
    return target + dir * distance;
}

glm::mat4 Camera::view() const {
    return glm::lookAt(position(), target, glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::mat4 Camera::projection(float aspect) const {
    return glm::perspective(glm::radians(fovDeg), std::max(aspect, 0.01f), nearZ, farZ);
}

void Camera::orbit(float dx, float dy) {
    yawDeg   -= dx * 0.25f;
    pitchDeg += dy * 0.25f;
    pitchDeg  = std::clamp(pitchDeg, -80.0f, 85.0f);
}

void Camera::zoom(float amount) {
    distance *= std::pow(0.9f, amount);
    distance  = std::clamp(distance, 3.0f, 120.0f);
}
