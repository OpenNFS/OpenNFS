#include "../../src/Physics/CollisionMasks.h"
#include "Scenarios.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <set>

namespace OpenNFS::Tools {
    void ValidateTrackEffects(OpenNFS::Track &track, PhysicsManager &physics) {
        unsigned animated = 0;
        if (track.Assets().nfsVersion == NFSVersion::NFS_4) {
            std::vector<glm::mat4> before;
            for (auto const &entity : track.globalEntities)
                if (entity->Animated())
                    before.push_back(entity->Model().ModelMatrix);
            if (!before.empty()) {
                bool moved = false;
                for (unsigned tick = 0; tick < 128; ++tick) {
                    physics.StepSimulation(1.f / 64, {});
                    unsigned index = 0;
                    for (auto const &entity : track.globalEntities)
                        if (entity->Animated()) {
                            // Rotation-only animations and complete loops also advance.
                            auto const &initial = before[index++];
                            for (unsigned column = 0; column < 4; ++column)
                                moved |= glm::distance(entity->Model().ModelMatrix[column], initial[column]) > .001f;
                        }
                }
                for (auto const &entity : track.globalEntities)
                    if (entity->Animated()) {
                        auto const box = entity->GetAABB();
                        for (unsigned axis = 0; axis < 3; ++axis)
                            if (!std::isfinite(box.min[axis]) || !std::isfinite(box.max[axis]))
                                throw std::runtime_error("Invalid HS animation bounds");
                    }
                if (!moved)
                    throw std::runtime_error("HS scenery animation did not advance");
                std::cout << "High Stakes animation clock and bounds verified\n";
            }
        }
        std::vector<LibOpenNFS::TrackEntity const *> scenery;
        for (auto const &block : track.Assets().trackBlocks)
            for (auto const &object : block.objects)
                scenery.push_back(&object);
        for (auto const &object : track.Assets().globalObjects)
            scenery.push_back(&object);
        for (auto const *source : scenery) {
            auto const &object = *source;
            if (object.animation.empty())
                continue;
            Entity at60(object), at144(object);
            for (unsigned i = 0; i < 600; ++i)
                at60.Update(1.f / 60);
            for (unsigned i = 0; i < 1440; ++i)
                at144.Update(1.f / 144);
            if (glm::distance(at60.Model().position, at144.Model().position) > .01f)
                throw std::runtime_error("Animation depends on render cadence");
            auto const bounds = at60.GetAABB();
            for (auto vertex : object.geometry.m_vertices) {
                auto const world = glm::vec3(at60.Model().ModelMatrix * glm::vec4(vertex, 1));
                if (glm::any(glm::lessThan(world, bounds.min - glm::vec3(.001f))) ||
                    glm::any(glm::greaterThan(world, bounds.max + glm::vec3(.001f))))
                    throw std::runtime_error("Animation escaped its culling bounds");
            }
            ++animated;
        }
        std::cout << "Verified " << animated << " scenery animations at 60/144 Hz\n";
        for (auto const &block : track.perTrackblockEntities)
            for (auto const &entity : block) {
                if (!entity->Dynamic())
                    continue;
                if (track.Assets().nfsVersion == NFSVersion::NFS_4 && physics.GetNFS4RoadScene()) {
                    if (entity->RigidBody()->getInvMass() != 0.f)
                        throw std::runtime_error("HS prop was not anchored before break");
                    entity->AnchorProp(false);
                }
                auto const start = entity->RigidBody()->getWorldTransform().getOrigin();
                btBoxShape shape(btVector3(1, 1, 1));
                btRigidBody collider(0.f, nullptr, &shape);
                collider.setCollisionFlags(btCollisionObject::CF_KINEMATIC_OBJECT);
                collider.setActivationState(DISABLE_DEACTIVATION);
                btTransform transform;
                transform.setIdentity();
                transform.setOrigin(start - btVector3(5, 0, 0));
                collider.setWorldTransform(transform);
                collider.setInterpolationWorldTransform(transform);
                auto world = physics.GetDynamicsWorld();
                world->addRigidBody(&collider, COL_CAR, COL_DYNAMIC_TRACK);
                for (unsigned tick = 0; tick < 64; ++tick) {
                    transform.setOrigin(start + btVector3(-5 + float(tick) * .125f, 0, 0));
                    collider.setWorldTransform(transform);
                    world->stepSimulation(1.f / 64, 0);
                }
                world->removeRigidBody(&collider);
                entity->Update();
                if ((entity->RigidBody()->getWorldTransform().getOrigin() - start).length() < .1f)
                    throw std::runtime_error("Dynamic prop did not respond to contact");
                if (glm::distance(entity->Model().position,
                                  OpenNFS::Utils::bulletToGlm(entity->RigidBody()->getWorldTransform().getOrigin())) > .001f)
                    throw std::runtime_error("Visible prop did not follow its collision body");
                std::cout << "Validated " << animated << " animated meshes at 60/144 Hz and dynamic prop contact\n";
                return;
            }
    }
} // namespace OpenNFS::Tools
