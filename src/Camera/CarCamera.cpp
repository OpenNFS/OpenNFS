#include "CarCamera.h"

namespace OpenNFS {
    namespace {
        // Wider framing for OpenNFS's projection; retain the original chase lag.
        constexpr float NearChaseDistance = 6.f;
        constexpr float FarChaseDistance = 9.f;
        constexpr float NearChaseHeight = 1.f;
        constexpr float FarChaseHeight = 1.65f;
    }

    CarCamera::CarCamera(InputManager const &inputManager) : BaseCamera(CameraMode::FOLLOW_CAR, inputManager) {
    }

    void CarCamera::SetView(DrivingView view) {
        m_drivingView = view;
        m_resetChase = true;
    }

    void CarCamera::CycleView() { SetView(NextDrivingView(m_drivingView)); }

    void CarCamera::EnableCarouselMode(float const initialAngularVelocity, float const initialDistance, float const initialAngle) {
        m_carouselMode = true;
        m_angleAroundCar = initialAngle;
        m_distanceFromCar = std::clamp(initialDistance, kCarouselMinZoom, kCarouselMaxZoom);
        m_angularVelocity = m_initialAngularVelocity = initialAngularVelocity;
    }

    void CarCamera::DisableCarouselMode() {
        m_carouselMode = false;
        m_angularVelocity = 0.f;
    }

    void CarCamera::FollowCar(std::shared_ptr<Car> const &targetCar, float const deltaTime, bool const allowInput) {
        interiorVehicle = nullptr;
        if (!m_carouselMode && m_drivingView != DrivingView::Orbit) {
            auto const centre = targetCar->carBodyModel.position;
            auto const orientation = targetCar->carBodyModel.orientation;
            auto const forward = orientation * glm::vec3(0, 0, 1);
            auto const up = orientation * glm::vec3(0, 1, 0);
            bool const reset = m_resetChase || m_previousTarget != targetCar.get() ||
                               glm::distance(centre, m_previousCarPosition) > 32.f;
            if (m_previousTarget != targetCar.get()) {
                auto const [minimum, maximum] = Utils::GenDimensions(targetCar->carBodyModel.m_vertices);
                m_bodyHalfSize = (maximum - minimum) * .5f;
            }
            m_previousTarget = targetCar.get();
            m_previousCarPosition = centre;
            m_resetChase = false;
            if (m_drivingView == DrivingView::Cockpit) {
                auto const cockpit = targetCar->assetData.metadata.cockpit;
                position = centre + orientation * (cockpit ? cockpit->eyePosition : glm::vec3(0, .6f, 0));
                viewMatrix = glm::lookAt(position, position + forward, up);
                interiorVehicle = targetCar.get();
            } else {
                bool const farView = m_drivingView == DrivingView::Far;
                auto const desired = orientation * glm::vec3(0, (farView ? FarChaseHeight : NearChaseHeight) + .5f * m_bodyHalfSize.y,
                                                             -(farView ? FarChaseDistance : NearChaseDistance) - .5f * m_bodyHalfSize.z);
                position = centre + m_chaseOffset.Update(desired, deltaTime, reset);
                // Aim at the car rather than copying its instantaneous yaw.
                viewMatrix = glm::lookAt(position, centre + glm::vec3(0, .5f, 0), glm::vec3(0, 1, 0));
            }
            return;
        }
        // Blessed be ThinMatrix
        if (allowInput) {
            this->_CalculateZoom();
            this->_CalculatePitch();
            this->_CalculateAngleAroundCar(deltaTime);
        } else {
            m_angleAroundCar = 0.f;
            m_pitch = 10.f;
        }
        this->_CalculateCameraPosition(targetCar, this->_CalculateHorizontalDistance(), this->_CalculateVerticalDistance());
        m_yaw = 180 - ((targetCar->GetCarBodyOrientation() + m_angleAroundCar));

        viewMatrix = glm::mat4(1.0f);
        viewMatrix = glm::rotate(viewMatrix, glm::radians(m_pitch), glm::vec3(1, 0, 0));
        viewMatrix = glm::rotate(viewMatrix, glm::radians(m_yaw), glm::vec3(0, 1, 0));
        glm::vec3 const negativeCameraPos(-position);
        viewMatrix = glm::translate(viewMatrix, negativeCameraPos);
    }

    void CarCamera::_CalculateCameraPosition(std::shared_ptr<Car> const &target_car, float const horizDistance, float const vertDistance) {
        float const theta{(target_car->GetCarBodyOrientation() + m_angleAroundCar)};
        float const offsetX{horizDistance * sin(glm::radians(theta))};
        float const offsetZ{horizDistance * cos(glm::radians(theta))};
        position.x = target_car->carBodyModel.position.x - offsetX;
        position.z = target_car->carBodyModel.position.z - offsetZ;
        position.y = target_car->carBodyModel.position.y + vertDistance;
    }

    void CarCamera::_CalculateZoom() {
        float const zoomLevel{static_cast<float>(m_inputManager.scrollY) * .1f};
        m_distanceFromCar -= zoomLevel;
        if (m_carouselMode) {
            m_distanceFromCar = std::clamp(m_distanceFromCar, kCarouselMinZoom, kCarouselMaxZoom);
        }
    }

    void CarCamera::_CalculatePitch() {
        if (m_inputManager.mouseRight) {
            float const pitchChange{static_cast<float>(m_inputManager.mouseDeltaY) * 0.1f};
            m_pitch -= pitchChange;
        }
    }

    void CarCamera::_CalculateAngleAroundCar(float const deltaTime) {
        if (m_carouselMode) {
            // In carousel mode, mouse input affects angular velocity instead of angle directly
            if (m_inputManager.mouseLeft) {
                float const velocityChange{static_cast<float>(m_inputManager.mouseDeltaX) * 0.5f};
                m_angularVelocity += velocityChange;
            }

            // Apply angular velocity to the angle
            m_angleAroundCar -= m_angularVelocity * deltaTime;

            // Apply damping to gradually slow down the rotation (unless mouse is actively dragging)
            // if (!m_inputManager.mouseLeft || m_angularVelocity > m_initialAngularVelocity) {
            //    m_angularVelocity *= m_velocityDamping;
            //}
        } else {
            // Normal mode: direct angle control
            if (m_inputManager.mouseLeft) {
                float const angleChange{static_cast<float>(m_inputManager.mouseDeltaX) * 0.3f};
                m_angleAroundCar -= angleChange;
            }
        }
    }

    float CarCamera::_CalculateVerticalDistance() const {
        return m_distanceFromCar * sin(glm::radians(m_pitch));
    }

    float CarCamera::_CalculateHorizontalDistance() const {
        return m_distanceFromCar * cos(glm::radians(m_pitch));
    }
} // namespace OpenNFS
