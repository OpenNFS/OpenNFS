#include "../../src/Physics/NFS4/NFS4Handling.h"
#include "../../src/Physics/NFS4/NFS4RigidBody.h"
#include "../../src/Physics/NFS4/NFS4RoadResponse.h"
#include <bit>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
    void Require(bool value, char const *message) {
        if (!value) throw std::runtime_error(message);
    }
}
int main() {
    try {
        using namespace OpenNFS::NFS4;
        TorqueCurve curve{};
        curve[0] = 100;
        curve[20] = 600;
        Require(TorqueAtRPM(curve, -100, 0, 1) == 100, "negative RPM clamps to the first sample");
        Require(TorqueAtRPM(curve, 12000, 0, 1) == 600, "over-range RPM clamps rather than extrapolating");
        Require(TorqueAtRPM(curve, 0, 1, 0) == 75 && TorqueAtRPM(curve, 0, 1, 2) == 75,
                "damage reduces torque in both damage-enabled modes");
        Require(TorqueAtRPM(curve, 0, 1, 1) == 100, "other modes bypass engine damage");
        Require(SlipRatio(2, 5) == 0 && SlipRatio(2, -5) == 0 && SlipRatio(2, 4) == 0,
                "original slip cutoff includes five metres per second");
        Require(SignedPlanarSpeed(3, 4) == 5 && SignedPlanarSpeed(3, -4) == -5 && SignedPlanarSpeed(3, 0) == 3,
                "planar speed uses Euclidean magnitude and the original reverse condition");
        Require(!std::signbit(SignedPlanarSpeed(0, 0)), "stationary speed retains positive zero");
        Require(std::signbit(YawResistance(1,30,1000,.001f,2,true)),
                "airborne yaw resistance retains the original negative zero");
        Require(SteeringTurns(256,0,0,360,false,false,{}) == 1 &&
                SteeringTurns(-256,0,0,360,false,false,{}) == -1,
                "High Stakes clamps steering output in both directions");
        std::array<float,4> const rightDamage{0,1,0,1};
        Require(SteeringTurns(128,0,0,30,false,false,rightDamage) < SteeringTurns(128,0,0,30,false,false,{}) &&
                SteeringTurns(-128,0,0,30,false,false,rightDamage) == SteeringTurns(-128,0,0,30,false,false,{}),
                "right-side wheel damage weakens only positive steering");
        Matrix3 basis = kIdentityBasis;
        float accumulated = 0;
        std::uint8_t countdown = 1;
        float const threshold = std::bit_cast<float>(0x37fba882u);
        IntegrateOrientation(basis,{0,threshold * 63,0},accumulated,countdown,64);
        Require(basis == kIdentityBasis && accumulated == 0 && countdown == 1,
                "sub-threshold rotation leaves both basis and normalization state unchanged");
        IntegrateOrientation(basis,{0,threshold * 64,0},accumulated,countdown,64);
        Require(basis != kIdentityBasis && accumulated == 0 && countdown == 64,
                "threshold rotation executes and expired normalization countdown resets to callback frequency");
        Vector3 position{0,1,0}, velocity{0,-10,0}, angular{};
        auto const contact = ResolveBodyPlane(position,velocity,angular,kIdentityBasis,{1,1,2},0,true,1,
                                              {0,0,0},{0,1,0},1000,.001f,{1000,1000,1000},.75f,1,0);
        Require(!contact.approaching && velocity.y == -10,
                "a hull touching the distance threshold does not generate a contact");
        position.y = .9f;
        auto const penetration = ResolveBodyPlane(position,velocity,angular,kIdentityBasis,{1,1,2},0,true,1,
                                                  {0,0,0},{0,1,0},1000,.001f,{1000,1000,1000},.75f,1,0);
        Require(penetration.approaching && penetration.impact > 0 && position.y == 1 && velocity.y > -10,
                "penetrating hull is depenetrated and its approaching velocity receives collision response");
        Matrix3 road = kIdentityBasis;
        road[4] = .1f;
        Require(RoadHeight({1,2,3},road,{0,0,0}) == -32000,
                "road-height sentinel includes the minimum normal-Y boundary");
        AerodynamicState air{true,true,false,false,1,10,.1f,0};
        velocity = {0,0,32};
        ApplyAerodynamics(velocity,kIdentityBasis,air);
        Require(velocity.y == 0 && velocity.z < 32,
                "downforce excludes exactly ten metres per second while airborne drag still applies");
        OriginalRandom random{123};
        BodyOscillationState oscillation{1,2,3,4};
        TriggerSettledOscillation(-1,1,oscillation,random);
        Require(random.state == 123 && oscillation.pitchTicks == 2,
                "airborne bodies do not consume settled-animation randomness");
        TriggerSettledOscillation(1,0,oscillation,random);
        Require(random.state == 123 && oscillation.rollTicks == 4,
                "upright landings preserve the animation and random stream");
        auto expectedRandom = random;
        for (unsigned i = 0; i < 4; ++i) (void)expectedRandom.Next();
        TriggerSettledOscillation(-1,0,oscillation,random);
        Require(random.state == expectedRandom.state && oscillation.pitchTicks >= 24 &&
                oscillation.pitchTicks <= 35 && oscillation.rollTicks >= 24 && oscillation.rollTicks <= 35,
                "inverted settling consumes exactly four draws from the shared stream");
        RoadBodyState supportedBody{};
        supportedBody.half = {1,1,2};
        RoadScene emptyScene{};
        RoadContact emptyContact{};
        Require(IsBodySupported(supportedBody,emptyScene,emptyContact,false),
                "an upright box is geometrically supported without assistance");
        supportedBody.shape = 3;
        Require(!IsBodySupported(supportedBody,emptyScene,emptyContact,false) &&
                IsBodySupported(supportedBody,emptyScene,emptyContact,true),
                "assistance bypasses the shape-three support restriction when upright");
        std::cout << "High Stakes handling and body boundary tests passed\n";
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
