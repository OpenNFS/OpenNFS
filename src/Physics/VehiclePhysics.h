#pragma once
#include "PhysicsModels.h"
#include "../Race/RaceTelemetry.h"
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <optional>

class btDynamicsWorld;

namespace OpenNFS {
    struct VehicleControls {
        bool accelerate{}, reverse{}, brake{}, handbrake{}, left{}, right{}, shiftUp{}, shiftDown{};
        std::optional<float> steeringAngle;
        std::optional<Gear> gear;
    };
    // Common driver-facing contract. Coupled car/road collision stepping stays
    // with the physics world: it cannot correctly be advanced one car at a time.
    class VehiclePhysics {
      public:
        virtual ~VehiclePhysics() = default;
        virtual void ApplyControls(VehicleControls const &controls) = 0;
        virtual void SetPositionOnRoad(glm::vec3 position, glm::quat orientation) = 0;
        virtual RaceTelemetry Telemetry() const = 0;
        virtual float GetSpeedKmHour() const = 0;
        virtual PhysicsModel Model() const = 0;
        virtual void BeginStep() = 0;
        virtual void FinishStep(btDynamicsWorld const *world, float seconds) = 0;
    };
}
