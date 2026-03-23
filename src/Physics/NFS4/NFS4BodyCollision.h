#pragma once
#include "NFS4RoadResponse.h"
#include <vector>
#include <span>
#include <functional>
#include <bitset>

namespace OpenNFS::NFS4 {
    struct CollisionBody {
        RoadBodyState body{};
        RoadCollisionEvent event{};
        std::uint32_t id{};
        bool disabled{}, airborne{};
        float radius{};
        bool vehicle{};
        std::uint32_t playerIndex{};
    };
    // Physical fields from 0x004f4a20. Shape is the original body-shape code (0..3).
    [[nodiscard]] CollisionBody PrepareCollisionBody(float mass, Vector3 const &half, unsigned shape, float response);
    // 0x0045b4c0. The overlap solver supplies the shared world-space contact.
    void ResolveBodyPairImpulse(CollisionBody &first, CollisionBody &second, Vector3 const &contact);
    // 0x0045c790. One fixed-distance separation step; the overlap solver repeats it.
    void SeparateBodyPair(CollisionBody &first, CollisionBody &second, Vector3 separation);
    struct BodyPairProjection {
        Matrix3 secondExtentInFirst{}, firstExtentInSecond{};
        Vector3 secondCenterInFirst{}, secondCenterInSecond{};
    };
    struct BodyPairContact {
        Vector3 localPoint{}, normal{}, point{};
    };
    enum class BodyContactKind { None, SecondFace, FirstFace, SecondEdgeOrCorner, FirstEdgeOrCorner };
    // 0x0045c320. Called only for edge/corner samples; firstInsideSecond selects
    // which body's local coordinates the accepted sample uses.
    void RefineBodyPairNormal(RoadBodyState const &first, RoadBodyState const &second,
                             bool firstInsideSecond, BodyPairContact &contact);
    // 0x0045c960. At most four contact/separation steps; returns whether any hit.
    [[nodiscard]] bool SeparateBodyOverlap(CollisionBody &first, CollisionBody &second, BodyPairContact &contact);
    // 0x0045d610. Repeats overlap batches, then applies one shared-contact impulse.
    [[nodiscard]] bool ResolveBodyPair(CollisionBody &first, CollisionBody &second, BodyPairContact &contact);
    // 0x0045bc80. Projection data comes from the surrounding overlap iteration.
    [[nodiscard]] BodyContactKind FindBodyPairContact(RoadBodyState const &first, RoadBodyState const &second,
        BodyPairProjection const &projection, BodyPairContact &contact);
    struct BodyCollisionFilter {
        bool multiplayer{}, suppressLocalVehiclePairs{};
        std::uint32_t localPlayerIndex{};
    };
    // 0x0045d680 / 0x0045e1b0. Submit eligible bodies in simulation order.
    // Bodies must remain alive and at stable addresses until the pass is cleared.
    class BodyCollisionPass {
      public:
        void Clear() { m_bodies.clear(); }
        void Submit(CollisionBody &body, BodyCollisionFilter const &filter, BodyPairContact &contact);
      private:
        std::vector<CollisionBody *> m_bodies;
    };

    struct TrackCollisionObject {
        Vector3 position{}, half{}, velocity{};
        Matrix3 basis{kIdentityBasis};
        bool active{}, collidable{};
    };
    // 0x0045d740. Ordered global scenery boxes, including moving-object velocity.
    void ResolveTrackObjects(CollisionBody &body, std::span<TrackCollisionObject const> objects,
                             BodyPairContact &contact);

    enum class RoadsideResponse { None, Solid, Trigger, Broken };
    // 0x0045d690 and the physical response branches of 0x0045d8c0.
    // Object state/animation decides the response before this call.
    [[nodiscard]] bool TouchesRoadsideObject(RoadBodyState const &body, Vector3 const &position, float radius);
    void ResolveRoadsideObject(CollisionBody &body, Vector3 const &position, float radius,
                               RoadsideResponse response);

    struct RoadsideObject {
        std::array<std::int32_t,3> position{}; // Original 16.16 track coordinates.
        std::int16_t radius{};
        std::uint16_t stateIndex{};
        std::uint8_t flags{};
    };
    using RoadsideResponseResolver=std::function<RoadsideResponse(CollisionBody const &, RoadsideObject const &)>;
    // 0x00439520 / 0x0045d8c0: ordered records from the current track block.
    // The resolver owns breakable-object state and runs only after contact gates.
    void ResolveRoadsideObjects(CollisionBody &body, std::span<RoadsideObject const> objects,
                                RoadsideResponseResolver const &resolveResponse);

    struct RoadsideInteraction {
        RoadsideResponse response{RoadsideResponse::None};
        unsigned breakAnimation{}; // Original animation 2 (slow) or 3 (fast); zero means no request.
    };
    // 0x00437ed0 physical state decision. A break consumes the intact state even
    // if the presentation system cannot allocate an animation slot.
    [[nodiscard]] RoadsideInteraction SelectRoadsideResponse(Vector3 const &velocity, unsigned objectFlags,
                                                             bool aiVehicle, bool &broken);

    // Race-owned physical state, shared across duplicate block references and
    // vehicles. Animation allocation is a separate consumer of breakAnimation.
    class RoadsideState {
      public:
        void Reset() { m_broken.reset(); }
        [[nodiscard]] RoadsideInteraction Resolve(CollisionBody const &body, RoadsideObject const &object, bool aiVehicle = false) {
            bool broken = m_broken[object.stateIndex];
            auto const interaction = SelectRoadsideResponse(body.body.velocity, object.flags, aiVehicle, broken);
            m_broken[object.stateIndex] = broken;
            return interaction;
        }
      private:
        std::bitset<65536> m_broken; // Original unsigned 16-bit global object index.
    };

    // 0x0045cf20 physical wall response. Vehicle-specific AI/effects notifications
    // belong to the caller and are emitted only when this returns true.
    [[nodiscard]] bool ResolveWalls(CollisionBody &body, RoadScene const &scene, RoadContact const &contact);

    // 0x004f3e40 physical recovery; true requests the caller's remote-vehicle reset notification.
    [[nodiscard]] bool RecoverOffRoad(CollisionBody &body, RoadScene const &scene, RoadContact const &contact,
                                      Vector3 const &lastRoadPosition, bool recoveryDisabled);

    struct CollisionStepState {
        int cooldown{};
        unsigned networkState{};
        bool active{true}, recoveryDisabled{};
    };
    struct CollisionScene {
        RoadScene const &road;
        std::span<TrackCollisionObject const> globalObjects;
        std::span<RoadsideObject const> roadsideObjects; // Current block's records.
    };
    struct CollisionStepResult { bool wallImpact{}, recovered{}; };
    // 0x0045e2b0. The race owns the shared pair pass and clears it once per tick.
    [[nodiscard]] CollisionStepResult StepCollisions(CollisionBody &body, CollisionStepState &state,
        RoadPreparationState const &road, CollisionScene const &scene, BodyCollisionPass &pairs,
        BodyPairContact &pairContact, BodyCollisionFilter const &filter, RoadsideResponseResolver const &resolveResponse);

}
