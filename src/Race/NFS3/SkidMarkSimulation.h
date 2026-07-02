#pragma once

#include "WheelEffects.h"
#include "../NFS4/WheelMarkTrail.h"
#include "../../Physics/NFS3/NFS3Simulation.h"

namespace OpenNFS::NFS3 {
    // NFS3 emission and strength rules, using High Stakes ribbon geometry.
    inline std::optional<NFS4::SkidMarks::Quad> SampleWheelMark(Simulation const &simulation,
        unsigned wheel, glm::vec3 dimensions, NFS4::WheelMarkTrail &trail) {
        auto vector = [](Vector3 v) { return glm::vec3(v.x, v.y, v.z); };
        auto const &state = simulation.State();
        auto const &basis = simulation.Basis();
        auto const &contact = simulation.WheelContacts()[wheel];
        auto const velocity = vector(state.motion.velocity), angular = vector(state.motion.angularVelocity);
        glm::vec3 const forward{basis[6], basis[7], basis[8]};
        float const speed = std::abs(state.signedPlanarSpeed);
        float const effect = WheelEffectStrength(state.tires.frontSkid, state.tires.rearSkid, wheel,
                                                simulation.Airborne(), simulation.RoadAlignment());
        bool const emitting = EmitsWheelMark(effect, contact.surface, static_cast<unsigned>(simulation.WeatherCondition()));
        int const axleState = wheel < 2 ? PlayerFrontAxleEffectState : int(state.powertrain.wheelspin);
        auto appearance = NFS4::CalculateWheelMarkAppearance(velocity, angular, forward, dimensions, speed,
                                                            0, state.inputs.steering, axleState, wheel < 2);
        appearance.strength = WheelMarkStrength(velocity, angular, forward, speed, axleState);
        return trail.Update(static_cast<std::int32_t>(simulation.TickCount()),
            !simulation.Airborne() && double(simulation.RoadAlignment()) >= .9, contact.onPolygon,
            vector(simulation.WheelContactPositions()[wheel]), {contact.frame[3], contact.frame[4], contact.frame[5]},
            emitting ? NFS4::WheelMarkType::Rubber : NFS4::WheelMarkType::None, appearance);
    }
}
