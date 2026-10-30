#include "VehicleParticles.h"
#include "Agents/CarAgent.h"
#include "../Physics/Car.h"
#include "NFS3/WheelEffects.h"
#include "NFS4/WheelEffects.h"
#include "../Physics/NFS3/NFS3Simulation.h"

namespace OpenNFS {
    void VehicleParticles::UpdateNFS4(std::uint64_t tick, NFS4::RoadScene const &scene,
                                    std::span<std::shared_ptr<CarAgent> const> racers) {
        Advance(tick);
        for (auto const &racer : racers) {
            auto const *simulation = racer->vehicle->GetNFS4Simulation();
            if (!simulation) continue;
            auto const &s = simulation->state;
            auto const &body = s.collision.body;
            NFS4::WheelEffectInput effect;
            effect.roadAlignment = body.normalInBody.y; effect.airborne = s.road.landing.airborneTicks != 0;
            effect.frontSlip = s.handling.tires.frontSlip; effect.rearSlip = s.handling.tires.rearSlip;
            effect.slipRatio = s.handling.slipRatio; effect.speed = body.planarSpeed;
            for (unsigned wheel = 0; wheel < 4; ++wheel) {
                auto const &contact = s.wheelRoads[wheel];
                bool const touching = !effect.airborne && body.normalInBody.y >= .9f && contact.block < scene.blocks.size() &&
                    contact.polygon >= 0 && static_cast<size_t>(contact.polygon) < scene.blocks[contact.block].polygons.size();
                auto const &point = contact.queryPosition;
                WheelParticleInput input{{-point.x, point.y + .02f, point.z},
                    {-body.velocity.x, body.velocity.y, body.velocity.z}, {-body.basis[0], body.basis[1], body.basis[2]},
                    wheel, touching ? unsigned(scene.blocks[contact.block].polygons[contact.polygon].flags & 31) : 0,
                    static_cast<unsigned>(s.preparedRoad.weather), body.planarSpeed, NFS4::WheelEffectStrength(effect, wheel),
                    touching, s.handling.powertrain.wheelspin != 0};
                Emit(tick, input);
            }
        }
    }
    void VehicleParticles::UpdateNFS3(std::span<std::shared_ptr<CarAgent> const> racers) {
        if (racers.empty()) return;
        auto const *player = racers.front()->vehicle->GetNFS3Simulation();
        if (!player) return;
        // The post-tick callback sees the next tick count.
        auto const tick = player->TickCount() - 1;
        Advance(tick);
        for (auto const &racer : racers) {
            auto const *simulation = racer->vehicle->GetNFS3Simulation();
            if (!simulation) continue;
            auto const &s = simulation->State(); auto const &basis = simulation->Basis();
            for (unsigned wheel = 0; wheel < 4; ++wheel) {
                auto const &contact = simulation->WheelContacts()[wheel];
                auto const &point = simulation->WheelContactPositions()[wheel];
                auto const &velocity = s.motion.velocity;
                float const effect = NFS3::WheelEffectStrength(s.tires.frontSkid, s.tires.rearSkid, wheel,
                    simulation->Airborne(), simulation->RoadAlignment());
                Emit(tick, {{-point.x, point.y + .02f, point.z}, {-velocity.x, velocity.y, velocity.z},
                    {-basis[0], basis[1], basis[2]}, wheel, contact.surface, static_cast<unsigned>(simulation->WeatherCondition()),
                    std::abs(s.signedPlanarSpeed), effect * .1f,
                    contact.onPolygon && !simulation->Airborne() && simulation->RoadAlignment() >= .9f, s.powertrain.wheelspin != 0});
            }
        }
    }
}
