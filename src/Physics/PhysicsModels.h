#pragma once

namespace OpenNFS {
    enum class Gear : int { REVERSE = 0, NEUTRAL, GEAR_1, GEAR_2, GEAR_3, GEAR_4, GEAR_5, GEAR_6 };

    enum class PhysicsModel {
        BULLET,
        NFS3_PC,
        NFS4_PC
    };
} // namespace OpenNFS
