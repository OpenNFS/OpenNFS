#include "PhysicsManager.h"
#include "PhysicsCompatibility.h"
#include "RaycastVehicle.h"
#include "BulletVehicle.h"

#include <ranges>

#include "CollisionMasks.h"
#include "NFS3/NFS3TrackAdapter.h"
#include "NFS3/NFS3Simulation.h"
#include "NFS4/NFS4TrackAdapter.h"
#include <cctype>
#include <Shared/HRZ/TrackSky.h>

namespace OpenNFS {
    WorldRay ScreenPosToWorldRay(float mouseX, float mouseY, uint32_t screenWidth, uint32_t screenHeight, glm::mat4 ViewMatrix,
                                 glm::mat4 ProjectionMatrix) {
        // The ray Start and End positions, in Normalized Device Coordinates
        glm::vec4 lRayStart_NDC((mouseX / static_cast<float>(screenWidth) - 0.5f) * 2.0f,
                                (mouseY / static_cast<float>(screenHeight) - 0.5f) * 2.0f,
                                -1.0, // The near plane maps to Z=-1 in Normalized Device Coordinates
                                1.0f);
        glm::vec4 lRayEnd_NDC((mouseX / static_cast<float>(screenWidth) - 0.5f) * 2.0f,
                              (mouseY / static_cast<float>(screenHeight) - 0.5f) * 2.0f, 0.0, 1.0f);

        // Faster way (just one inverse)
        glm::mat4 M = glm::inverse(ProjectionMatrix * ViewMatrix);
        glm::vec4 lRayStart_world = M * lRayStart_NDC;
        lRayStart_world /= lRayStart_world.w;
        glm::vec4 lRayEnd_world = M * lRayEnd_NDC;
        lRayEnd_world /= lRayEnd_world.w;

        glm::vec3 lRayDir_world(lRayEnd_world - lRayStart_world);
        lRayDir_world = glm::normalize(lRayDir_world);

        WorldRay worldRay{glm::vec3(lRayStart_world), glm::normalize(lRayDir_world)};

        return worldRay;
    }

    PhysicsManager::PhysicsManager(std::shared_ptr<Track> const &track)
        : debugDrawer(std::make_shared<BulletDebugDrawer>()), m_track(track) {
        if (track->Assets().sky && track->Assets().conditions.weather) {
            m_nfs4Context.weatherEnabled = true;
            m_nfs4Context.trackWeather = static_cast<int>(track->Assets().sky->weather.type);
        }
        m_pBroadphase = std::make_unique<btDbvtBroadphase>();
        // Set up the collision configuration and dispatcher
        m_pCollisionConfiguration = std::make_unique<btDefaultCollisionConfiguration>();
        m_pDispatcher = std::make_unique<btCollisionDispatcher>(m_pCollisionConfiguration.get());
        // The actual physics solver
        m_pSolver = std::make_unique<btSequentialImpulseConstraintSolver>();
        // The world.
        m_pDynamicsWorld = std::make_unique<btDiscreteDynamicsWorld>(m_pDispatcher.get(), m_pBroadphase.get(), m_pSolver.get(),
                                                                     m_pCollisionConfiguration.get());
        m_pDynamicsWorld->setGravity(btVector3(0, -9.81f, 0));
        m_pDynamicsWorld->setDebugDrawer(debugDrawer.get());

        // Register the Track
        for (auto const &trackBlockEntities : track->perTrackblockEntities) {
            for (auto const &entity : trackBlockEntities) {
                int collisionMask = COL_RAY | COL_CAR | COL_DYNAMIC_TRACK;
                if (!entity->Collidable()) {
                    continue;
                }
                if (entity->Dynamic()) {
                    collisionMask |= COL_TRACK;
                    // Move Rigid body to correct place in world
                    btTransform initialTransform = Utils::MakeTransform(entity->Model().initialPosition, entity->Model().orientation);
                    entity->RigidBody()->setWorldTransform(initialTransform);
                    m_pDynamicsWorld->addRigidBody(entity->RigidBody(), COL_DYNAMIC_TRACK, collisionMask);
                    // Authored signs stay planted until a vehicle strikes them.
                    entity->RigidBody()->setActivationState(ISLAND_SLEEPING);
                } else {
                    m_pDynamicsWorld->addRigidBody(entity->RigidBody(), COL_TRACK, collisionMask);
                }
            }
        }
        if (m_track->Assets().nfs4Collision) {
            std::vector<NFS4::SceneryAnimation> animations;
            for (auto const &source : m_track->Assets().collisionAnimations) {
                NFS4::SceneryAnimation animation;
                animation.delay = source.delay;
                animation.collidable = source.collidable;
                animation.half = {source.halfExtent.x, source.halfExtent.y, source.halfExtent.z};
                for (auto const &frame : source.frames) animation.frames.push_back({frame.position, frame.rotation});
                animations.push_back(std::move(animation));
            }
            m_nfs4Scenery = NFS4::AnimatedScenery(std::move(animations));
            for (auto const &animation : m_track->Assets().collisionAnimations) {
                auto &parts = m_nfs4AnimatedEntities.emplace_back();
                for (auto const &entity : m_track->globalEntities)
                    if (entity->Type() == LibOpenNFS::EntityType::GLOBAL && entity->ID() == animation.entityID)
                        parts.push_back(entity);
                if (parts.empty())
                    throw std::runtime_error("Missing NFS4 animated scenery entity");
            }
            for (auto const &block : m_track->perTrackblockEntities)
                for (auto const &entity : block)
                    if (entity->Dynamic())
                        m_nfs4Props.emplace(entity->ID(), entity);
            UpdateNFS4SceneryModels();
        }
    }

    void PhysicsManager::UpdateNFS4SceneryModels() {
        auto const objects = m_nfs4Scenery.Objects();
        for (std::size_t index = 0; index < objects.size(); ++index) {
            auto const &object = objects[index];
            auto const &parts = m_nfs4AnimatedEntities[index];
            // Meshes already reflect local X. Reflect world X as well: S*R*S.
            glm::mat3 basis;
            for (unsigned column = 0; column < 3; ++column)
                for (unsigned row = 0; row < 3; ++row)
                    basis[column][row] = object.basis[column * 3 + row] * ((column == 0) != (row == 0) ? -1.0f : 1.0f);
            for (auto const &entity : parts) {
                entity->SetAnimatedPose({-object.position.x, object.position.y, object.position.z}, basis);
                m_track->cullTree.updateObject(entity);
            }
        }
    }

    void PhysicsManager::RestoreSimulationMeshes() {
        for (auto const &car : m_activeVehicles) car->InterpolateMeshes(1.f);
    }

    void PhysicsManager::InterpolateVehicleMeshes() {
        for (auto const &car : m_activeVehicles) {
            if (car->physicsModel == PhysicsModel::NFS4_PC)
                car->InterpolateMeshes(static_cast<float>(m_nfs4Accumulator / NFS4::kPositionStepSeconds));
            else if (car->physicsModel == PhysicsModel::NFS3_PC)
                car->InterpolateMeshes(static_cast<float>(m_nfs3Accumulator / NFS3::kPositionStepSeconds));
        }
    }

    void PhysicsManager::StepSimulation(float const dt, std::vector<uint32_t> const &racerResidentTrackblockIDs) {
        if (m_nfs4Roads) {
            m_nfs4Accumulator += std::max(0.0f, dt);
            constexpr float tick = NFS4::kPositionStepSeconds;
            std::vector<NFS4::SimulationVehicle *> vehicles;
            for (auto const &car : m_activeVehicles)
                if (car->GetNFS4Simulation()) vehicles.push_back(car->GetNFS4Simulation());
            while (m_nfs4Accumulator >= tick) {
                for (auto const &car : m_activeVehicles)
                    if (car->GetNFS4Simulation()) car->BeginStep();
                NFS4::SimulationScene const scene{
                    *m_nfs4Roads, m_nfs4Scenery.Objects(), m_nfs4RoadsideObjects,
                    [this](NFS4::CollisionBody const &body, NFS4::RoadsideObject const &object) {
                        auto const interaction = m_nfs4RoadsideState.Resolve(body, object, body.playerIndex != 0);
                        if (interaction.breakAnimation) {
                            if (auto found = m_nfs4Props.find(object.stateIndex); found != m_nfs4Props.end()) {
                                auto &entity = *found->second;
                                entity.AnchorProp(false);
                                auto velocity = body.body.velocity;
                                // The original decides when the object breaks. Shared
                                // rigid-body presentation supplies the subsequent tumble.
                                entity.RigidBody()->setLinearVelocity(btVector3(-velocity.x * .5f, 2.f, velocity.z * .5f));
                                entity.RigidBody()->setAngularVelocity(btVector3(velocity.z * .2f, 0, velocity.x * .2f));
                            }
                        }
                        return interaction.response;
                    }};
                m_nfs4Context.raceRunning = static_cast<int>(m_nfs4Context.tick) >= m_nfs4Context.raceStartTick;
                NFS4::StepSimulation(vehicles, scene, m_nfs4Context, m_nfs4Random, m_nfs4Callbacks);
                m_nfs4Scenery.Advance(static_cast<int>(m_nfs4Context.tick));
                for (auto const &car : m_activeVehicles) car->FinishStep(m_pDynamicsWorld.get(), tick);
                StepScenery(tick);
                if (m_nfs4PostTick) m_nfs4PostTick(m_nfs4Context);
                ++m_nfs4Context.tick;
                m_nfs4Accumulator -= tick;
            }
            UpdateNFS4SceneryModels();
        } else if (m_nfs3Roads) {
            m_nfs3Accumulator += std::max(0.0f, dt);
            constexpr float tick = NFS3::kPositionStepSeconds;
            while (m_nfs3Accumulator >= tick) {
                if ((m_nfs3Tick & 1u) == 0 && m_nfs3ControlTick) m_nfs3ControlTick();
                for (auto const &car : m_activeVehicles) {
                    if (car->physicsModel == PhysicsModel::NFS3_PC) car->BeginStep();
                    else car->FinishStep(m_pDynamicsWorld.get(), tick);
                }
                for (std::size_t i = 0; i < m_activeVehicles.size(); ++i) {
                    auto const &car = m_activeVehicles[i];
                    for (std::size_t j = 0; j < i; ++j) {
                        auto const &other = m_activeVehicles[j];
                        auto const *simulation = car->GetNFS3Simulation() ? car->GetNFS3Simulation() : other->GetNFS3Simulation();
                        if (!simulation || !simulation->IsHandlingTick() || car->assetData.tag != NFSVersion::NFS_3 ||
                            other->assetData.tag != NFSVersion::NFS_3) continue;
                        auto first = car->NFS3CollisionState(), second = other->NFS3CollisionState();
                        float const radius = first.rotationInertia + second.rotationInertia;
                        if (std::abs(first.position.z-second.position.z) >= radius ||
                            std::abs(first.position.x-second.position.x) >= radius ||
                            std::abs(first.position.y-second.position.y) >= radius) continue;
                        NFS3::ResolveVehicleCollision(first, second);
                        car->ApplyNFS3CollisionState(first);
                        other->ApplyNFS3CollisionState(second);
                    }
                    if (car->physicsModel == PhysicsModel::NFS3_PC) car->ResolveNFS3RoadCollisions();
                }
                for (auto const &car : m_activeVehicles)
                    if (car->physicsModel == PhysicsModel::NFS3_PC) car->FinishStep(m_pDynamicsWorld.get(), tick);
                StepScenery(tick);
                if (m_nfs3PostTick) m_nfs3PostTick();
                ++m_nfs3Tick;
                m_nfs3Accumulator -= tick;
            }
        } else {
            for (auto const &car : m_activeVehicles) car->FinishStep(m_pDynamicsWorld.get(), dt);
            m_pDynamicsWorld->stepSimulation(dt, 100);
        }

        UpdateTrackPresentation(dt);
    }

    void PhysicsManager::StepScenery(float deltaTime) {
        if (m_propCarBodies.size() != m_activeVehicles.size()) {
            for (auto &body : m_propCarBodies)
                m_pDynamicsWorld->removeRigidBody(body.get());
            m_propCarBodies.clear();
            for (auto const &car : m_activeVehicles) {
                auto source = car->GetVehicleRigidBody();
                auto body = std::make_unique<btRigidBody>(0.f, nullptr, source->getCollisionShape());
                body->setCollisionFlags(btCollisionObject::CF_KINEMATIC_OBJECT);
                body->setActivationState(DISABLE_DEACTIVATION);
                body->setWorldTransform(source->getWorldTransform());
                body->setInterpolationWorldTransform(source->getWorldTransform());
                m_pDynamicsWorld->addRigidBody(body.get(), COL_CAR, COL_DYNAMIC_TRACK);
                m_propCarBodies.push_back(std::move(body));
            }
        }
        for (std::size_t index = 0; index < m_activeVehicles.size(); ++index) {
            auto source = m_activeVehicles[index]->GetVehicleRigidBody();
            auto &body = *m_propCarBodies[index];
            bool const originalSolver = (source->getCollisionFlags() & btCollisionObject::CF_NO_CONTACT_RESPONSE) != 0;
            body.setCollisionFlags(btCollisionObject::CF_KINEMATIC_OBJECT |
                                   (originalSolver ? 0 : btCollisionObject::CF_NO_CONTACT_RESPONSE));
            constexpr float TeleportDistance = 32.f;
            if ((body.getWorldTransform().getOrigin() - source->getWorldTransform().getOrigin()).length2() >
                TeleportDistance * TeleportDistance)
                body.setInterpolationWorldTransform(source->getWorldTransform());
            body.setWorldTransform(source->getWorldTransform());
            m_pDynamicsWorld->updateSingleAabb(&body);
        }
        m_pDynamicsWorld->stepSimulation(deltaTime, 0);
    }

    void PhysicsManager::UpdateTrackPresentation(float dt) {
        if (!m_nfs4Roads && !m_nfs4AnimatedEntities.empty()) {
            m_scenerySeconds += std::max(0.f, dt);
            m_nfs4Scenery.Advance(static_cast<int>(m_scenerySeconds * 64.));
            UpdateNFS4SceneryModels();
        }
        // Animation and dynamic props remain active outside the racers' blocks.
        // Update their world bounds before the next visibility query.
        for (auto const &block : m_track->perTrackblockEntities) {
            for (auto const &entity : block) {
                if (!entity->Animated() && !entity->Dynamic()) {
                    entity->Model().AdvanceTextures(dt);
                    continue;
                }
                entity->Update(dt);
                m_track->cullTree.updateObject(entity);
            }
        }
        for (auto const &entity : m_track->globalEntities) {
            entity->Update(dt);
            if (entity->Animated() || entity->Dynamic())
                m_track->cullTree.updateObject(entity);
        }
    }

    std::optional<Entity *> PhysicsManager::CheckForPicking(double const x, double const y, glm::mat4 const &viewMatrix,
                                                            glm::mat4 const &projectionMatrix) const {
        auto const [origin, direction]{
            ScreenPosToWorldRay(x, y, Config::get().windowSizeX, Config::get().windowSizeY, viewMatrix, projectionMatrix)};
        glm::vec3 const outEnd{origin + direction * 1000.0f};

        btCollisionWorld::ClosestRayResultCallback rayCallback(Utils::glmToBullet(origin), Utils::glmToBullet(outEnd));
        rayCallback.m_collisionFilterMask = COL_TRACK | COL_DYNAMIC_TRACK; // Disable COL_CAR collisions until Entity userpointer support

        m_pDynamicsWorld->rayTest(Utils::glmToBullet(origin), Utils::glmToBullet(outEnd), rayCallback);

        return rayCallback.hasHit() ? static_cast<Entity *>(rayCallback.m_collisionObject->getUserPointer())
                                    : std::optional<Entity *>(std::nullopt);
    }

    void PhysicsManager::RegisterVehicle(std::shared_ptr<Car> const &car) {
        auto const compatibility = CheckPhysicsCompatibility(car->Model(), car->assetData.tag, m_track->Assets().nfsVersion);
        if (!compatibility.supported) throw std::invalid_argument(compatibility.reason);
        car->SetCollisionWorld(m_pDynamicsWorld.get());
        if (car->physicsModel == PhysicsModel::NFS4_PC) {
            if (!m_track->Assets().nfs4Collision) throw std::invalid_argument("NFS4 physics requires an NFS4 PC track");
            if (!m_nfs4Roads) {
                m_nfs4Roads = std::make_shared<NFS4::RoadScene>(NFS4::RoadsFromTrack(*m_track->Assets().nfs4Collision));
                m_nfs4RoadsideObjects = NFS4::RoadsideObjectsFromTrack(*m_track->Assets().nfs4Collision);
                m_nfs4RoadsideState.Reset();
                for (auto const &[index, entity] : m_nfs4Props)
                    entity->AnchorProp(true);
            }
            car->SetNFS4Roads(m_nfs4Roads, m_activeVehicles.empty() && Config::get().race.automaticTransmission);
            auto &collision = car->GetNFS4Simulation()->state.collision;
            collision.id = static_cast<std::uint32_t>(m_activeVehicles.size() + 1);
            collision.playerIndex = static_cast<std::uint32_t>(m_activeVehicles.size());
        }
        if (car->physicsModel == PhysicsModel::NFS3_PC) {
            if (!m_track->Assets().nfs3Collision) throw std::invalid_argument("NFS3 physics requires an NFS3 PC track");
            if (!m_nfs3Roads) m_nfs3Roads = std::make_shared<std::vector<NFS3::RoadRow>>(NFS3::RoadsFromTrack(*m_track->Assets().nfs3Collision));
            car->SetNFS3Roads(m_nfs3Roads, !m_activeVehicles.empty() || Config::get().race.automaticTransmission);
            if (m_track->Assets().sky && m_track->Assets().conditions.weather) {
                using LibOpenNFS::Shared::TrackPrecipitation;
                auto const type = m_track->Assets().sky->weather.type;
                car->GetNFS3Simulation()->SetWeather(type == TrackPrecipitation::Snow ? NFS3::Weather::Snow :
                    type == TrackPrecipitation::Rain ? NFS3::Weather::Rain : NFS3::Weather::Dry);
            }
        }
        car->SetRaycaster(std::make_unique<btDefaultVehicleRaycaster>(m_pDynamicsWorld.get()));
        // Bullet applies drivetrain forces on its own substeps. Original models only use the contact adapter.
        if (car->physicsModel == PhysicsModel::BULLET) {
            bool const automatic = !m_activeVehicles.empty() || Config::get().race.automaticTransmission;
            car->SetBulletTransmission(automatic);
            car->SetPhysicsVehicle(std::make_unique<BulletVehicle>(car->tuning, car->GetVehicleRigidBody(), car->GetRaycaster(),
                                                                 car->assetData.physicsData, automatic));
        } else {
            car->SetPhysicsVehicle(std::make_unique<RaycastVehicle>(car->tuning, car->GetVehicleRigidBody(), car->GetRaycaster()));
        }
        car->GetVehicle()->setCoordinateSystem(0, 1, 2);

        m_pDynamicsWorld->getBroadphase()->getOverlappingPairCache()->cleanProxyFromPairs(car->GetVehicleRigidBody()->getBroadphaseHandle(),
                                                                                          m_pDynamicsWorld->getDispatcher());
        m_pDynamicsWorld->addRigidBody(car->GetVehicleRigidBody(), COL_CAR, COL_TRACK | COL_RAY | COL_DYNAMIC_TRACK | COL_CAR);
        if (car->physicsModel == PhysicsModel::BULLET) m_pDynamicsWorld->addVehicle(car->GetVehicle());

        // Wire up the wheels
        float const wheelRadius{car->assetData.physicsData.wheelRadius};
        btScalar const sRestLength{car->assetData.physicsData.suspensionRestLength};
        btVector3 const wheelDirectionCS0(0, -1, 0);
        btVector3 const wheelAxleCS(-1, 0, 0);
        // Fronties
        car->GetVehicle()->addWheel(Utils::glmToBullet(car->leftFrontWheelModel.position), wheelDirectionCS0, wheelAxleCS, sRestLength,
                                    wheelRadius, car->tuning, true);
        car->GetVehicle()->addWheel(Utils::glmToBullet(car->rightFrontWheelModel.position), wheelDirectionCS0, wheelAxleCS, sRestLength,
                                    wheelRadius, car->tuning, true);
        // Rearies
        car->GetVehicle()->addWheel(Utils::glmToBullet(car->leftRearWheelModel.position), wheelDirectionCS0, wheelAxleCS, sRestLength,
                                    wheelRadius, car->tuning, false);
        car->GetVehicle()->addWheel(Utils::glmToBullet(car->rightRearWheelModel.position), wheelDirectionCS0, wheelAxleCS, sRestLength,
                                    wheelRadius, car->tuning, false);

        for (auto wheelIdx = 0; wheelIdx < car->GetVehicle()->getNumWheels(); ++wheelIdx) {
            btWheelInfo &wheel = car->GetVehicle()->getWheelInfo(wheelIdx);
            wheel.m_suspensionStiffness = car->assetData.physicsData.suspensionStiffness;
            wheel.m_wheelsDampingRelaxation = car->assetData.physicsData.suspensionDamping;
            wheel.m_wheelsDampingCompression = car->assetData.physicsData.suspensionCompression;
            wheel.m_frictionSlip = car->assetData.physicsData.wheelFriction;
            wheel.m_rollInfluence = car->assetData.physicsData.rollInfluence;
        }

        // Add vehicle to active vehicles list so they can be updated on step of physics engine
        m_activeVehicles.push_back(car);
    }

    btDiscreteDynamicsWorld *PhysicsManager::GetDynamicsWorld() const {
        return m_pDynamicsWorld.get();
    }

    PhysicsManager::~PhysicsManager() {
        for (auto &body : m_propCarBodies)
            m_pDynamicsWorld->removeRigidBody(body.get());
        m_propCarBodies.clear();
        for (auto const &car : m_activeVehicles) {
            car->SetCollisionWorld(nullptr);
            m_pDynamicsWorld->removeVehicle(car->GetVehicle());
            m_pDynamicsWorld->removeRigidBody(car->GetVehicleRigidBody());
        }
        for (auto const &trackBlockEntities : m_track->perTrackblockEntities) {
            for (auto const &entity : trackBlockEntities) {
                if (!entity->Collidable()) {
                    continue;
                }
                m_pDynamicsWorld->removeRigidBody(entity->RigidBody());
            }
        }
    }

} // namespace OpenNFS
