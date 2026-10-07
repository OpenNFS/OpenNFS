#pragma once
#include "PhysicsModels.h"
#include <Common/NFSVersion.h>

namespace OpenNFS {
    struct PhysicsCompatibility {
        bool supported;
        char const *reason;
    };
    constexpr PhysicsCompatibility CheckPhysicsCompatibility(PhysicsModel model, NFSVersion car, NFSVersion track) {
        if (model == PhysicsModel::BULLET) return {true, ""};
        auto const expected = model == PhysicsModel::NFS3_PC ? NFSVersion::NFS_3 : NFSVersion::NFS_4;
        if (car != expected) return {false, "Original physics requires a car from the matching game"};
        if (track != expected) return {false, "Original physics requires a track from the matching game"};
        return {true, ""};
    }
}
