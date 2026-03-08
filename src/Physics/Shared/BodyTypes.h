#pragma once

#include <array>

namespace OpenNFS::ClassicPhysics {
    struct Vector3 { float x{}, y{}, z{}; };
    using Matrix3 = std::array<float, 9>; // Three consecutive basis vectors.
    inline constexpr Matrix3 kIdentityBasis{1, 0, 0, 0, 1, 0, 0, 0, 1};
}
