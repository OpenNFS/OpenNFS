#include "VehicleParticles.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace OpenNFS {
    namespace {
        constexpr float TickSeconds = 1.f / 64.f;
        constexpr float FullTurn = 2.f * std::numbers::pi_v<float>;
        glm::vec4 Colour(std::uint32_t argb) {
            return {float((argb >> 16) & 255), float((argb >> 8) & 255), float(argb & 255), float(argb >> 24)};
        }
    }
    float VehicleParticles::Random() {
        m_random = m_random * 1664525u + 1013904223u;
        return float(m_random >> 8) / 16777216.f;
    }
    unsigned VehicleParticles::ActiveCount() const {
        return static_cast<unsigned>(std::count_if(m_particles.begin(), m_particles.end(), [](auto const &p) { return p.remaining != 0; }));
    }
    void VehicleParticles::Advance(std::uint64_t tick) {
        for (auto &p : m_particles) {
            if (!p.remaining) continue;
            auto const &definition = m_assets.definitions[p.type];
            if (tick & 1) {
                float const age = float(p.lifetime - p.remaining) / p.lifetime;
                if (definition.oscillate) {
                    if (p.turns > .25f) p.spin = -std::abs(p.spin);
                    else if (p.turns < -.25f) p.spin = std::abs(p.spin);
                }
                p.turns += p.spin;
                p.spin *= definition.damping;
                p.size = std::max(0.f, p.initialSize + p.growth * age);
                if (tick & 2) {
                    p.velocity.x += std::sin(p.turbulencePhase * FullTurn) * p.turbulenceSpeed;
                    p.velocity.z += std::cos(p.turbulencePhase * FullTurn) * p.turbulenceSpeed;
                    p.turbulenceGrowth *= definition.damping;
                    p.turbulenceTurns *= definition.damping;
                    p.turbulenceSpeed += p.turbulenceGrowth;
                    p.turbulencePhase += p.turbulenceTurns;
                    if (definition.colourFade)
                        p.colour = glm::max(glm::vec4(0), Colour(definition.colour) - glm::round(Colour(definition.colourFade) * age)) / 255.f;
                }
                p.velocity.y += definition.gravity;
                p.velocity *= definition.damping;
                --p.remaining;
                if (p.colour.a <= 0) p.remaining = 0;
            }
            p.position += p.velocity * TickSeconds;
        }
    }
    void VehicleParticles::Spawn(std::uint64_t tick, unsigned type, WheelParticleInput const &wheel) {
        if (!type || type >= m_assets.definitions.size()) return;
        auto const &d = m_assets.definitions[type];
        if (!d.count || !d.lifetime || (tick / 2) % (d.interval + 1)) return;
        float strength = d.speedScale > 0 ? wheel.speed / d.speedScale : 1.f;
        if (d.wheelspinBoost && wheel.wheelspin && wheel.wheel >= 2 && d.speedScale > 0) strength += .5f;
        strength = std::min(strength, 1.f);
        if (m_assets.halveFrontEmission && wheel.wheel < 2) strength *= .5f;
        float const side = wheel.wheel == 0 || wheel.wheel == 3 ? -1.f : 1.f;
        glm::vec3 const right = wheel.right * side;
        glm::vec3 const direction = glm::dot(wheel.velocity, wheel.velocity) > .000001f ? glm::normalize(wheel.velocity) : glm::vec3(0);
        for (unsigned emitted = 0; emitted < d.count; ++emitted) {
            auto slot = std::find_if(m_particles.begin(), m_particles.end(), [](auto const &p) { return !p.remaining; });
            if (slot == m_particles.end())
                slot = std::min_element(m_particles.begin(), m_particles.end(), [](auto const &a, auto const &b) { return a.remaining < b.remaining; });
            auto variation = [&](float value) { return value * (1.f + (Random() - .5f) * d.velocityVariation); };
            VehicleParticle p;
            p.type = type; p.remaining = p.lifetime = d.lifetime;
            p.position = wheel.position;
            p.velocity = glm::vec3(0, variation(d.lift) * strength, 0);
            p.velocity += right * variation(d.sideSpeed) * strength + direction * variation(d.outwardSpeed) * strength;
            p.velocity += wheel.velocity * (.5f * d.velocityInheritance);
            p.size = p.initialSize = d.size * (1.f + Random() * d.sizeVariation);
            p.growth = d.growth * strength;
            p.turns = Random(); p.spin = d.spin * strength * side;
            p.turbulencePhase = Random(); p.turbulenceTurns = d.turbulenceTurns;
            p.turbulenceSpeed = d.turbulenceSpeed; p.turbulenceGrowth = d.turbulenceGrowth;
            auto colour = Colour(d.colour), range = Colour(d.colourVariation);
            for (unsigned channel = 0; channel < 4; ++channel) colour[channel] -= std::round(Random() * range[channel]);
            p.colour = glm::max(colour, glm::vec4(0)) / 255.f;
            if (glm::dot(p.velocity, p.velocity) > 0) *slot = p;
        }
    }
    void VehicleParticles::Emit(std::uint64_t tick, WheelParticleInput const &wheel) {
        if ((tick & 1) || !wheel.touching || wheel.weather >= m_assets.surfaces.size()) return;
        auto const &rule = m_assets.surfaces[wheel.weather][wheel.surface & 15];
        float const slip = wheel.slip * m_assets.slipScale;
        if (wheel.wheel >= 2 && rule.rubber && slip > m_assets.smokeThreshold) Spawn(tick, m_assets.rubberParticle, wheel);
        if (rule.particle && (slip > rule.slipThreshold ||
            (rule.minimumSpeed != 0 && rule.speedRange != 0 && wheel.speed > rule.minimumSpeed)))
            Spawn(tick, rule.particle, wheel);
    }
}
