#include "Entity.h"

#include "../Util/Utils.h"
#include "BulletCollision/CollisionShapes/btBvhTriangleMeshShape.h"
#include "BulletCollision/CollisionShapes/btConvexTriangleMeshShape.h"
#include "Entities/TrackEntity.h"
#include "glm/gtx/rotate_vector.hpp"
#include "glm/gtx/string_cast.hpp"

#include <NFS3/NFS3Loader.h>

namespace OpenNFS {
    constexpr float RoadsidePropMassKg = 100.f;
    Entity::Entity(LibOpenNFS::TrackEntity &track_entity) : GLTrackModel(track_entity.geometry), trackEntity(&track_entity) {
        this->_GenCollisionMesh();
        this->_GenBoundingBox();
    }

    void Entity::_GenCollisionMesh() {
        switch (trackEntity->type) {
        case LibOpenNFS::EntityType::LANE:
            // Not collidable
            break;
        case LibOpenNFS::EntityType::LIGHT:
            m_collisionShape = std::make_unique<btBoxShape>(btVector3(5, 5, 5));
            break;
        case LibOpenNFS::EntityType::ROAD:
        case LibOpenNFS::EntityType::GLOBAL:
        case LibOpenNFS::EntityType::XOBJ:
        case LibOpenNFS::EntityType::OBJ_POLY: {
            if (trackEntity->dynamic) {
                // btBvhTriangleMeshShape doesn't collide when dynamic, use convex triangle mesh
                for (size_t vertIdx = 0; vertIdx < m_vertices.size() - 2; vertIdx += 3) {
                    glm::vec3 triangle0{m_vertices[vertIdx]};
                    glm::vec3 triangle1{m_vertices[vertIdx + 1]};
                    glm::vec3 triangle2{m_vertices[vertIdx + 2]};
                    m_collisionMesh.addTriangle(Utils::glmToBullet(triangle0), Utils::glmToBullet(triangle1), Utils::glmToBullet(triangle2),
                                                false);
                }
                m_collisionShape = std::make_unique<btConvexTriangleMeshShape>(&m_collisionMesh, true);
            } else {
                // TODO: Use passable flags (flags&0x80) of VROAD to work out whether collidable
                for (size_t vertIdx = 0; vertIdx < m_vertices.size() - 2; vertIdx += 3) {
                    glm::vec3 triangle0{m_vertices[vertIdx]};
                    glm::vec3 triangle1{m_vertices[vertIdx + 1]};
                    glm::vec3 triangle2{m_vertices[vertIdx + 2]};
                    m_collisionMesh.addTriangle(Utils::glmToBullet(triangle0), Utils::glmToBullet(triangle1), Utils::glmToBullet(triangle2),
                                                false);
                }
                m_collisionShape = std::make_unique<btBvhTriangleMeshShape>(&m_collisionMesh, true, true);
            }
        } break;
        default:
            CHECK_F(false, "Unable to generate a collision box for entity type: %s", magic_enum::enum_name(trackEntity->type).data());
            return;
        }

        float const entityMass{trackEntity->dynamic ? RoadsidePropMassKg : 0.f};
        btVector3 localInertia(0, 0, 0);

        if (trackEntity->dynamic) {
            m_collisionShape->calculateLocalInertia(entityMass, localInertia);
        }

        m_motionState = std::make_unique<btDefaultMotionState>(
            Utils::MakeTransform(trackEntity->geometry.initialPosition, trackEntity->geometry.orientation));
        rigidBody = std::make_unique<btRigidBody>(
            btRigidBody::btRigidBodyConstructionInfo(entityMass, m_motionState.get(), m_collisionShape.get(), localInertia));
        rigidBody->setFriction(1.f);
        rigidBody->setUserPointer(this);
    }

    void Entity::AnchorProp(bool anchored) {
        if (!Dynamic())
            return;
        btVector3 inertia(0, 0, 0);
        if (!anchored)
            m_collisionShape->calculateLocalInertia(RoadsidePropMassKg, inertia);
        rigidBody->setMassProps(anchored ? 0.f : RoadsidePropMassKg, inertia);
        rigidBody->updateInertiaTensor();
        rigidBody->setCollisionFlags(anchored ? btCollisionObject::CF_KINEMATIC_OBJECT : 0);
        rigidBody->activate(true);
    }

    void Entity::_GenBoundingBox() {
        switch (trackEntity->type) {
        case LibOpenNFS::EntityType::XOBJ:
        case LibOpenNFS::EntityType::OBJ_POLY:
        case LibOpenNFS::EntityType::LANE:
        case LibOpenNFS::EntityType::ROAD:
        case LibOpenNFS::EntityType::GLOBAL: {
            auto [minVertex, maxVertex] = Utils::GenDimensions(m_vertices);
            m_localMinimum = minVertex;
            m_localMaximum = maxVertex;
            m_boundingBox = AABB(minVertex, maxVertex, trackEntity->geometry.initialPosition);
            return;
        }
        case LibOpenNFS::EntityType::LIGHT: {
            auto const *baseLight = dynamic_cast<LibOpenNFS::BaseLight const *>(trackEntity);
            assert(baseLight);
            constexpr DimensionData meshDimensions{glm::vec3(-0.5, -0.5, -0.5), glm::vec3(0.5, 0.5, 0.5)};
            m_boundingBox = AABB(meshDimensions.minVertex, meshDimensions.maxVertex, baseLight->position);
            return;
        }
        default:
            CHECK_F(false, "Shouldn't be adding a %s entity to the AABB tree!", magic_enum::enum_name(trackEntity->type).data());
            break;
        }
    }

    void Entity::Update(float const deltaTime) {
        if (!trackEntity->animation.empty()) {
            m_animationSeconds += std::max(0.f, deltaTime);
            double const frame = m_animationSeconds / trackEntity->animationFrameSeconds;
            auto const current = static_cast<std::size_t>(frame) % trackEntity->animation.size();
            auto const next = (current + 1) % trackEntity->animation.size();
            auto const &a = trackEntity->animation[current], &b = trackEntity->animation[next];
            float const fraction = static_cast<float>(frame - std::floor(frame));
            SetAnimatedPose(glm::mix(a.position, b.position, fraction), glm::mat3_cast(glm::slerp(a.rotation, b.rotation, fraction)));
            return;
        }
        if (m_externalAnimation) return;
        // We don't want to update Entities that aren't dynamic
        if (!trackEntity->dynamic && trackEntity->animKeyframes.empty()) {
            return;
        }

        btTransform trans;
        m_motionState->getWorldTransform(trans);

        if (!trackEntity->animKeyframes.empty()) {
            if (++animFrameCounter >= trackEntity->animDelay) {
                animFrameCounter = 0;
                animKeyframeIndex = (animKeyframeIndex + 1) % trackEntity->animKeyframes.size();
            }

            // Get current and next keyframes for interpolation
            auto const &[pt, quat]{trackEntity->animKeyframes.at(animKeyframeIndex)};
            size_t const nextKeyframeIndex = (animKeyframeIndex + 1) % trackEntity->animKeyframes.size();
            auto const &[ptNext, quat_next]{trackEntity->animKeyframes.at(nextKeyframeIndex)};

            // Calculate interpolation factor (0.0 to 1.0)
            float const t =
                trackEntity->animDelay > 0 ? static_cast<float>(animFrameCounter) / static_cast<float>(trackEntity->animDelay) : 0.f;

            // Interpolate position (lerp)
            glm::vec3 const posStart = LibOpenNFS::Utils::FixedToFloat(pt) * LibOpenNFS::NFS3::TRACK_SCALE_FACTOR;
            glm::vec3 const posEnd = LibOpenNFS::Utils::FixedToFloat(ptNext) * LibOpenNFS::NFS3::TRACK_SCALE_FACTOR;
            position = glm::mix(posStart, posEnd, t);

            // Interpolate orientation (slerp)
            glm::quat const orientStart = glm::normalize(glm::quat(quat.x, quat.y, quat.z, quat.w));
            glm::quat const orientEnd = glm::normalize(glm::quat(quat_next.x, quat_next.y, quat_next.z, quat_next.w));
            // Apply 180 degree Z rotation to convert to ONFS coordinate system
            static glm::quat const zCorrection = glm::angleAxis(glm::radians(180.f), glm::vec3(0.f, 0.f, 1.f));
            orientation = zCorrection * glm::slerp(orientStart, orientEnd, t);
        } else {
            position = Utils::bulletToGlm(trans.getOrigin());
            orientation = Utils::bulletToGlm(trans.getRotation());
            SetAnimatedPose(position, glm::mat3_cast(orientation));
            m_externalAnimation = false; // The rigid body remains the pose owner.
        }

        UpdateMatrices();
    }

    void Entity::SetAnimatedPose(glm::vec3 const &newPosition, glm::mat3 const &basis) {
        m_externalAnimation = true;
        position = newPosition;
        m_animationBasis = basis;
        UpdateMatrices();
        // Rotate all eight local bounds corners. Animation matrices need not be
        // orthonormal, so retaining only position or quaternion is insufficient.
        glm::vec3 minimum = position + basis * m_localMinimum, maximum = minimum;
        for (unsigned corner = 0; corner < 8; ++corner) {
            glm::vec3 const local{corner & 1 ? m_localMaximum.x : m_localMinimum.x,
                                  corner & 2 ? m_localMaximum.y : m_localMinimum.y,
                                  corner & 4 ? m_localMaximum.z : m_localMinimum.z};
            auto const world = position + basis * local;
            minimum = glm::min(minimum, world);
            maximum = glm::max(maximum, world);
        }
        m_boundingBox = AABB(minimum, maximum, glm::vec3(0));
    }

    void Entity::UpdateMatrices() {
        GLTrackModel::UpdateMatrices();
        if (m_externalAnimation) {
            RotationMatrix = glm::mat4(m_animationBasis);
            ModelMatrix = TranslationMatrix * RotationMatrix;
        }
    }

    AABB Entity::GetAABB() const {
        return m_boundingBox;
    }

    glm::vec3 Entity::GetDebugColour() const {
        switch (trackEntity->type) {
        case LibOpenNFS::EntityType::XOBJ:
            return glm::vec3(46, 204, 113) / 255.f;
        case LibOpenNFS::EntityType::OBJ_POLY:
            return glm::vec3(26, 188, 156) / 255.f;
        case LibOpenNFS::EntityType::LANE:
            return glm::vec3(44, 62, 80) / 255.f;
        case LibOpenNFS::EntityType::SOUND:
            return glm::vec3(231, 76, 60) / 255.f;
        case LibOpenNFS::EntityType::LIGHT:
            return glm::vec3(230, 126, 34) / 255.f;
        case LibOpenNFS::EntityType::ROAD:
            return glm::vec3(41, 128, 185) / 255.f;
        case LibOpenNFS::EntityType::GLOBAL:
            return glm::vec3(149, 165, 166) / 255.f;
        case LibOpenNFS::EntityType::CAR:
            return {0, 0, 0};
        case LibOpenNFS::EntityType::VROAD:
            return glm::vec3(243, 156, 18) / 255.f;
        }
        return {0, 0, 0};
    }

    LibOpenNFS::BaseLight *Entity::AsLight() const {
        return dynamic_cast<LibOpenNFS::BaseLight *>(trackEntity);
    }

    LibOpenNFS::EntityType Entity::Type() const {
        return trackEntity->type;
    }

    bool Entity::Collidable() const {
        return trackEntity->collidable;
    }

    bool Entity::Dynamic() const {
        return trackEntity->dynamic;
    }

    bool Entity::Animated() const {
        return !trackEntity->animKeyframes.empty();
    }

    uint32_t Entity::RawFlags() const {
        return trackEntity->flags;
    }

    uint32_t Entity::ID() const {
        return trackEntity->entityID;
    }
} // namespace OpenNFS
