#pragma once
#include "NFS4RigidBody.h"
#include "../Shared/RoadFrameMath.h"
#include "NFS4RoadGeometry.h"
#include "NFS4Random.h"

namespace OpenNFS::NFS4 {
    // Written by the original initializer at 0x00445402 / 0x0044541c.
    inline constexpr float kSteepNormalThreshold = .87f;
    inline constexpr float kContactSpeedThreshold = .5f;
    using ClassicPhysics::BlendRoadFrames; // 0x005073f0
    struct RoadPreparationState {
        RoadContact contact{};
        RoadFrame frame{};
        Vector3 lastRoadPosition{};
        int heading{}, weather{};
        unsigned surfaceFlags{1}, surface{1};
    };
    // 0x004f4310: weather is evaluated against the previous contact before query.
    void PrepareRoad(RoadPreparationState &state, RoadScene const &scene, Vector3 const &position,
                     bool active, bool weatherEnabled, int trackWeather);
    void RefreshRoadFrame(RoadPreparationState &state, RoadScene const &scene); // 0x004f3d60, active body
    // 0x004f4c00. playerVehicle is the original vehicle && flags&4 gate.
    [[nodiscard]] Matrix3 HandlingFrame(Matrix3 const &bodyBasis, Vector3 const &roadNormal,
                                        float alignment, bool playerVehicle);
    [[nodiscard]] float RoadHeight(Vector3 const &position, Matrix3 const &roadBasis,
                                   Vector3 const &planePoint); // 0x004f3dd0 / 0x004e9a50
    struct AerodynamicState {
        bool vehicle{}; // car+6, with a valid performance block
        bool airborne{};
        bool reducedAerodynamics{}; // car flags 0x10
        bool doubledDownforce{}; // car flags 0x200
        float alignment{1};
        float planarSpeed{};
        float downforce{}; // performance+0x204
        float aerodynamicDamage{}; // car+0x578
    };
    void ApplyAerodynamics(Vector3 &velocity, Matrix3 const &bodyBasis,
                           AerodynamicState const &state); // 0x004f60a0
    struct RoadBodyState {
        Vector3 position{}, velocity{}, angularVelocity{};
        Matrix3 basis{kIdentityBasis};
        Vector3 half{}, inertia{}, normalInBody{0,1,0};
        float mass{}, inverseMass{}, bodyResponse{}, surfaceResponse{};
        float clearance{}, planarSpeed{};
        unsigned shape{};
    };
    // 0x004f3fc0, including shape two's five-point road clearance.
    [[nodiscard]] float RoadClearance(RoadBodyState const &body, RoadScene const &scene,
        RoadContact const &contact, Vector3 const &planePoint, Vector3 const &normal);
    // 0x004399d0 / 0x00439ab0. The side types come from virtual-road bytes 0x50/0x51.
    [[nodiscard]] bool HasCeiling(Vector3 const &position, RoadRow const &row,
        unsigned leftType, unsigned rightType, bool polygonCeiling);
    // 0x004f5fd0 after the ceiling-presence and body collision-state gates.
    [[nodiscard]] ContactResult ResolveCeilingContact(RoadBodyState &body, bool airborne, float roadHeight,
        float ceilingHeight, Vector3 const &planePoint, Vector3 const &roadNormal);
    // 0x004f4d90. Front left/right, then rear left/right, in world space.
    // The handling frame can differ from the body's orientation after an impact.
    [[nodiscard]] std::array<Vector3, 4> WheelContactPoints(RoadBodyState const &body,
        Matrix3 const &handlingFrame, Vector3 const &roadNormal, float roadHeight);
    // 0x004f5480, including the predictive polygon query and steep-face impact.
    // The two tuning values are runtime globals 0x00676134 / 0x00676138.
    [[nodiscard]] ContactResult ResolveGroundContact(RoadBodyState &body, RoadScene const &scene,
        RoadContact const &contact, Matrix3 const &roadFrame, float steepNormalThreshold,
        float contactSpeedThreshold);
    // 0x004f4f90. Each corner queries the road from the original contact record;
    // later corners see position/velocity changes made by earlier impacts.
    struct RoadCollisionEvent;
    [[nodiscard]] ContactResult ResolveAirborneContacts(RoadBodyState &body, RoadScene const &scene,
        RoadContact const &contact, RoadCollisionEvent *event = nullptr, std::uint32_t surface = 0);
    // 0x004f36b0 / 0x004f5320. supportAssist is the original player/AI flag gate;
    // it bypasses geometric stability only when the body is nearly upright.
    [[nodiscard]] bool IsBodySupported(RoadBodyState const &body, RoadScene const &scene,
                                       RoadContact const &contact, bool supportAssist);
    struct RoadCollisionEvent {
        float impact{};
        Vector3 point{}, impulse{};
        std::uint32_t flags{}, otherObject{};
    };
    struct LandingParameters {
        bool vehicle{}, hasPerformance{}, applySuspensionTuning{}, supportAssist{};
        float suspensionStiffness{}, suspensionTuning{1};
        std::array<float, 4> suspensionDamage{};
        float contactSpeedThreshold{kContactSpeedThreshold};
        std::uint32_t surface{};
    };
    struct LandingState {
        std::uint16_t airborneTicks{};
        float frontYawResponse{}, rearYawResponse{}; // Original handling outputs +0x510/+0x514.
        RoadCollisionEvent collision{};
    };
    struct BodyOscillationState {
        float pitchAmplitude{};
        int pitchTicks{};
        float rollAmplitude{};
        int rollTicks{};
    };
    // 0x004495e0; amplitudes/countdowns are consumed by 0x0044bd80's body animation.
    void TriggerSettledOscillation(float alignment, std::uint16_t airborneTicks,
                                   BodyOscillationState &oscillation, OriginalRandom &random);
    // 0x004f5b20. Returns true when the original invokes the vehicle-settled
    // callback (0x004495e0); the caller owns its random-dependent effects.
    [[nodiscard]] bool ResolveLanding(RoadBodyState &body, LandingState &state,
        LandingParameters const &parameters, RoadScene const &scene,
        RoadContact const &contact, Matrix3 const &roadFrame);
    struct RoadStepParameters {
        bool active{true}, raceStarted{true};
        bool gravityDisabled{}, reducedGravity{}, skipSceneResponse{}, ceilingBlocked{};
        bool playerVehicle{}, preserveAirborneHandling{};
        float steepNormalThreshold{kSteepNormalThreshold};
        AerodynamicState aerodynamics{};
        LandingParameters landing{};
    };
    struct RoadStepState {
        LandingState landing{};
        BodyOscillationState oscillation{};
        Matrix3 handlingFrame{kIdentityBasis};
        std::array<Vector3,4> wheelContacts{};
        float roadHeight{}, roadOffset{};
        bool leftRoad{}, wheelspin{};
        float lateralVelocity{}, forwardVelocity{}, slip{};
    };
    // 0x004f64e0 and 0x004f63d0. Road/contact cache preparation and the
    // 32/64 Hz dispatcher remain the caller's responsibility.
    void StepRoad(RoadBodyState &body, RoadStepState &state, RoadStepParameters const &parameters,
        RoadScene const &scene, RoadContact const &contact, RoadFrame const &road, OriginalRandom &random);
}
