#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>
#include <glm/glm.hpp>

namespace OpenNFS::NFS4::SkidMarks {
    constexpr float MinimumSegmentLength = 0.25f;
    constexpr float MaximumSegmentLength = 8.0f;
    constexpr float RubberHalfWidth = 0.18f;
    constexpr float GroundHalfWidth = RubberHalfWidth * 2.25f;
    constexpr float HeightOffset = 0.075f;
    constexpr float RepeatsPerMetre = 2.0f;
    constexpr float CoordinatesPerMetre = 256.0f;
    constexpr float MaximumBlockDistance = 100.0f;
    constexpr std::size_t MarksPerBlock = 512;

    enum class Material : std::uint8_t { Rubber = 1, Ground = 2 };

    struct Edge {
        glm::vec3 left{}, right{};
    };

    struct Quad {
        Edge start, end;
        std::uint8_t startOpacity{}, endOpacity{}, repeats{1};
        Material material{Material::Rubber};
    };

    // 005399b0: width follows the direction of travel crossed with the road
    // normal. It does not follow the wheel axle, or renormalize the cross product.
    inline Edge MakeEdge(glm::vec3 centre, glm::vec3 previous, glm::vec3 current,
                         glm::vec3 normal, float halfWidth) {
        glm::vec3 direction = current - previous;
        float const length = std::sqrt(direction.z * direction.z + direction.x * direction.x + direction.y * direction.y);
        if (length != 0.f) direction *= 1.f / length;
        glm::vec3 const side = glm::cross(direction, normal) * halfWidth;
        return {centre - side, centre + side};
    }

    // 00539a70: convert the supplied skid strength through the original 16.16
    // intermediate, then clamp to the 15..143 alpha range. Strength is supplied
    // by the car effects logic; it is not the tire-force slip flag itself.
    inline std::uint8_t Opacity(float strength) {
        auto const fixed = static_cast<std::int32_t>(std::nearbyint(strength * 65536.f));
        auto const shifted = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(fixed) << 7);
        return static_cast<std::uint8_t>(std::clamp((shifted >> 16) + 15, 15, 143));
    }

    struct WheelTrail {
        std::int32_t lastTick{};
        Edge edge{};
        glm::vec3 lastPosition{};
        std::uint8_t opacity{};
        bool active{}, firstEdge{};

        // 00539950 is used when contact or the mark material changes.
        void Break() { active = firstEdge = false; }

        // 00539a70. A stopping sample may emit one final quad. A new trail
        // starts with zero opacity, and movement <= 25 cm accumulates until
        // the next accepted sample. Teleports over eight metres break it.
        std::optional<Quad> Sample(std::int32_t tick, glm::vec3 position, glm::vec3 normal,
                                   float strength, float halfWidth, Material material, bool stopping = false) {
            auto const elapsed = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(tick) - static_cast<std::uint32_t>(lastTick));
            if (!stopping && elapsed <= 0) return std::nullopt;
            lastTick = tick;
            if (!active) {
                if (!stopping) {
                    active = firstEdge = true;
                    edge = {position, position};
                    lastPosition = position;
                    opacity = 0;
                }
                return std::nullopt;
            }
            glm::vec3 const delta = lastPosition - position;
            float const distance = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
            std::optional<Quad> result;
            if (distance > MinimumSegmentLength && distance <= MaximumSegmentLength) {
                Edge const next = MakeEdge(position, lastPosition, position, normal, halfWidth);
                if (firstEdge) {
                    edge = MakeEdge(lastPosition, lastPosition, position, normal, halfWidth);
                    firstEdge = false;
                }
                auto const nextOpacity = Opacity(strength);
                auto const repeats = static_cast<std::uint8_t>(std::clamp(int(std::nearbyint(distance * RepeatsPerMetre)), 1, 15));
                result = Quad{edge, next, opacity, nextOpacity, repeats, material};
                edge = next;
                lastPosition = position;
                opacity = nextOpacity;
            }
            if (stopping || distance > MaximumSegmentLength) active = false;
            return result;
        }
    };

    struct StoredQuad {
        std::array<std::array<std::int16_t, 3>, 4> positions{};
        std::uint8_t textureAndRepeats{}, startOpacity{}, endOpacity{};
    };

    // 00521b00 / 00522300: a persistent ring per track block. No wall-clock
    // fading; new marks replace old marks only when the block's pool is full.
    struct BlockMarks {
        glm::vec3 origin{};
        std::array<StoredQuad, MarksPerBlock> marks{};
        std::size_t next{}, count{};
        // Unlike count/next, this changes even when a full ring wraps around.
        std::uint64_t revision{};

        template <class Random>
        bool Add(Quad const &quad, glm::vec3 blockOrigin, Random &random) {
            if (!count) origin = blockOrigin;
            auto nearOrigin = [&](glm::vec3 position) {
                float const x = origin.x - position.x, z = origin.z - position.z;
                return std::sqrt(x * x + z * z) <= MaximumBlockDistance;
            };
            if (!nearOrigin(quad.start.left) || !nearOrigin(quad.end.left)) return false;
            StoredQuad &stored = marks[next];
            std::array<glm::vec3, 4> const vertices{quad.start.left, quad.start.right, quad.end.right, quad.end.left};
            for (std::size_t vertex = 0; vertex < vertices.size(); ++vertex) {
                glm::vec3 position = vertices[vertex];
                position.y += HeightOffset;
                position = (position - origin) * CoordinatesPerMetre;
                for (int axis = 0; axis < 3; ++axis)
                    stored.positions[vertex][axis] = static_cast<std::int16_t>(static_cast<std::int32_t>(std::nearbyint(position[axis])));
            }
            unsigned const texture = quad.material == Material::Ground ? 2 : random.Next() & 1;
            stored.textureAndRepeats = static_cast<std::uint8_t>((std::clamp<unsigned>(quad.repeats, 1, 15) << 4) | texture);
            stored.startOpacity = quad.startOpacity;
            stored.endOpacity = quad.endOpacity;
            next = (next + 1) % MarksPerBlock;
            count = std::min(count + 1, MarksPerBlock);
            ++revision;
            return true;
        }
    };
}
