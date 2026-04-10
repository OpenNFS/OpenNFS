#pragma once
#include "AISimulationAdapter.h"
#include "AILanePolicy.h"

namespace OpenNFS::NFS4 {
    struct AIDriverCaches {
        AIPhysicalInputs physical;
        float laneRadius{};
        int lane{};
        bool facingAgainstRace{};
    };

    // Per-active-car cache portion of 0x0044e150, before lap/ranking updates.
    // Contact, handling and road-row frames have distinct original roles.
    inline void UpdateAIDriverCaches(AIDriverCaches &cache, SimulationVehicle const &vehicle,
                                     RoadScene const &scene, bool reversedRace, bool active=true) {
        if (!active) return;
        auto const &state=vehicle.state;
        auto const &body=state.collision.body;
        auto const &frame=state.preparedRoad.frame.basis;
        auto const &row=scene.rows.at(state.preparedRoad.contact.row);
        Vector3 const right{frame[0],frame[1],frame[2]};
        auto projection=[&](unsigned axis) {
            return std::abs(Dot(right,{body.basis[axis],body.basis[axis+1],body.basis[axis+2]}));
        };
        // 0x0044dfd0: ordered sum of three projected half extents.
        float const horizontal=projection(0)*body.half.x;
        float const vertical=projection(3)*body.half.y;
        float const longitudinal=projection(6)*body.half.z;
        cache.laneRadius=longitudinal+(vertical+horizontal);
        Vector3 const offset{body.position.x-row.position.x,body.position.y-row.position.y,body.position.z-row.position.z};
        cache.physical.lateralOffset=Dot(right,offset); // 0x004f67d0
        cache.lane=RoadLane(row,cache.physical.lateralOffset);
        auto const &handlingFrame=state.road.handlingFrame;
        constexpr double kRadiansToTurns=.159154958;
        float const turns=float(std::atan2(double(handlingFrame[6]),double(handlingFrame[8]))*kRadiansToTurns);
        cache.physical.vehicleHeading=int(std::nearbyint(turns*1024));
        cache.physical.signedRoadSpeed=(body.velocity.z*frame[8]+(body.velocity.y*frame[7]+body.velocity.x*frame[6]));
        cache.physical.roadSpeed=std::abs(cache.physical.signedRoadSpeed);
        float const alignment=Dot({body.basis[6],body.basis[7],body.basis[8]}, {row.basis[6],row.basis[7],row.basis[8]});
        cache.facingAgainstRace=reversedRace != (alignment<=0);
    }
}
