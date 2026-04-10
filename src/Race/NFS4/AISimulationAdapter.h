#pragma once
#include "AIHandlingController.h"
#include "../../Physics/NFS4/NFS4Simulation.h"

namespace OpenNFS::NFS4 {
    // Driver caches differ from generic road-response caches. Race updates own
    // these values (original car+0x818/0x820/0x824 and vehicle heading+0x208).
    struct AIPhysicalInputs {
        float lateralOffset{}, signedRoadSpeed{}, roadSpeed{};
        int vehicleHeading{};
        bool blendSurfaceGrip{};
    };

    // Refresh after road response, and again after an in-handling reset. Keep
    // driver flags, targets, tuning and timers intact while replacing physical
    // inputs from the authoritative simulation body and damage state.
    inline void RefreshAIPhysicalInputs(AIControllerParameters &p, SimulationVehicle const &vehicle,
                                        SimulationContext const &context, AIPhysicalInputs const &inputs) {
        auto const &state=vehicle.state;
        auto const &body=state.collision.body;
        auto const &basis=body.basis;
        auto local=[&](Vector3 const &v,unsigned axis) {
            return (v.x*basis[axis]+v.y*basis[axis+1])+v.z*basis[axis+2];
        };
        p.preparation.disabled=state.collision.disabled;
        p.preparation.raceRunning=context.raceRunning;
        p.preparation.airborne=state.road.landing.airborneTicks!=0;
        p.preparation.roadAlignment=body.normalInBody.y;
        p.preparation.clearance=body.clearance;
        p.preparation.friction=vehicle.parameters.handling.friction;
        p.road.row=state.preparedRoad.contact.row;
        p.road.position=body.position;
        auto const &road=state.preparedRoad.frame.basis;
        p.road.roadRight={road[0],road[1],road[2]};
        p.road.roadSpeed=inputs.roadSpeed;
        p.vehicleHeading=inputs.vehicleHeading;
        p.driving.raceTick=int(context.tick);
        p.forces.vehicleIndex=state.collision.id;
        p.forces.localLateralSpeed=local(body.velocity,0);
        p.forces.rearWheelDamage={state.damage.wheels[2],state.damage.wheels[3]};
        auto &driving=p.forces.driving;
        driving.lateralOffset=inputs.lateralOffset;
        driving.signedRoadSpeed=inputs.signedRoadSpeed;
        driving.planarSpeed=body.planarSpeed;
        driving.localForwardSpeed=local(body.velocity,6);
        driving.localYawVelocity=local(body.angularVelocity,3);
        driving.reversedRace=context.reversedRace;
        driving.frontSuspensionDamage={state.damage.suspension[0],state.damage.suspension[1]};
        driving.frontWheelDamage={state.damage.wheels[0],state.damage.wheels[1]};
        auto &acceleration=driving.acceleration;
        acceleration.roadSpeed=inputs.roadSpeed;
        acceleration.surfaceGrip=AISurfaceGrip(state.preparedRoad.surface,unsigned(state.preparedRoad.weather),inputs.blendSurfaceGrip);
        acceleration.aerodynamicDamage=state.damage.aerodynamics;
        acceleration.engineDamage=state.damage.engine;
        acceleration.rearSuspensionDamage={state.damage.suspension[2],state.damage.suspension[3]};
        acceleration.bodyForwardY=basis[7];
        acceleration.totalRowsTravelled=state.raceProgress.totalRowsTravelled;
    }
}
