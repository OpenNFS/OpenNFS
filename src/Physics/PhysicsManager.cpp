#include "PhysicsManager.h"

#include <ranges>

#include "CollisionMasks.h"
#include "NFS3/NFS3TrackAdapter.h"
#include "NFS3/NFS3Simulation.h"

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
                int collisionMask = COL_RAY | COL_CAR;
                if (!entity->Collidable()) {
                    continue;
                }
                if (entity->Dynamic()) {
                    collisionMask |= COL_TRACK;
                    // Move Rigid body to correct place in world
                    btTransform initialTransform = Utils::MakeTransform(entity->initialPosition, entity->orientation);
                    entity->rigidBody->setWorldTransform(initialTransform);
                    m_pDynamicsWorld->addRigidBody(entity->rigidBody.get(), COL_DYNAMIC_TRACK, collisionMask);
                } else {
                    m_pDynamicsWorld->addRigidBody(entity->rigidBody.get(), COL_TRACK, collisionMask);
                }
            }
        }
    }

    void PhysicsManager::StepSimulation(float const dt, std::vector<uint32_t> const &racerResidentTrackblockIDs) {
        if (m_nfs3Roads) {
            m_nfs3Accumulator += std::max(0.0f, dt);
            constexpr float tick = NFS3::kPositionStepSeconds;
            while (m_nfs3Accumulator >= tick) {
                for (auto const &car : m_activeVehicles) {
                    if (car->physicsModel == PhysicsModel::NFS3_PC) car->BeginNFS3Tick();
                    else car->Update(m_pDynamicsWorld.get(), tick);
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
                    if (car->physicsModel == PhysicsModel::NFS3_PC) car->Update(m_pDynamicsWorld.get(), tick);
                m_pDynamicsWorld->stepSimulation(tick, 0);
                m_nfs3Accumulator -= tick;
            }
        } else {
            for (auto const &car : m_activeVehicles) car->Update(m_pDynamicsWorld.get(), dt);
            m_pDynamicsWorld->stepSimulation(dt, 100);
        }

        auto const racerResidentTrackblockEntities{racerResidentTrackblockIDs | std::views::transform([&](uint32_t const index) -> auto & {
                                                       return m_track->perTrackblockEntities[index];
                                                   }) |
                                                   std::views::join};

        for (auto const &entity : racerResidentTrackblockEntities) {
            entity->Update();
        }
        for (auto const &globalEntity : m_track->globalEntities) {
            globalEntity->Update();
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
        if (car->physicsModel == PhysicsModel::NFS3_PC) {
            if (!m_track->nfs3Collision) throw std::invalid_argument("NFS3 physics requires an NFS3 PC track");
            if (!m_nfs3Roads) m_nfs3Roads = std::make_shared<std::vector<NFS3::RoadRow>>(NFS3::RoadsFromTrack(*m_track->nfs3Collision));
            car->SetNFS3Roads(m_nfs3Roads);
        }
        car->SetRaycaster(std::make_unique<btDefaultVehicleRaycaster>(m_pDynamicsWorld.get()));
        // Bullet model gets the vanilla raycaster. Custom models require our overridden implementation for raycast access outside simulation steps
        if (car->physicsModel == PhysicsModel::BULLET) {
            car->SetPhysicsVehicle(std::make_unique<btRaycastVehicle>(car->tuning, car->GetVehicleRigidBody(), car->GetRaycaster()));
        } else {
            car->SetPhysicsVehicle(std::make_unique<RaycastVehicle>(car->tuning, car->GetVehicleRigidBody(), car->GetRaycaster()));
        }
        car->GetVehicle()->setCoordinateSystem(0, 1, 2);

        m_pDynamicsWorld->getBroadphase()->getOverlappingPairCache()->cleanProxyFromPairs(car->GetVehicleRigidBody()->getBroadphaseHandle(),
                                                                                          m_pDynamicsWorld->getDispatcher());
        m_pDynamicsWorld->addRigidBody(car->GetVehicleRigidBody(), COL_CAR, COL_TRACK | COL_RAY | COL_DYNAMIC_TRACK | COL_CAR);
        if (car->physicsModel != PhysicsModel::NFS3_PC) m_pDynamicsWorld->addVehicle(car->GetVehicle());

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
        for (auto const &car : m_activeVehicles) {
            m_pDynamicsWorld->removeVehicle(car->GetVehicle());
            m_pDynamicsWorld->removeRigidBody(car->GetVehicleRigidBody());
        }
        for (auto const &trackBlockEntities : m_track->perTrackblockEntities) {
            for (auto const &entity : trackBlockEntities) {
                if (!entity->Collidable()) {
                    continue;
                }
                m_pDynamicsWorld->removeRigidBody(entity->rigidBody.get());
            }
        }
    }

} // namespace OpenNFS
