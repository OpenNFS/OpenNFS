#pragma once

#include "BodyTypes.h"
#include "OriginalFloat.h"
#include <cmath>

namespace OpenNFS::ClassicPhysics {
    // NFS3 0x004b7680 and High Stakes 0x005073f0, verified against both binaries.
    inline Matrix3 BlendRoadFrames(Matrix3 const &first, Matrix3 const &second, float fraction) {
        auto quaternion = [](Matrix3 const &m) {
            std::array<float, 4> q{};
            float const trace = (m[0] + m[4]) + m[8];
            if (trace > 0) {
                float const root = std::sqrt(trace + 1.0f);
                float const scale = 0.5f / root;
                q = {(m[5] - m[7]) * scale, (m[6] - m[2]) * scale, (m[1] - m[3]) * scale, root * 0.5f};
            } else {
                unsigned i = m[0] < m[4] ? 1 : 0;
                if (m[i * 4] < m[8]) i = 2;
                unsigned const j = (i + 1) % 3, k = (j + 1) % 3;
                float root = std::sqrt((m[i * 4] - (m[j * 4] + m[k * 4])) + 1.0f);
                q[i] = root * 0.5f;
                if (root != 0) root = 0.5f / root;
                q[j] = (m[i * 3 + j] + m[j * 3 + i]) * root;
                q[k] = (m[i * 3 + k] + m[k * 3 + i]) * root;
                q[3] = (m[j * 3 + k] - m[k * 3 + j]) * root;
            }
            return q;
        };
        auto const a = quaternion(first);
        auto b = quaternion(second);
        float cosine = ((a[1] * b[1] + a[0] * b[0]) + a[2] * b[2]) + a[3] * b[3];
        if (cosine < 0) { cosine = -cosine; for (auto &value : b) value = -value; }
        float left = 1.0f - fraction, right = fraction;
        if (1.0f - cosine > 0.0001) {
            // Watcom acos (0x004f9482) rounds 1-cos² and its square root
            // before FPATAN, then rounds pi/2-atan back to PC=24.
            float const root = std::sqrt(1.0f - cosine * cosine);
            float const angle = static_cast<float>(1.57079632679489661923 - std::atan2(static_cast<double>(cosine), static_cast<double>(root)));
            float const reciprocal = static_cast<float>(1.0 / std::sin(static_cast<double>(angle)));
            float const leftAngle = MultiplyOriginalConstant(left, angle);
            float const rightAngle = MultiplyOriginalConstant(right, angle);
            left = MultiplyOriginalConstant(reciprocal, std::sin(static_cast<double>(leftAngle)));
            right = MultiplyOriginalConstant(reciprocal, std::sin(static_cast<double>(rightAngle)));
        }
        std::array<float, 4> q;
        for (unsigned i = 0; i < 4; ++i) q[i] = a[i] * left + b[i] * right;
        float const y2 = q[1] * 2.0f, z2 = q[2] * 2.0f;
        float const wx2 = (q[3] * q[0]) * 2.0f;
        float const noX = 1.0f - (q[0] * q[0]) * 2.0f;
        return {(1.0f - q[1] * y2) - q[2] * z2, q[0] * y2 + q[3] * z2, q[0] * z2 - q[3] * y2,
                q[0] * y2 - q[3] * z2, noX - q[2] * z2, q[1] * z2 + wx2,
                q[0] * z2 + q[3] * y2, q[1] * z2 - wx2, noX - q[1] * y2};
    }
}
