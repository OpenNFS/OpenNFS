#pragma once

#include "NFS4RoadResponse.h"

namespace OpenNFS::NFS4 {
    struct VehicleDamage {
        // Front left, front right, rear right, rear left, as in the car record.
        std::array<float,4> suspension{}, wheels{};
        float aerodynamics{}, engine{};
    };

    struct DamageConditions {
        int collisionCooldown{}, damageMode{};
        bool scriptedAI{}, rearEngine{};
        int scriptState{};
    };

    // 0x00449b30. Consumes the pending physical impact before effects clear it.
    void ApplyCollisionDamage(VehicleDamage &damage, RoadBodyState const &body,
                              RoadCollisionEvent const &event, DamageConditions const &conditions);
}
