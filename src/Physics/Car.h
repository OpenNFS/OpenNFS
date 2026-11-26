#pragma once

#include "NFS4/NFS4Simulation.h"
#include <memory>
#include <optional>
#include <vector>

#include <BulletDynamics/Dynamics/btDiscreteDynamicsWorld.h>
#include <BulletDynamics/Dynamics/btRigidBody.h>
#include <BulletDynamics/Vehicle/btRaycastVehicle.h>
#include <BulletDynamics/Vehicle/btVehicleRaycaster.h>
#include <Entities/Car.h>
#include <LinearMath/btDefaultMotionState.h>
#include <btBulletDynamicsCommon.h>

#include "../Renderer/Models/GLCarModel.h"
#include "../Scene/GlobalLight.h"
#include "../Scene/Spotlight.h"
#include "../Util/ImageLoader.h"
#include "../Util/Utils.h"
#include "PhysicsModels.h"
#include "VehiclePhysics.h"
#include "VehicleRenderPose.h"

namespace OpenNFS {
    namespace NFS3 { class Simulation; struct RoadRow; struct CollisionVehicle; }
    // Raycasting Data
    enum RayDirection : uint8_t {
        LEFT_RAY = 0,
        FORWARD_LEFT_RAY = 8,
        FORWARD_RAY = 9,
        FORWARD_RIGHT_RAY = 10,
        RIGHT_RAY = 18,
    };

    constexpr uint8_t kNumRangefinders = 19;
    constexpr float kFarDistance = 5.f;
    constexpr float kAngleBetweenRays = 10.f;
    constexpr float kCastDistance = 1.f;

    enum Wheels : uint8_t {
        FRONT_LEFT = 0,
        FRONT_RIGHT,
        REAR_LEFT,
        REAR_RIGHT
    };

    struct VehicleState {
        // Accel/Brakes (Bullet: Force)
        float gEngineForce{};
        float gBrakingForce{};

        // Accel/Brakes (NFS4: Raw 0 -> 1.0)
        float throttlePedal{};
        float brakePedal{};
        bool handbrake{};
        bool reverseInput{};
        Gear requestedGear{Gear::NEUTRAL};

        // Steering
        float gVehicleSteering{};
        std::optional<float> steeringInput; // Normalized original-model control: positive right.
        bool steerRight{};
        bool steerLeft{};

        // Accessories
        bool headlightsActive;
        bool taillightsActive;

        // Meta
        glm::vec4 colour;
        glm::vec4 colourSecondary;
        glm::vec4 colourInterior{1.f}, colourDriver{1.f};
    };

    struct RangefinderInfo {
        float rangefinders[kNumRangefinders];
        glm::vec3 castPositions[kNumRangefinders];
        glm::vec3 upCastPosition, downCastPosition;
        float upDistance = 0.f, downDistance = 0.f;
    };

    struct RenderInfo {
        bool isMultitexturedModel = false;
        GLuint textureID{};      // TGA texture ID
        GLuint textureArrayID{}; // Multitextured texture ID
    };

    class Car : public VehiclePhysics {
        bool m_automaticTransmission{};
      public:
        explicit Car(LibOpenNFS::Car car, std::string const &_assetPath);
        Car(LibOpenNFS::Car const &car, GLuint textureArrayID, std::string const &_assetPath); // Multitextured car
        ~Car() override;
        void ApplyControls(VehicleControls const &controls) override;
        void DisableAutomaticReverse();
        RaceTelemetry Telemetry() const override;
        PhysicsModel Model() const override { return physicsModel; }
        void BeginStep() override;
        void FinishStep(btDynamicsWorld const *dynamicsWorld, float dt) override;
        void UpdateMeshesToTransform(btTransform const &trans, bool avoidPhysics = false,
                                     VehicleRenderPose::Transforms const *renderPose = nullptr);
        void InterpolateMeshes(float fraction);
        void SetPosition(glm::vec3 position, glm::quat orientation);
        void SetPositionOnRoad(glm::vec3 position, glm::quat orientation) override;
        // Non-owning: the registered vehicle is removed before its physics world dies.
        void SetCollisionWorld(btCollisionWorld const *world) { m_collisionWorld = world; }
        void ApplyAccelerationForce(bool accelerate, bool reverse);
        void ApplyBrakingForce(bool apply);
        void ApplySteeringRight(bool apply);
        void ApplySteeringLeft(bool apply);
        void ApplyGearChange(bool up, bool down);
        void ApplyHandbrakes(bool apply);
        void ToggleHeadlights();
        void ApplyAbsoluteSteerAngle(float targetAngle);
        [[nodiscard]] float GetCarBodyOrientation() const;
        void SetColour(LibOpenNFS::Car::Colour const &paint) {
            vehicleState.colour = paint.colour;
            vehicleState.colourSecondary = paint.colourSecondary;
            vehicleState.colourInterior = paint.colourInterior;
            vehicleState.colourDriver = paint.colourDriver;
        }
        [[nodiscard]] float GetSpeedKmHour() const override;

        // Physics Engine registration
        void SetBulletTransmission(bool automatic) {
            m_automaticTransmission = automatic;
            vehicleState.requestedGear = automatic ? Gear::GEAR_1 : Gear::NEUTRAL;
        }
        void SetPhysicsVehicle(std::unique_ptr<btRaycastVehicle> &&vehicle);
        void SetNFS3Roads(std::shared_ptr<std::vector<NFS3::RoadRow> const> roads, bool automatic = false);
        void SetNFS4Roads(std::shared_ptr<NFS4::RoadScene const> roads, bool automatic = false);
        void PrepareNFS4Input();
        [[nodiscard]] NFS4::SimulationVehicle *GetNFS4Simulation() const { return m_nfs4Simulation.get(); }
        [[nodiscard]] NFS3::Simulation *GetNFS3Simulation() { return m_nfs3Simulation.get(); }
        [[nodiscard]] NFS3::Simulation const *GetNFS3Simulation() const { return m_nfs3Simulation.get(); }
        void BeginNFS3Tick();
        void ResolveNFS3RoadCollisions();
        [[nodiscard]] NFS3::CollisionVehicle NFS3CollisionState() const;
        void ApplyNFS3CollisionState(NFS3::CollisionVehicle const &state);
        void SetRaycaster(std::unique_ptr<btVehicleRaycaster> &&vehicleRayCaster) {
            m_vehicleRayCaster = std::move(vehicleRayCaster);
        }

        [[nodiscard]] btRigidBody *GetVehicleRigidBody() const {
            return m_carChassis.get();
        }
        [[nodiscard]] btVehicleRaycaster *GetRaycaster() const {
            return m_vehicleRayCaster.get();
        }
        [[nodiscard]] btRaycastVehicle *GetVehicle() const {
            return m_vehicle.get();
        }

        LibOpenNFS::Car assetData;
        std::string assetPath;

        // Car configuration data
        VehicleState vehicleState{};
        RangefinderInfo rangefinderInfo{};
        RenderInfo renderInfo{};
        PhysicsModel physicsModel{};

        // Meshes and Headlights
        Spotlight leftHeadLight;
        Spotlight rightHeadLight;
        GlobalLight leftTailLight;
        GlobalLight rightTailLight;
        std::vector<GLCarModel> miscModels;
        GLCarModel leftFrontWheelModel;
        GLCarModel rightFrontWheelModel;
        GLCarModel leftRearWheelModel;
        GLCarModel rightRearWheelModel;
        GLCarModel carBodyModel;

        // Wheel properties
        btRaycastVehicle::btVehicleTuning tuning;

      private:
        void _ApplyInputs();
        void _LoadTextures();
        void _GenPhysicsShapes();
        void _GenRaycasts(btDynamicsWorld const *dynamicsWorld);
        void _SetModels(std::vector<LibOpenNFS::CarGeometry> &carGeometries);
        void _SetVehicleColour();
        VehicleRenderPose::Transforms CaptureRenderPose() const;
        VehicleRenderPose m_renderPose;

        // Base Physics objects for car
        std::unique_ptr<btDefaultMotionState> m_vehicleMotionState{}; // Retrieving vehicle location in world
        std::unique_ptr<btRigidBody> m_carChassis{};
        btAlignedObjectArray<btCollisionShape *> m_collisionShapes;
        std::unique_ptr<btVehicleRaycaster> m_vehicleRayCaster{}; // Wheel simulation
        btCollisionWorld const *m_collisionWorld{};
        std::unique_ptr<btRaycastVehicle> m_vehicle{};
        std::unique_ptr<NFS3::Simulation> m_nfs3Simulation{};
        std::shared_ptr<NFS4::RoadScene const> m_nfs4Roads;
        std::unique_ptr<NFS4::SimulationVehicle> m_nfs4Simulation;
    };
} // namespace OpenNFS
