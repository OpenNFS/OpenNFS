#pragma once
#include <Entities/TrackVRoad.h>
#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>

namespace OpenNFS {
    // Follow connected road segments, not render-block centres. At a bridge,
    // the nearest block origin can belong to a different part of the circuit.
    inline unsigned LocateRoad(std::span<LibOpenNFS::TrackVRoad const> road, glm::vec3 position,
                               std::optional<unsigned> previous = {}) {
        if (road.empty()) return 0;
        unsigned const count = static_cast<unsigned>(road.size());
        auto distanceSquared = [&](unsigned index) {
            auto const start = road[index].position;
            auto const segment = road[(index + 1) % count].position - start;
            float const lengthSquared = glm::dot(segment, segment);
            float const t = lengthSquared > 0 ? std::clamp(glm::dot(position - start, segment) / lengthSquared, 0.f, 1.f) : 0.f;
            auto const offset = position - (start + segment * t);
            return glm::dot(offset, offset);
        };
        unsigned best = previous.value_or(0) % count;
        float distance = distanceSquared(best);
        auto consider = [&](unsigned index) {
            float const candidate = distanceSquared(index);
            if (candidate < distance) { distance = candidate; best = index; }
        };
        if (previous && *previous < count) {
            constexpr int NeighbourSegments = 8;
            for (int offset = -NeighbourSegments; offset <= NeighbourSegments; ++offset) {
                auto index = (std::int64_t(*previous) + offset) % count;
                if (index < 0) index += count;
                consider(static_cast<unsigned>(index));
            }
            // Preserve the road branch through crossings and normal excursions.
            // Large displacements reacquire globally; explicit resets seed the
            // intended segment instead of guessing from the new position.
            constexpr float ReacquireDistance = 25.f;
            if (distance <= ReacquireDistance * ReacquireDistance) return best;
        }
        for (unsigned index = 0; index < count; ++index) consider(index);
        return best;
    }
}
