#pragma once

#include <BulletCollision/CollisionShapes/btCollisionShape.h>
#include <BulletCollision/CollisionShapes/btTriangleMesh.h>
#include <BulletDynamics/Dynamics/btRigidBody.h>
#include <LinearMath/btDefaultMotionState.h>
#include <memory>

#include "../Physics/AABB.h"
#include "../Physics/IAABB.h"
#include "../Renderer/Models/GLTrackModel.h"
#include "Entities/BaseLight.h"
#include "Entities/TrackEntity.h"

namespace OpenNFS {
    class Entity final : public IAABB {
      public:
        explicit Entity(LibOpenNFS::TrackEntity const &track_entity);
        ~Entity() override = default;
        void Update(float deltaTime = 0.f); // Update Entity position based on Physics engine
        void SetAnimatedPose(glm::vec3 const &position, glm::mat3 const &basis);
        void AnchorProp(bool anchored);
        void UpdateMatrices();
        GLTrackModel &Model() { return m_model; }
        GLTrackModel const &Model() const { return m_model; }
        btRigidBody *RigidBody() const { return m_collision.body.get(); }
        [[nodiscard]] AABB GetAABB() const override;
        [[nodiscard]] glm::vec3 GetDebugColour() const;
        [[nodiscard]] LibOpenNFS::BaseLight *AsLight() const;
        [[nodiscard]] LibOpenNFS::EntityType Type() const;
        [[nodiscard]] bool Collidable() const;
        [[nodiscard]] bool Dynamic() const;
        [[nodiscard]] bool Animated() const;
        [[nodiscard]] LibOpenNFS::TrackBlend Blend() const {
            return trackEntity->blend;
        }
        [[nodiscard]] uint32_t RawFlags() const;
        [[nodiscard]] uint32_t ID() const;


      private:
        GLTrackModel m_model;
        struct CollisionResources {
            // Reverse destruction order: body, motion state, shape, backing mesh.
            btTriangleMesh mesh;
            std::unique_ptr<btCollisionShape> shape;
            std::unique_ptr<btDefaultMotionState> motion;
            std::unique_ptr<btRigidBody> body;
        } m_collision;
        std::unique_ptr<LibOpenNFS::BaseLight> m_light;
        AABB m_boundingBox{};
        glm::vec3 m_localMinimum{}, m_localMaximum{};
        bool m_externalAnimation{};
        glm::mat3 m_animationBasis{1.0f};
        // Reference to the underlying track entity (which may be a BaseLight/TrackLight)
        LibOpenNFS::TrackEntity const *trackEntity{nullptr};

        void _GenCollisionMesh();
        void _GenBoundingBox();

        double m_animationSeconds{};
        size_t animKeyframeIndex{0};
        uint16_t animFrameCounter{0};
    };
} // namespace OpenNFS
