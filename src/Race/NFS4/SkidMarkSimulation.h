#pragma once

#include "WheelMarkTrail.h"
#include "../../Physics/NFS4/NFS4Simulation.h"

namespace OpenNFS::NFS4 {
    // Shared by the race adapter and real-asset driving validation. All inputs
    // are authoritative simulation state; no Bullet or presentation pose enters.
    inline std::optional<SkidMarks::Quad> SampleWheelMark(SimulationState const &state, RoadScene const &scene,
        std::uint32_t tick, unsigned wheel, glm::vec3 dimensions, WheelMarkTrail &trail) {
        auto vector = [](Vector3 v) { return glm::vec3(v.x, v.y, v.z); };
        auto const &body = state.collision.body;
        auto const &handling = state.handling;
        WheelEffectInput input;
        input.roadAlignment = body.normalInBody.y;
        input.airborne = state.road.landing.airborneTicks != 0;
        input.frontSlip = handling.tires.frontSlip;
        input.rearSlip = handling.tires.rearSlip;
        input.slipRatio = handling.slipRatio;
        input.speed = body.planarSpeed;
        bool const enabled = !input.airborne && double(input.roadAlignment) >= .9;
        auto const &contact = state.wheelRoads[wheel];
        bool const touching = contact.block < scene.blocks.size() && contact.polygon >= 0 &&
            static_cast<std::size_t>(contact.polygon) < scene.blocks[contact.block].polygons.size();
        unsigned const surface = touching && !input.airborne ?
            scene.blocks[contact.block].polygons[contact.polygon].flags & 31 : state.preparedRoad.surface;
        float const effect = WheelEffectStrength(input, wheel);
        auto const type = SelectWheelMark(effect, surface, state.preparedRoad.weather);
        auto const appearance = CalculateWheelMarkAppearance(vector(body.velocity), vector(body.angularVelocity),
            {body.basis[6], body.basis[7], body.basis[8]}, dimensions, body.planarSpeed, effect,
            handling.input.steering, wheel < 2 ? handling.powertrain.engineBrakingState : handling.powertrain.wheelspin, wheel < 2);
        return trail.Update(static_cast<std::int32_t>(tick), enabled, touching,
            vector(contact.queryPosition), vector(contact.normal), type, appearance);
    }
}
