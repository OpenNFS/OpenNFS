#pragma once

#include <BulletCollision/BroadphaseCollision/btBroadphaseInterface.h>
#include <BulletCollision/CollisionDispatch/btCollisionDispatcher.h>
#include <BulletCollision/CollisionDispatch/btDefaultCollisionConfiguration.h>
#include <BulletDynamics/ConstraintSolver/btSequentialImpulseConstraintSolver.h>
#include <BulletDynamics/Dynamics/btDiscreteDynamicsWorld.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <optional>
#include <unordered_map>
#include <vector>

#include "../Renderer/BulletDebugDrawer.h"
#include "../Scene/Track.h"
#include "Car.h"
#include "NFS4/NFS4Scenery.h"

namespace OpenNFS {
    struct WorldRay {
        glm::vec3 origin;
        glm::vec3 direction;
    };

    class PhysicsManager {
      public:
        explicit PhysicsManager(std::shared_ptr<Track> const &track);
        ~PhysicsManager();
        void StepSimulation(float dt, std::vector<uint32_t> const &racerResidentTrackblockIDs);
        void RestoreSimulationMeshes();
        void InterpolateVehicleMeshes();
        void UpdateTrackPresentation(float deltaTime);
        void RegisterVehicle(std::shared_ptr<Car> const &car);
        // Race/controller ownership remains outside physics. Captured owners
        // must remain alive while StepSimulation is called.
        void SetNFS4RaceCallbacks(NFS4::SimulationCallbacks callbacks) { m_nfs4Callbacks = std::move(callbacks); }
        void SetRaceStartTick(int tick) { m_nfs4Context.raceStartTick = tick; }
        void SetNFS4PostTick(std::function<void(NFS4::SimulationContext const &)> callback) { m_nfs4PostTick=std::move(callback); }
        // Decisions run at 32 Hz before the 64 Hz integration step.
        void SetNFS3ControlTick(std::function<void()> callback) { m_nfs3ControlTick = std::move(callback); }
        void SetNFS3PostTick(std::function<void()> callback) { m_nfs3PostTick = std::move(callback); }
        [[nodiscard]] std::optional<Entity *> CheckForPicking(double x, double y, glm::mat4 const &viewMatrix,
                                                              glm::mat4 const &projectionMatrix) const;
        [[nodiscard]] btDiscreteDynamicsWorld *GetDynamicsWorld() const;
        [[nodiscard]] NFS4::RoadScene const *GetNFS4RoadScene() const { return m_nfs4Roads.get(); }

        std::shared_ptr<BulletDebugDrawer> debugDrawer;

      private:
        std::shared_ptr<Track> m_track;
        std::vector<std::shared_ptr<Car>> m_activeVehicles;
        std::shared_ptr<std::vector<NFS3::RoadRow> const> m_nfs3Roads;
        double m_nfs3Accumulator{};
        std::uint64_t m_nfs3Tick{};
        std::shared_ptr<NFS4::RoadScene const> m_nfs4Roads;
        double m_nfs4Accumulator{};
        NFS4::SimulationContext m_nfs4Context;
        NFS4::OriginalRandom m_nfs4Random;
        NFS4::SimulationCallbacks m_nfs4Callbacks;
        std::function<void(NFS4::SimulationContext const &)> m_nfs4PostTick;
        std::function<void()> m_nfs3PostTick;
        std::function<void()> m_nfs3ControlTick;
        std::vector<std::vector<NFS4::RoadsideObject>> m_nfs4RoadsideObjects;
        NFS4::RoadsideState m_nfs4RoadsideState;
        NFS4::AnimatedScenery m_nfs4Scenery;
        std::vector<std::vector<std::shared_ptr<Entity>>> m_nfs4AnimatedEntities;
        std::unordered_map<unsigned, std::shared_ptr<Entity>> m_nfs4Props;
        double m_scenerySeconds{};
        void UpdateNFS4SceneryModels();
        void StepScenery(float deltaTime);
        // Contact-enabled kinematic shapes let lightweight props react to cars
        // whose original solver owns their motion (and disables Bullet response).
        std::vector<std::unique_ptr<btRigidBody>> m_propCarBodies;

        std::unique_ptr<btBroadphaseInterface> m_pBroadphase;
        std::unique_ptr<btDefaultCollisionConfiguration> m_pCollisionConfiguration;
        std::unique_ptr<btCollisionDispatcher> m_pDispatcher;
        std::unique_ptr<btSequentialImpulseConstraintSolver> m_pSolver;
        std::unique_ptr<btDiscreteDynamicsWorld> m_pDynamicsWorld;
    };
} // namespace OpenNFS
