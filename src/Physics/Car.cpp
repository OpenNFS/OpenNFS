#include "Car.h"
#include "BulletVehicle.h"
#include "../Renderer/GLTexture.h"

#include <utility>

#include "../Scene/Entity.h"
#include "CollisionMasks.h"
#include "VehiclePlacement.h"
#include "NFS3/NFS3CarpAdapter.h"
#include "NFS3/NFS3Simulation.h"
#include "NFS4/NFS4CarpAdapter.h"

namespace OpenNFS {
    namespace {
        NFS3::Matrix3 OriginalBasis(btMatrix3x3 const &basis) {
            NFS3::Matrix3 result;
            for (int column = 0; column < 3; ++column)
                for (int row = 0; row < 3; ++row)
                    result[column * 3 + row] = basis[row][column] * ((column == 0) != (row == 0) ? -1.0f : 1.0f);
            return result;
        }
    }
    // Forward casts should extend further than L/R
    constexpr float kCastDistances[kNumRangefinders] = {1.f, 1.f, 1.f, 1.f, 1.f,  1.5f, 2.f, 3.f, 5.f, 5.f,
                                                        5.f, 3.f, 2.f, 2.f, 1.5f, 1.f,  1.f, 1.f, 1.f};

    Car::Car(LibOpenNFS::Car const &carData, GLuint const textureArrayID, std::string const &_assetPath) : Car(carData, _assetPath) {
        renderInfo.textureArrayID = textureArrayID;
        renderInfo.isMultitexturedModel = true;
    }

    Car::Car(LibOpenNFS::Car carData, std::string const &_assetPath) : assetData(std::move(carData)), assetPath(_assetPath) {
        if (assetData.tag == NFSVersion::NFS_3 && assetData.metadata.meshes.size() < 5)
            throw std::invalid_argument("NFS3 vehicle requires a body and four wheel meshes");
        // Load in vehicle texture data to OpenGL
        this->_LoadTextures();

        // Configure performance data
        this->_SetVehicleColour();

        // Map mesh data to car data
        this->_SetModels(assetData.metadata.meshes);

        // Build the Bullet physics representation of the vehicle
        this->_GenPhysicsShapes();
    }

    Car::~Car() {
        // Clean-up bullet collision shapes on heap
        for (size_t i = 0; i < m_collisionShapes.size(); i++) {
            delete m_collisionShapes[i];
        }
        m_collisionShapes.clear();
        // And the loaded GL textures
        if (renderInfo.isMultitexturedModel) {
            glDeleteTextures(1, &renderInfo.textureArrayID);
        } else {
            glDeleteTextures(1, &renderInfo.textureID);
        }
    }

    void Car::BeginStep() {
        if (physicsModel == PhysicsModel::NFS3_PC) BeginNFS3Tick();
        else if (physicsModel == PhysicsModel::NFS4_PC) PrepareNFS4Input();
    }

    void Car::FinishStep(btDynamicsWorld const *dynamicsWorld, float const dt) {
        // Update car
        btTransform trans;
        m_vehicleMotionState->getWorldTransform(trans);
        this->UpdateMeshesToTransform(trans);

        // Apply user input
        this->_ApplyInputs();

        // Update raycasts
        this->_GenRaycasts(dynamicsWorld);

        switch (physicsModel) {
        case PhysicsModel::BULLET:
            break;
        case PhysicsModel::NFS3_PC: {
            if (!m_nfs3Simulation) throw std::logic_error("NFS3 physics is not registered with a track");
            m_nfs3Simulation->FinishTick();
            if (m_automaticTransmission)
                vehicleState.requestedGear = static_cast<Gear>(m_nfs3Simulation->State().powertrain.requestedGear);
            auto const &position = m_nfs3Simulation->Position();
            auto const &basis = m_nfs3Simulation->Basis();
            btMatrix3x3 worldBasis;
            for (int column = 0; column < 3; ++column)
                for (int row = 0; row < 3; ++row)
                    worldBasis[row][column] = basis[column * 3 + row] * ((column == 0) != (row == 0) ? -1.0f : 1.0f);
            btTransform const transform(worldBasis, btVector3(-position.x, position.y, position.z));
            m_carChassis->setWorldTransform(transform);
            m_carChassis->setInterpolationWorldTransform(transform);
            m_vehicleMotionState->setWorldTransform(transform);
            auto const &motion = m_nfs3Simulation->State().motion;
            m_carChassis->setLinearVelocity({-motion.velocity.x, motion.velocity.y, motion.velocity.z});
            m_carChassis->setAngularVelocity({motion.angularVelocity.x * SIMD_2_PI, -motion.angularVelocity.y * SIMD_2_PI,
                                              -motion.angularVelocity.z * SIMD_2_PI});
            for (int wheel = 0; wheel < m_vehicle->getNumWheels(); ++wheel) {
                auto &info = m_vehicle->getWheelInfo(wheel);
                info.m_raycastInfo.m_suspensionLength = 0;
                info.m_rotation -= motion.localVelocity.z * dt / info.m_wheelsRadius;
                m_vehicle->updateWheelTransform(wheel, false);
            }
            UpdateMeshesToTransform(transform);
            m_renderPose.Commit(CaptureRenderPose());
            break;
        }
        case PhysicsModel::NFS4_PC: {
            if (!m_nfs4Simulation) throw std::logic_error("NFS4 physics is not registered with a track");
            auto const &state = m_nfs4Simulation->state;
            if (m_automaticTransmission)
                vehicleState.requestedGear = static_cast<Gear>(state.handling.input.direction.requestedGear);
            auto const &body = state.collision.body;
            btMatrix3x3 worldBasis;
            for (int column = 0; column < 3; ++column)
                for (int row = 0; row < 3; ++row)
                    worldBasis[row][column] = body.basis[column * 3 + row] * ((column == 0) != (row == 0) ? -1.0f : 1.0f);
            btTransform const transform(worldBasis, {-body.position.x, body.position.y, body.position.z});
            m_carChassis->setWorldTransform(transform);
            m_carChassis->setInterpolationWorldTransform(transform);
            m_vehicleMotionState->setWorldTransform(transform);
            m_carChassis->setLinearVelocity({-body.velocity.x, body.velocity.y, body.velocity.z});
            m_carChassis->setAngularVelocity({body.angularVelocity.x * SIMD_2_PI, -body.angularVelocity.y * SIMD_2_PI,
                                              -body.angularVelocity.z * SIMD_2_PI});
            for (int wheel = 0; wheel < m_vehicle->getNumWheels(); ++wheel) {
                auto &info = m_vehicle->getWheelInfo(wheel);
                info.m_raycastInfo.m_suspensionLength = 0;
                info.m_rotation -= state.handling.localVelocity.z * dt / info.m_wheelsRadius;
                m_vehicle->updateWheelTransform(wheel, false);
            }
            UpdateMeshesToTransform(transform);
            m_renderPose.Commit(CaptureRenderPose());
            break;
        }
        }
    }

    void Car::BeginNFS3Tick() {
        m_nfs3Simulation->BeginTick({static_cast<std::uint8_t>(vehicleState.throttlePedal * 255),
                                    static_cast<std::uint8_t>(vehicleState.brakePedal * 255),
                                    vehicleState.steeringInput ? static_cast<int>(*vehicleState.steeringInput * 128.f) :
                                        vehicleState.steerRight ? 128 : vehicleState.steerLeft ? -128 : 0},
                                   static_cast<int>(vehicleState.requestedGear), vehicleState.handbrake);
    }
    void Car::PrepareNFS4Input() {
        auto &command = m_nfs4Simulation->command;
        command.throttle = static_cast<std::uint8_t>(std::clamp(vehicleState.throttlePedal, 0.0f, 1.0f) * 255);
        command.brake = static_cast<std::uint8_t>(std::clamp(vehicleState.brakePedal, 0.0f, 1.0f) * 255);
        command.steering = vehicleState.steerRight ? 127 : vehicleState.steerLeft ? -128 : 0;
        int const lastGear = m_nfs4Simulation->parameters.handling.vehicle.input.gears.gearCount - 1;
        vehicleState.requestedGear = static_cast<Gear>(std::clamp(static_cast<int>(vehicleState.requestedGear), 0, lastGear));
        command.gear = static_cast<std::uint8_t>(vehicleState.requestedGear);
        command.handbrake = vehicleState.handbrake;
    }
    void Car::ResolveNFS3RoadCollisions() { m_nfs3Simulation->ResolveRoadCollisions(); }
    NFS3::CollisionVehicle Car::NFS3CollisionState() const {
        if (m_nfs3Simulation) return m_nfs3Simulation->CollisionState();
        auto const &transform = m_carChassis->getWorldTransform();
        auto const p = transform.getOrigin(), v = m_carChassis->getLinearVelocity(), w = m_carChassis->getAngularVelocity();
        auto const &half = assetData.metadata.nfs3ModelHalfSize;
        auto const body = NFS3::PrepareBody(assetData.physicsData.mass, {half.x,half.y,half.z});
        NFS3::CollisionVehicle result;
        result.position = {-p.x(),p.y(),p.z()};
        result.basis = OriginalBasis(transform.getBasis());
        result.halfExtents = body.halfExtents;
        result.mass = body.mass; result.inverseMass = body.inverseMass; result.rotationInertia = body.rotationInertia;
        result.motion.velocity = {-v.x(),v.y(),v.z()};
        result.motion.angularVelocity = {w.x()/SIMD_2_PI,-w.y()/SIMD_2_PI,-w.z()/SIMD_2_PI};
        return result;
    }
    void Car::ApplyNFS3CollisionState(NFS3::CollisionVehicle const &state) {
        if (m_nfs3Simulation) { m_nfs3Simulation->ApplyCollisionState(state); return; }
        auto transform = m_carChassis->getWorldTransform();
        transform.setOrigin({-state.position.x,state.position.y,state.position.z});
        m_carChassis->setWorldTransform(transform);
        m_carChassis->setInterpolationWorldTransform(transform);
        m_vehicleMotionState->setWorldTransform(transform);
        auto const &v = state.motion.velocity, &w = state.motion.angularVelocity;
        m_carChassis->setLinearVelocity({-v.x,v.y,v.z});
        m_carChassis->setAngularVelocity({w.x*SIMD_2_PI,-w.y*SIMD_2_PI,-w.z*SIMD_2_PI});
        m_carChassis->activate();
    }
    void Car::ApplyAccelerationForce(bool const accelerate, bool const reverse) {
        switch (physicsModel) {
        case PhysicsModel::BULLET:
            vehicleState.throttlePedal = accelerate || reverse ? 1.f : 0.f;
            vehicleState.reverseInput = reverse && !accelerate;
            if (accelerate) {
                if (m_vehicle->getCurrentSpeedKmHour() < assetData.physicsData.maxSpeed) {
                    vehicleState.gEngineForce = assetData.physicsData.maxEngineForce;
                    vehicleState.gBrakingForce = 0.f;
                } else {
                    vehicleState.gEngineForce = 0.f;
                }
            } else if (reverse) {
                vehicleState.gEngineForce = -assetData.physicsData.maxEngineForce;
                vehicleState.gBrakingForce = 0.f;
            } else {
                vehicleState.gEngineForce = 0.f;
            }
            break;
        case PhysicsModel::NFS3_PC:
        case PhysicsModel::NFS4_PC:
            vehicleState.throttlePedal = accelerate ? 1.0f : 0.f;
            // Reverse is handled with gears. Reuse reverse key for brakes.
            vehicleState.brakePedal = reverse ? 1.0f : 0.f;
            break;
        }
    }

    void Car::ApplySteeringRight(bool const apply) {
        vehicleState.steeringInput.reset();
        vehicleState.steerRight = apply;
    }

    void Car::ApplySteeringLeft(bool const apply) {
        vehicleState.steeringInput.reset();
        vehicleState.steerLeft = apply;
    }

    void Car::ApplyGearChange(bool const up, bool const down) {
        if (up && vehicleState.requestedGear < (m_automaticTransmission ? Gear::GEAR_1 : Gear::GEAR_6)) {
            vehicleState.requestedGear = static_cast<Gear>(static_cast<int>(vehicleState.requestedGear) + 1);
        } else if (down && vehicleState.requestedGear > Gear::REVERSE) {
            vehicleState.requestedGear = static_cast<Gear>(static_cast<int>(vehicleState.requestedGear) - 1);
        }
    }

    void Car::ApplyHandbrakes(bool const apply) {
        vehicleState.handbrake = apply;
    }

    void Car::ToggleHeadlights() {
        vehicleState.headlightsActive = !vehicleState.headlightsActive;
    }

    void Car::ApplyAbsoluteSteerAngle(float const targetAngle) {
        switch (physicsModel) {
        case PhysicsModel::BULLET: {
            // Allow the update() method to directly utilise this targetAngle value
            assetData.physicsData.absoluteSteer = true;
            // NN will always produce positive value, drop 0.5f from 0 -> 1 step output to allow -0.5 to 0.5
            float const finalSteering{targetAngle}; // - 0.5f;
            // Clamp value within steering extents
            vehicleState.gVehicleSteering =
                std::max(-assetData.physicsData.steeringClamp, std::min(finalSteering, assetData.physicsData.steeringClamp));
        } break;
        case PhysicsModel::NFS3_PC:
            // Legacy path following requests a Bullet wheel angle (positive
            // left). Translate at the vehicle boundary into original controls.
            vehicleState.steeringInput = std::clamp(-targetAngle / std::max(assetData.physicsData.steeringClamp, .01f), -1.f, 1.f);
            vehicleState.steerLeft = vehicleState.steerRight = false;
            break;
        case PhysicsModel::NFS4_PC:
            LOG(WARNING) << "Absolute steering mode unavailable with NFS4 PC Physics Model";
            break;
        }
    }

    void Car::ApplyBrakingForce(bool const apply) {
        switch (physicsModel) {
        case PhysicsModel::BULLET:
            vehicleState.brakePedal = apply ? 1.f : 0.f;
            if (apply) {
                vehicleState.gBrakingForce = assetData.physicsData.maxBreakingForce;
            } else {
                vehicleState.gBrakingForce = 0.f;
            }
            break;
        case PhysicsModel::NFS3_PC:
        case PhysicsModel::NFS4_PC:
            vehicleState.brakePedal = apply ? 1.0f : 0;
            break;
        }
        vehicleState.taillightsActive = apply;
    }

    void Car::SetPositionOnRoad(glm::vec3 position, glm::quat orientation) {
        if (physicsModel == PhysicsModel::BULLET && m_collisionWorld) {
            btVector3 low, high;
            m_carChassis->getCollisionShape()->getAabb(btTransform::getIdentity(), low, high);
            btScalar clearance = -low.y();
            for (int i = 0; i < m_vehicle->getNumWheels(); ++i) {
                auto const &wheel = m_vehicle->getWheelInfo(i);
                clearance = btMax(clearance, wheel.m_wheelsRadius + wheel.m_suspensionRestLength1 -
                                             wheel.m_chassisConnectionPointCS.y());
            }
            btVector3 const up = Utils::glmToBullet(orientation * glm::vec3(0, 1, 0));
            if (auto grounded = GroundedVehiclePosition(*m_collisionWorld, Utils::glmToBullet(position), up, clearance))
                position = Utils::bulletToGlm(*grounded);
        }
        SetPosition(position, orientation);
        if (m_nfs4Simulation && m_nfs4Roads) {
            // HS road response starts at GO. Resolve hull clearance here so the
            // car rests above the road throughout the intro.
            auto const &state = m_nfs4Simulation->state;
            auto const &road = state.preparedRoad;
            if (road.contact.polygon >= 0) {
                NFS4::Vector3 const normal{road.frame.basis[3], road.frame.basis[4], road.frame.basis[5]};
                float const clearance = NFS4::RoadClearance(state.collision.body, *m_nfs4Roads,
                    road.contact, road.frame.point, normal);
                if (clearance < 0) {
                    position.y -= clearance; // Same vertical correction as HS recovery placement.
                    SetPosition(position, orientation);
                }
            }
        }
        if (m_nfs3Simulation) {
            // The original road-response stage is gated until GO. Resolve the
            // spawn overlap now, without advancing its clock or powertrain.
            auto const &contact = m_nfs3Simulation->Contact();
            if (contact.onPolygon) {
                auto const body = m_nfs3Simulation->CollisionState();
                NFS3::Vector3 const normal{contact.frame[3], contact.frame[4], contact.frame[5]};
                float const clearance = NFS3::BoxPlaneClearance(body.position, body.basis, body.halfExtents,
                                                               contact.point, normal);
                float const normalLengthSquared = NFS3::Dot(normal, normal);
                if (clearance < 0 && normalLengthSquared > 0) {
                    float const correction = -clearance / normalLengthSquared;
                    position += glm::vec3(-normal.x, normal.y, normal.z) * correction;
                    SetPosition(position, orientation);
                }
            }
        }
    }

    void Car::SetPosition(glm::vec3 const position, glm::quat const orientation) {
        m_carChassis->clearForces();
        m_carChassis->setLinearVelocity(btVector3(0, 0, 0));
        m_carChassis->setAngularVelocity(btVector3(0, 0, 0));
        // Create bullet transform of new positional and directional data
        btTransform const positionTransform{Utils::MakeTransform(position, orientation)};
        m_carChassis->setWorldTransform(positionTransform);
        m_carChassis->setInterpolationWorldTransform(positionTransform);
        m_vehicleMotionState->setWorldTransform(positionTransform);
        m_vehicle->resetSuspension();
        // A teleport invalidates both the chassis interpolation and wheel poses.
        // Original simulations draw wheels at their model attachment points;
        // Bullet uses its suspension rest length until the next contact query.
        for (int wheelIdx = 0; wheelIdx < m_vehicle->getNumWheels(); ++wheelIdx) {
            auto &wheel = m_vehicle->getWheelInfo(wheelIdx);
            if (physicsModel != PhysicsModel::BULLET) wheel.m_raycastInfo.m_suspensionLength = 0;
            wheel.m_rotation = wheel.m_deltaRotation = 0;
            m_vehicle->updateWheelTransform(wheelIdx, false);
        }
        if (auto *vehicle = dynamic_cast<BulletVehicle *>(m_vehicle.get())) {
            vehicle->drivetrain.Reset(static_cast<int>(vehicleState.requestedGear));
            vehicle->output = {};
        }
        if (m_nfs3Simulation) m_nfs3Simulation->Reset({-position.x, position.y, position.z}, OriginalBasis(positionTransform.getBasis()));
        if (m_nfs4Simulation) NFS4::ResetSimulation(*m_nfs4Simulation, *m_nfs4Roads,
            {-position.x, position.y, position.z}, OriginalBasis(positionTransform.getBasis()));

        // Update mesh positions to match new chassis transform
        this->UpdateMeshesToTransform(positionTransform);
        m_renderPose.Reset(CaptureRenderPose());
    }

    float Car::GetCarBodyOrientation() const {
        glm::quat const orientation{carBodyModel.orientation};
        return glm::degrees(atan2(2 * orientation.y * orientation.w - 2 * orientation.x * orientation.z,
                                  1 - 2 * orientation.y * orientation.y - 2 * orientation.z * orientation.z));
    }
    void Car::ApplyControls(VehicleControls const &controls) {
        ApplyAccelerationForce(controls.accelerate, controls.reverse);
        ApplyBrakingForce(controls.brake);
        ApplySteeringRight(controls.right);
        ApplySteeringLeft(controls.left);
        if (controls.steeringAngle) ApplyAbsoluteSteerAngle(*controls.steeringAngle);
        if (controls.gear) vehicleState.requestedGear = *controls.gear;
        ApplyHandbrakes(controls.handbrake);
        ApplyGearChange(controls.shiftUp, controls.shiftDown);
    }
    void Car::DisableAutomaticReverse() {
        if (m_nfs3Simulation) m_nfs3Simulation->DisableAutomaticReverse();
        if (m_nfs4Simulation) m_nfs4Simulation->parameters.handling.vehicle.input.direction.enabled = false;
    }

    float Car::GetSpeedKmHour() const {
        if (m_nfs4Simulation) return m_nfs4Simulation->state.handling.planarSpeed * 3.6f;
        if (m_nfs3Simulation) return m_nfs3Simulation->State().motion.localVelocity.z * 3.6f;
        return m_vehicle->getCurrentSpeedKmHour();
    }

    VehicleRenderPose::Transforms Car::CaptureRenderPose() const {
        VehicleRenderPose::Transforms pose;
        pose[0] = m_carChassis->getWorldTransform();
        for (int i = 0; i < 4; ++i) pose[i+1] = m_vehicle->getWheelInfo(i).m_worldTransform;
        return pose;
    }

    void Car::InterpolateMeshes(float fraction) {
        if (!m_renderPose.Ready() || (physicsModel != PhysicsModel::NFS3_PC && physicsModel != PhysicsModel::NFS4_PC)) return;
        auto const pose = m_renderPose.Sample(fraction);
        UpdateMeshesToTransform(pose[0], false, &pose);
    }

    void Car::UpdateMeshesToTransform(btTransform const &trans, bool const avoidPhysics,
                                     VehicleRenderPose::Transforms const *renderPose) {
        carBodyModel.position =
            Utils::bulletToGlm(trans.getOrigin()) + (carBodyModel.initialPosition * glm::inverse(Utils::bulletToGlm(trans.getRotation())));
        carBodyModel.orientation = Utils::bulletToGlm(trans.getRotation());
        carBodyModel.UpdateMatrices();

        // Might as well apply the body transform to the Miscellaneous models
        for (auto &miscModel : miscModels) {
            miscModel.position =
                Utils::bulletToGlm(trans.getOrigin()) + (miscModel.initialPosition * glm::inverse(Utils::bulletToGlm(trans.getRotation())));
            miscModel.orientation = Utils::bulletToGlm(trans.getRotation());
            miscModel.UpdateMatrices();
        }

        if (avoidPhysics) {
            for (auto wheelIdx = 0; wheelIdx < 4; ++wheelIdx) {
                GLCarModel *wheelToUpdate{nullptr};
                switch (wheelIdx) {
                case FRONT_LEFT:
                    wheelToUpdate = &leftFrontWheelModel;
                    break;
                case FRONT_RIGHT:
                    wheelToUpdate = &rightFrontWheelModel;
                    break;
                case REAR_LEFT:
                    wheelToUpdate = &leftRearWheelModel;
                    break;
                case REAR_RIGHT:
                    wheelToUpdate = &rightRearWheelModel;
                    break;
                default:
                    CHECK_F(false, "More than 4 wheels currently unsupported");
                    break;
                }
                wheelToUpdate->position = wheelToUpdate->initialPosition;
                wheelToUpdate->UpdateMatrices();
            }
            return;
        }

        leftTailLight.active = rightTailLight.active = vehicleState.taillightsActive || vehicleState.headlightsActive;
        float const tailBrightness = vehicleState.taillightsActive ? 1.f : .25f;
        leftTailLight.colour = rightTailLight.colour = glm::vec4(tailBrightness, 0, 0, 1);

        // Update headlight direction vectors to match car body
        glm::quat const carRotation{Utils::bulletToGlm(trans.getRotation())};
        leftHeadLight.direction = Utils::bulletToGlm(trans.getBasis().getColumn(2));
        rightHeadLight.direction = leftHeadLight.direction;
        leftHeadLight.position = Utils::bulletToGlm(trans.getOrigin()) + (carRotation * leftHeadLight.initialPosition);
        rightHeadLight.position = Utils::bulletToGlm(trans.getOrigin()) + (carRotation * rightHeadLight.initialPosition);
        leftTailLight.position = Utils::bulletToGlm(trans.getOrigin()) + (carRotation * leftTailLight.initialPosition);
        rightTailLight.position = Utils::bulletToGlm(trans.getOrigin()) + (carRotation * rightTailLight.initialPosition);

        // Lets go update wheel geometry positions based on physics feedback
        for (auto wheelIdx = 0; wheelIdx < m_vehicle->getNumWheels(); ++wheelIdx) {
            if (!renderPose) m_vehicle->updateWheelTransform(wheelIdx, true);
            btTransform const wheelTrans = renderPose ? (*renderPose)[wheelIdx+1] : m_vehicle->getWheelInfo(wheelIdx).m_worldTransform;
            GLCarModel *wheelToUpdate{nullptr};
            switch (wheelIdx) {
            case FRONT_LEFT:
                wheelToUpdate = &leftFrontWheelModel;
                break;
            case FRONT_RIGHT:
                wheelToUpdate = &rightFrontWheelModel;
                break;
            case REAR_LEFT:
                wheelToUpdate = &leftRearWheelModel;
                break;
            case REAR_RIGHT:
                wheelToUpdate = &rightRearWheelModel;
                break;
            default:
                CHECK_F(false, "More than 4 wheels currently unsupported");
                break;
            }
            wheelToUpdate->position = Utils::bulletToGlm(wheelTrans.getOrigin());
            wheelToUpdate->orientation = Utils::bulletToGlm(wheelTrans.getRotation());
            wheelToUpdate->UpdateMatrices();
        }
    }

    void Car::_ApplyInputs() {

        switch (physicsModel) {
        case PhysicsModel::BULLET:
            if (!assetData.physicsData.absoluteSteer) {
                // update front wheels steering value
                if (vehicleState.steerRight) {
                    vehicleState.gVehicleSteering -= assetData.physicsData.steeringIncrement;
                    if (vehicleState.gVehicleSteering < -assetData.physicsData.steeringClamp) {
                        vehicleState.gVehicleSteering = -assetData.physicsData.steeringClamp;
                    }
                } else if (vehicleState.steerLeft) {
                    vehicleState.gVehicleSteering += assetData.physicsData.steeringIncrement;
                    if (vehicleState.gVehicleSteering > assetData.physicsData.steeringClamp) {
                        vehicleState.gVehicleSteering = assetData.physicsData.steeringClamp;
                    }
                } else {
                    if (vehicleState.gVehicleSteering > 0) {
                        vehicleState.gVehicleSteering -= assetData.physicsData.steeringIncrement;
                    } else if (vehicleState.gVehicleSteering < 0) {
                        vehicleState.gVehicleSteering += assetData.physicsData.steeringIncrement;
                    }
                }
            }
            // Set front wheels steering value
            m_vehicle->setSteeringValue(vehicleState.gVehicleSteering, FRONT_LEFT);
            m_vehicle->setSteeringValue(vehicleState.gVehicleSteering, FRONT_RIGHT);
            // Performance-backed vehicles compute forces at each Bullet substep.
            if (auto *vehicle = static_cast<BulletVehicle *>(m_vehicle.get()); vehicle->drivetrain.HasPerformanceData()) {
                vehicle->throttle = vehicleState.throttlePedal;
                vehicle->brake = vehicleState.brakePedal;
                vehicle->handbrake = vehicleState.handbrake;
                vehicle->requestedGear = vehicleState.reverseInput ? 0 : static_cast<int>(vehicleState.requestedGear);
                break;
            }
            // Fallback for assets without performance tables.
            // Apply engine force to rear wheels (RWD only)
            m_vehicle->applyEngineForce(vehicleState.gEngineForce, REAR_LEFT);
            m_vehicle->setBrake(vehicleState.gBrakingForce, REAR_LEFT);
            m_vehicle->applyEngineForce(vehicleState.gEngineForce, REAR_RIGHT);
            m_vehicle->setBrake(vehicleState.gBrakingForce, REAR_RIGHT);
            break;
        case PhysicsModel::NFS3_PC:
            break; // Consumed by the original fixed-tick simulation.
        case PhysicsModel::NFS4_PC:
            break; // Consumed before the shared original-physics world tick.
        }

    }

    void Car::_LoadTextures() {
        if (!assetData.textures.empty()) {
            std::map<uint32_t, GLTexture> textures;
            for (auto const &[id, texture] : assetData.textures)
                textures.emplace(id, GLTexture::LoadTexture(assetData.tag, texture));
            renderInfo.textureArrayID = GLTexture::MakeTextureArray(textures, false);
            renderInfo.isMultitexturedModel = true;
            return;
        }
        std::stringstream carTexturePath;
        int width, height;
        carTexturePath << CAR_PATH << magic_enum::enum_name(assetData.tag) << "/" << assetPath;

        if (assetData.tag == NFSVersion::NFS_3 || assetData.tag == NFSVersion::NFS_4) {
            carTexturePath << "/car00.tga";
            renderInfo.textureID =
                ImageLoader::LoadImage(carTexturePath.str(), &width, &height, GL_CLAMP_TO_BORDER, GL_LINEAR_MIPMAP_LINEAR);
        } else if (assetData.tag == NFSVersion::MCO) {
            std::stringstream car_alpha_texture_path;
            carTexturePath << "/Textures/0000.BMP";
            car_alpha_texture_path << CAR_PATH << magic_enum::enum_name(assetData.tag) << "/" << assetPath << "/Textures/0000-a.BMP";
            std::vector<uint8_t> imageData;
            if (ImageLoader::LoadBmpWithAlpha(carTexturePath.str().c_str(), car_alpha_texture_path.str().c_str(), imageData, &width,
                                              &height)) {
                glGenTextures(1, &renderInfo.textureID);
                glBindTexture(GL_TEXTURE_2D, renderInfo.textureID);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, imageData.data());
                glGenerateMipmap(GL_TEXTURE_2D);
                glBindTexture(GL_TEXTURE_2D, 0);
            }
        }
    }

    void Car::_GenPhysicsShapes() {
        // Get the size of a wheel
        auto [wheelMinVertex, wheelMaxVertex] = Utils::GenDimensions(leftFrontWheelModel.m_vertices);
        auto wheelSize = glm::vec3((wheelMaxVertex.x - wheelMinVertex.x) / 2, (wheelMaxVertex.y - wheelMinVertex.y) / 2,
                                   (wheelMaxVertex.z - wheelMinVertex.z) / 2);
        assetData.physicsData.wheelRadius = wheelSize.z;
        assetData.physicsData.wheelWidth = wheelSize.x;

        // Generate the chassis collision mesh
        auto [bodyMinVertex, bodyMaxVertex] = Utils::GenDimensions(carBodyModel.m_vertices);
        // Drop size of car chassis vertically to avoid colliding with ground on suspension compression
        bodyMinVertex.y += 0.04f;
        btCollisionShape *chassisShape = new btBoxShape(Utils::glmToBullet((bodyMaxVertex - bodyMinVertex) / 2.f));
        m_collisionShapes.push_back(chassisShape);

        auto *compound = new btCompoundShape();
        btTransform localTrans;
        localTrans.setIdentity();

        // Shift center of Mass
        float centerOfMassShiftY{};
        switch (assetData.tag) {
        case NFSVersion::NFS_3:
        case NFSVersion::NFS_4:
        case NFSVersion::MCO:
            centerOfMassShiftY = 0.f;
            break;
        case NFSVersion::NFS_3_PS1:
            centerOfMassShiftY = 0.1f;
            break;
        default:
            centerOfMassShiftY = 0.05f;
            break;
        }

        localTrans.setOrigin(btVector3(0.0, centerOfMassShiftY, 0));
        compound->addChildShape(localTrans, chassisShape);

        btVector3 localInertia(0, 0, 0);
        compound->calculateLocalInertia(assetData.physicsData.mass, localInertia);
        m_collisionShapes.push_back(compound);

        // Set initial location of vehicle in the world
        m_vehicleMotionState = std::make_unique<btDefaultMotionState>(
            btTransform(btQuaternion(Utils::glmToBullet(carBodyModel.orientation)), Utils::glmToBullet(carBodyModel.position)));
        btRigidBody::btRigidBodyConstructionInfo cInfo(assetData.physicsData.mass, m_vehicleMotionState.get(), compound, localInertia);
        m_carChassis = std::make_unique<btRigidBody>(cInfo);
        m_carChassis->setUserPointer(this);
        // Bullet damping is a fractional velocity loss per second, not tyre
        // rolling resistance. The old 20% loss could balance engine thrust
        // below the first upshift speed. Keep only a small coast-down loss.
        constexpr float rollingDamping = 0.01f;
        constexpr float angularDamping = 0.2f;
        m_carChassis->setDamping(rollingDamping, angularDamping);
        m_carChassis->setLinearVelocity(btVector3(0, 0, 0));
        m_carChassis->setAngularVelocity(btVector3(0, 0, 0));
        m_carChassis->setActivationState(DISABLE_DEACTIVATION);
    }

    void Car::_GenRaycasts(btDynamicsWorld const *dynamicsWorld) {
        btTransform trans;
        m_vehicleMotionState->getWorldTransform(trans);
        glm::vec3 const carBodyPosition{Utils::bulletToGlm(trans.getOrigin())};
        btVector3 const btCarBodyPosition{Utils::glmToBullet(carBodyPosition)};

        // Get base vectors
        glm::vec3 const carUp{carBodyModel.ModelMatrix * glm::vec4(0, 1, 0, 0)};
        glm::vec3 const carForward{Utils::bulletToGlm(m_vehicle->getForwardVector())};

        for (uint8_t rangeIdx = 0; rangeIdx < kNumRangefinders; ++rangeIdx) {
            // Calculate base vector from -90 + (rangeIdx * kAngleBetweenRays) from car forward vector
            glm::vec3 const castVector =
                carForward * glm::normalize(glm::quat(glm::vec3(0, glm::radians(-90.f + (rangeIdx * kAngleBetweenRays)), 0)));
            // Calculate where the ray will cast out to
            rangefinderInfo.castPositions[rangeIdx] = carBodyPosition + (castVector * kCastDistances[rangeIdx]);
            btVector3 const btCastPosition{Utils::glmToBullet(rangefinderInfo.castPositions[rangeIdx])};

            btCollisionWorld::ClosestRayResultCallback rayCallback(btCarBodyPosition, btCastPosition);
            // Don't Raycast against other opponents for now. Ghost through them. Only interested in VROAD edge.
            rayCallback.m_collisionFilterMask = CollisionMasks::COL_TRACK;
            // Perform the raycast
            dynamicsWorld->rayTest(btCarBodyPosition, btCastPosition, rayCallback);
            // Check whether we hit anything
            if (rayCallback.hasHit()) {
                rangefinderInfo.rangefinders[rangeIdx] =
                    glm::distance(carBodyPosition, Utils::bulletToGlm(rayCallback.m_hitPointWorld));
            } else {
                rangefinderInfo.rangefinders[rangeIdx] = kFarDistance;
            }
        }
        rangefinderInfo.upCastPosition = (carBodyPosition + (carUp * kCastDistance));
        rangefinderInfo.downCastPosition = (carBodyPosition + (-carUp * kCastDistance));

        btCollisionWorld::ClosestRayResultCallback upRayCallback(Utils::glmToBullet(carBodyPosition),
                                                                 Utils::glmToBullet(rangefinderInfo.upCastPosition));
        btCollisionWorld::ClosestRayResultCallback downRayCallback(Utils::glmToBullet(carBodyPosition),
                                                                   Utils::glmToBullet(rangefinderInfo.downCastPosition));
        // Up raycast is used to check for flip over, and also whether inside VROAD
        upRayCallback.m_collisionFilterMask = downRayCallback.m_collisionFilterMask = COL_TRACK;
        dynamicsWorld->rayTest(Utils::glmToBullet(carBodyPosition), Utils::glmToBullet(rangefinderInfo.upCastPosition), upRayCallback);
        dynamicsWorld->rayTest(Utils::glmToBullet(carBodyPosition), Utils::glmToBullet(rangefinderInfo.downCastPosition), downRayCallback);

        if (upRayCallback.hasHit()) {
            rangefinderInfo.upDistance = glm::distance(carBodyPosition, Utils::bulletToGlm(upRayCallback.m_hitPointWorld));
        } else {
            rangefinderInfo.upDistance = kFarDistance;
        }
        if (downRayCallback.hasHit()) {
            rangefinderInfo.downDistance = glm::distance(carBodyPosition, Utils::bulletToGlm(downRayCallback.m_hitPointWorld));
        } else {
            rangefinderInfo.downDistance = kFarDistance;
        }
    }

    // Take the list of Meshes returned by the car loader, and pull the High res wheels and body out for physics to
    // manipulate
    void Car::_SetModels(std::vector<LibOpenNFS::CarGeometry> &carGeometries) {
        CHECK_F(!carGeometries.empty(), "No loaded vehicle geometry for ONFS to attach to a car");
        switch (assetData.tag) {
        case NFSVersion::NFS_1:
            break;
        case NFSVersion::NFS_2_PS1:
        case NFSVersion::NFS_2_SE:
        case NFSVersion::NFS_2:
        case NFSVersion::NFS_3_PS1: {
            if (carGeometries.size() < 3) {
                leftFrontWheelModel = GLCarModel(carGeometries[0]);
                leftFrontWheelModel.Enable();
                rightFrontWheelModel = GLCarModel(carGeometries[0]);
                rightFrontWheelModel.Enable();
                leftRearWheelModel = GLCarModel(carGeometries[0]);
                leftRearWheelModel.Enable();
                rightRearWheelModel = GLCarModel(carGeometries[0]);
                rightRearWheelModel.Enable();

                carBodyModel = GLCarModel(carGeometries[1]);
                carBodyModel.Enable();
            } else {
                for (auto &carGeometry : carGeometries) {
                    if (carGeometry.name == "High Main Body Part") {
                        carBodyModel = GLCarModel(carGeometry);
                        carBodyModel.Enable();
                    } else if (carGeometry.name.find("High Front Left Wheel Part") != std::string::npos) {
                        leftFrontWheelModel = GLCarModel(carGeometry);
                        leftFrontWheelModel.Enable();
                    } else if (carGeometry.name.find("High Front Right Wheel Part") != std::string::npos) {
                        rightFrontWheelModel = GLCarModel(carGeometry);
                        rightFrontWheelModel.Enable();
                    } else if (carGeometry.name.find("High Rear Left Wheel Part") != std::string::npos) {
                        leftRearWheelModel = GLCarModel(carGeometry);
                        leftRearWheelModel.Enable();
                    } else if (carGeometry.name.find("High Rear Right Wheel Part") != std::string::npos) {
                        rightRearWheelModel = GLCarModel(carGeometry);
                        rightRearWheelModel.Enable();
                    } else if (carGeometry.name.find("High") != std::string::npos) {
                        // Everything with "High" in the name is an extra body part, enable it
                        miscModels.emplace_back(carGeometry);
                        miscModels.back().Enable();
                    } else {
                        miscModels.emplace_back(carGeometry);
                    }
                }
            }
        } break;
        case NFSVersion::NFS_3: {
            carBodyModel = GLCarModel(carGeometries[0]);
            carBodyModel.Enable();
            leftFrontWheelModel = GLCarModel(carGeometries[1]);
            leftFrontWheelModel.Enable();
            rightFrontWheelModel = GLCarModel(carGeometries[2]);
            rightFrontWheelModel.Enable();
            leftRearWheelModel = GLCarModel(carGeometries[3]);
            leftRearWheelModel.Enable();
            rightRearWheelModel = GLCarModel(carGeometries[4]);
            rightRearWheelModel.Enable();
            if (carGeometries.size() >= 5) {
                for (size_t partIdx = 5; partIdx < carGeometries.size(); ++partIdx) {
                    miscModels.emplace_back(carGeometries[partIdx]);
                }
            }
        } break;
        case NFSVersion::NFS_4:
            for (auto &carGeometry : carGeometries) {
                if (carGeometry.name == ":HB") {
                    carBodyModel = GLCarModel(carGeometry);
                    carBodyModel.Enable();
                } else if (carGeometry.name == ":HLRW") {
                    leftRearWheelModel = GLCarModel(carGeometry);
                    leftRearWheelModel.Enable();
                } else if (carGeometry.name == ":HLFW") {
                    leftFrontWheelModel = GLCarModel(carGeometry);
                    leftFrontWheelModel.Enable();
                } else if (carGeometry.name == ":HRRW") {
                    rightRearWheelModel = GLCarModel(carGeometry);
                    rightRearWheelModel.Enable();
                } else if (carGeometry.name == ":HRFW") {
                    rightFrontWheelModel = GLCarModel(carGeometry);
                    rightFrontWheelModel.Enable();
                } else if (carGeometry.name.find('O') != std::string::npos) {
                    miscModels.emplace_back(carGeometry);
                } else {
                    miscModels.emplace_back(carGeometry);
                }
            }
            break;
        case NFSVersion::NFS_4_PS1:
            for (auto &carGeometry : carGeometries) {
                if (carGeometry.name.find("Right Body High") != std::string::npos) {
                    carBodyModel = GLCarModel(carGeometry);
                    carBodyModel.Enable();
                } else if (carGeometry.name.find("Rear Left Wheel") != std::string::npos) {
                    leftRearWheelModel = GLCarModel(carGeometry);
                    leftRearWheelModel.Enable();
                } else if (carGeometry.name.find("Front Left Tire") != std::string::npos) {
                    leftFrontWheelModel = GLCarModel(carGeometry);
                    leftFrontWheelModel.Enable();
                } else if (carGeometry.name.find("Rear Right Wheel") != std::string::npos) {
                    rightRearWheelModel = GLCarModel(carGeometry);
                    rightRearWheelModel.Enable();
                } else if (carGeometry.name.find("Front Right Tire") != std::string::npos) {
                    rightFrontWheelModel = GLCarModel(carGeometry);
                    rightFrontWheelModel.Enable();
                } else if (carGeometry.name.find("Left Body High") != std::string::npos) {
                    miscModels.emplace_back(carGeometry);
                    miscModels.back().Enable();
                } else {
                    miscModels.emplace_back(carGeometry);
                }
            }
            break;
        case NFSVersion::MCO:
            for (auto &carGeometry : carGeometries) {
                if (carGeometry.name == ":Hbody") {
                    carBodyModel = GLCarModel(carGeometry);
                    carBodyModel.Enable();
                } else if (carGeometry.name == ":PPLRwheel") {
                    leftRearWheelModel = GLCarModel(carGeometry);
                    leftRearWheelModel.Enable();
                } else if (carGeometry.name == ":PPLFwheel") {
                    leftFrontWheelModel = GLCarModel(carGeometry);
                    leftFrontWheelModel.Enable();
                } else if (carGeometry.name == ":PPRRwheel") {
                    rightRearWheelModel = GLCarModel(carGeometry);
                    rightRearWheelModel.Enable();
                } else if (carGeometry.name == ":PPRFwheel") {
                    rightFrontWheelModel = GLCarModel(carGeometry);
                    rightFrontWheelModel.Enable();
                } else if (carGeometry.name.find(":H") != std::string::npos) {
                    miscModels.emplace_back(carGeometry);
                } else {
                    miscModels.emplace_back(carGeometry);
                }
            }
            break;
        case NFSVersion::NFS_5: {
            for (auto &carGeometry : carGeometries) {
                if (carGeometry.name.find("Body_ig1") != std::string::npos) {
                    carBodyModel = GLCarModel(carGeometry);
                    carBodyModel.Enable();
                } else if (carGeometry.name.find("WheelFront_fe1") != std::string::npos) {
                    leftFrontWheelModel = GLCarModel(carGeometry);
                    leftFrontWheelModel.Enable();
                } else if (carGeometry.name.find("WheelFront_ig1") != std::string::npos) {
                    rightFrontWheelModel = GLCarModel(carGeometry);
                    rightFrontWheelModel.Enable();
                } else if (carGeometry.name.find("WheelRear_fe1") != std::string::npos) {
                    leftRearWheelModel = GLCarModel(carGeometry);
                    leftRearWheelModel.Enable();
                } else if (carGeometry.name.find("WheelRear_ig1") != std::string::npos) {
                    rightRearWheelModel = GLCarModel(carGeometry);
                    rightRearWheelModel.Enable();
                } else {
                    miscModels.emplace_back(carGeometry);
                    // Enable all High LOD ig1 models
                    if ((carGeometry.name.find("ig1") != std::string::npos) && (carGeometry.name.find("Shadow") == std::string::npos)) {
                        miscModels.back().Enable();
                    }
                }
            }
        } break;
        default:
            throw std::runtime_error(std::format("Unsupported NFSVersion {0}", magic_enum::enum_name(assetData.tag)));
        }

        auto const [low, high] = Utils::GenDimensions(carBodyModel.m_vertices);
        auto const center = (low + high) * .5f + carBodyModel.initialPosition;
        auto const half = (high - low) * .5f;
        // Missing markers use a symmetric approximation from the rendered body.
        // Real lamp markers always take precedence, independently for each lamp.
        auto const &lamps = assetData.metadata.lamps;
        leftHeadLight.initialPosition = lamps.frontLeft.value_or(center + glm::vec3(half.x * .75f, 0, half.z));
        rightHeadLight.initialPosition = lamps.frontRight.value_or(center + glm::vec3(-half.x * .75f, 0, half.z));
        leftTailLight.initialPosition = lamps.rearLeft.value_or(center + glm::vec3(half.x * .75f, 0, -half.z));
        rightTailLight.initialPosition = lamps.rearRight.value_or(center + glm::vec3(-half.x * .75f, 0, -half.z));
        leftHeadLight.position = leftHeadLight.initialPosition;
        rightHeadLight.position = rightHeadLight.initialPosition;
        leftTailLight.position = leftTailLight.initialPosition;
        rightTailLight.position = rightTailLight.initialPosition;
        leftHeadLight.innerCutOff = rightHeadLight.innerCutOff = glm::cos(glm::radians(12.5f));
        leftHeadLight.outerCutOff = rightHeadLight.outerCutOff = glm::cos(glm::radians(17.5f));
        leftHeadLight.colour = rightHeadLight.colour = glm::vec4(1, 1, 1, 1);
        leftTailLight.colour = rightTailLight.colour = glm::vec4(1, 0, 0, 1);
        leftTailLight.attenuation = rightTailLight.attenuation = glm::vec4(2, 2, 2, 0);
        leftTailLight.active = rightTailLight.active = false;
    }

    void Car::_SetVehicleColour() {
        // Set car colour
        if (!assetData.metadata.colours.empty()) {
            uint32_t const randomColourIdx{(uint32_t)Utils::RandomFloat(0.f, (float)assetData.metadata.colours.size())};
            SetColour(assetData.metadata.colours[randomColourIdx]);
        } else {
            vehicleState.colour = glm::vec4(Utils::RandomFloat(0.f, 1.f), Utils::RandomFloat(0.f, 1.f), Utils::RandomFloat(0.f, 1.f), 1.0f);
            vehicleState.colourSecondary =
                glm::vec4(Utils::RandomFloat(0.f, 1.f), Utils::RandomFloat(0.f, 1.f), Utils::RandomFloat(0.f, 1.f), 0.0f);
        }
    }

    void Car::SetPhysicsVehicle(std::unique_ptr<btRaycastVehicle> &&vehicle) {
        m_vehicle = std::move(vehicle);
    }
    void Car::SetNFS4Roads(std::shared_ptr<NFS4::RoadScene const> roads, bool automatic) {
        if (assetData.tag != NFSVersion::NFS_4) throw std::invalid_argument("NFS4 physics requires an NFS4 PC car");
        auto const &half = assetData.metadata.nfs4ModelHalfSize;
        if (half.x <= 0 || half.y <= 0 || half.z <= 0) throw std::invalid_argument("Missing NFS4 FCE collision dimensions");
        m_nfs4Roads = std::move(roads);
        m_nfs4Simulation = std::make_unique<NFS4::SimulationVehicle>();
        m_automaticTransmission = automatic;
        vehicleState.requestedGear = automatic ? Gear::GEAR_1 : Gear::NEUTRAL;
        NFS4::CarpOptions options;
        options.directionAssist = automatic;
        options.transmission = automatic ? NFS4::Transmission::Automatic : NFS4::Transmission::Manual;
        m_nfs4Simulation->parameters = NFS4::ParametersFromCarp(assetData.physicsData, options);
        m_nfs4Simulation->parameters.rearEngine = assetData.metadata.nfs4RearEngine;
        auto &collision = m_nfs4Simulation->state.collision;
        collision = NFS4::PrepareCollisionBody(assetData.physicsData.mass, {half.x, half.y, half.z}, 1, .87f);
        collision.vehicle = true;
        collision.body.surfaceResponse = 1;
        auto const &transform = m_carChassis->getWorldTransform();
        auto const &position = transform.getOrigin();
        NFS4::ResetSimulation(*m_nfs4Simulation, *m_nfs4Roads,
            {-position.x(), position.y(), position.z()}, OriginalBasis(transform.getBasis()));
        m_carChassis->setMassProps(0, {0, 0, 0});
        m_carChassis->setCollisionFlags(m_carChassis->getCollisionFlags() |
            btCollisionObject::CF_KINEMATIC_OBJECT | btCollisionObject::CF_NO_CONTACT_RESPONSE);
        m_carChassis->setActivationState(DISABLE_DEACTIVATION);
    }
    void Car::SetNFS3Roads(std::shared_ptr<std::vector<NFS3::RoadRow> const> roads, bool automatic) {
        if (assetData.tag != NFSVersion::NFS_3) throw std::invalid_argument("NFS3 physics requires an NFS3 PC car");
        auto const &size = assetData.metadata.nfs3ModelHalfSize;
        auto body = NFS3::PrepareBody(assetData.physicsData.mass, {size.x, size.y, size.z});
        body.suspensionStiffness = assetData.physicsData.originalSuspensionStiffness;
        m_automaticTransmission = automatic;
        vehicleState.requestedGear = automatic ? Gear::GEAR_1 : Gear::NEUTRAL;
        m_nfs3Simulation = std::make_unique<NFS3::Simulation>(
            NFS3::ParametersFromCarp(assetData.physicsData, automatic ? NFS3::Transmission::Automatic : NFS3::Transmission::Manual, body.inverseYawInertia), body, std::move(roads), true);
        auto const &transform = m_carChassis->getWorldTransform();
        auto const &position = transform.getOrigin();
        m_nfs3Simulation->Reset({-position.x(), position.y(), position.z()}, OriginalBasis(transform.getBasis()));
        // This body is a transform/selection proxy. Original NFS3 owns contact
        // response and integration; Bullet must never resolve it a second time.
        m_carChassis->setMassProps(0, {0, 0, 0});
        m_carChassis->setCollisionFlags(m_carChassis->getCollisionFlags() |
            btCollisionObject::CF_KINEMATIC_OBJECT | btCollisionObject::CF_NO_CONTACT_RESPONSE);
        m_carChassis->setActivationState(DISABLE_DEACTIVATION);
    }
} // namespace OpenNFS
