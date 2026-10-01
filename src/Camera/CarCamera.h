#pragma once

#include "../Physics/Car.h"

#include "BaseCamera.h"
#include "DrivingView.h"

namespace OpenNFS {
    class CarCamera : public BaseCamera {
      public:
        explicit CarCamera(InputManager const &inputManager);
        void FollowCar(std::shared_ptr<Car> const &targetCar, float deltaTime = 0.016f, bool allowInput = true);
        void EnableCarouselMode(float initialAngularVelocity = 20.f, float initialDistance = 10.f, float initialAngle = 0.f);
        void DisableCarouselMode();
        void CycleView();
        void SetView(DrivingView view);
        DrivingView View() const { return m_drivingView; }

      private:
        void _CalculateZoom();
        void _CalculatePitch();
        void _CalculateAngleAroundCar(float deltaTime);
        [[nodiscard]] float _CalculateHorizontalDistance() const;
        [[nodiscard]] float _CalculateVerticalDistance() const;
        void _CalculateCameraPosition(std::shared_ptr<Car> const &target_car, float horizDistance, float vertDistance);

        float m_distanceFromCar = 10.f;
        float m_angleAroundCar = 0.f;
        float m_pitch = 10.f;
        float m_yaw = 0.f;
        DrivingView m_drivingView{DrivingView::Near};
        ChaseOffset m_chaseOffset;
        Car const *m_previousTarget{};
        glm::vec3 m_previousCarPosition{};
        glm::vec3 m_bodyHalfSize{};
        bool m_resetChase{true};

        // Carousel variables
        bool m_carouselMode = false;
        float m_angularVelocity = 0.f;
        float m_initialAngularVelocity = 0.f;
        float m_velocityDamping = 0.99f;
        float const kCarouselMinZoom{5.0f};
        float const kCarouselMaxZoom{20.f};
    };
} // namespace OpenNFS
