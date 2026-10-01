#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "../Input/InputManager.h"
#include "../Physics/Frustum.h"

namespace OpenNFS {
    class Car;
    enum CameraMode : uint8_t {
        FOLLOW_CAR,
        HERMITE_FLYTHROUGH,
        FREE_LOOK,
        CAN_FLYTHROUGH
    };

    class BaseCamera {
      public:
        BaseCamera(CameraMode mode, InputManager const &inputManager);
        void UpdateFrustum();
        void ResetView();

        glm::mat4 viewMatrix{1.0f};
        glm::mat4 projectionMatrix{1.0f};
        glm::vec3 position{0.0f};
        // Only the main interior view hides its own exterior. Shadow and mirror
        // passes retain the car normally.
        Car const *interiorVehicle{};
        Frustum viewFrustum;

      protected:
        InputManager const &m_inputManager;
        CameraMode m_mode;
        glm::vec3 m_direction{0.0f};
        float m_fov;
        float m_horizontalAngle = 0.f; // Initial horizontal angle : toward -Z
        float m_verticalAngle = 0.f;   // Initial vertical angle : none
        float m_roll = 0.f;
        float m_speed = 3.0f; // 3 units / second
        float m_mouseSpeedDamper = 0.005f;
    };
} // namespace OpenNFS
