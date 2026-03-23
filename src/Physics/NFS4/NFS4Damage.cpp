#include "NFS4Damage.h"
#include "../Shared/OriginalFloat.h"
#include <algorithm>
#include <bit>
#include <cmath>

namespace OpenNFS::NFS4 {
    namespace {
        using ClassicPhysics::MultiplyOriginalConstant;
        constexpr double kDamageAccumulation = .2;
        constexpr double kLandingImpactScale = .1;
        constexpr double kSuspensionImpactScale = 1.0 / 42.0;
        constexpr double kWheelImpactScale = 1.0 / 35.0;
        constexpr double kAerodynamicImpactScale = .00625;
        constexpr double kEngineImpactScale = 1.0 / 140.0;

        void AccumulateDamage(float &damage, float impact) {
            if (MultiplyOriginalConstant(damage,kDamageAccumulation) < impact)
                damage = std::clamp(MultiplyOriginalConstant(impact,kDamageAccumulation) + damage,0.0f,1.0f);
        }

        Vector3 ToBody(Vector3 const &v, Matrix3 const &basis) {
            return {(v.x*basis[0]+v.y*basis[1])+v.z*basis[2],
                    (v.x*basis[3]+v.y*basis[4])+v.z*basis[5],
                    (v.x*basis[6]+v.y*basis[7])+v.z*basis[8]};
        }
    }

    void ApplyCollisionDamage(VehicleDamage &damage, RoadBodyState const &body,
                              RoadCollisionEvent const &event, DamageConditions const &conditions) {
        if (conditions.collisionCooldown != 0 || (conditions.damageMode != 0 && conditions.damageMode != 2) ||
            (conditions.scriptedAI && (conditions.scriptState == 3 || conditions.scriptState == 4)) ||
            std::abs(event.impact) == 0) return;
        constexpr std::uint32_t kImpactTypeMask = 0xefff0000;
        constexpr std::uint32_t kGroundImpact = 0x10000, kRoadsideImpact = 0x60000;
        auto const type = event.flags & kImpactTypeMask;
        float impact = event.impact;
        if (type == 0) return;
        if (type == kGroundImpact) {
            if (std::bit_cast<std::int32_t>(impact) <= std::bit_cast<std::int32_t>(10.0f)) return;
            float const landing = MultiplyOriginalConstant(MultiplyOriginalConstant(impact,kLandingImpactScale),kSuspensionImpactScale);
            for (auto &suspension:damage.suspension) AccumulateDamage(suspension,landing);
            return;
        }
        if (type == kRoadsideImpact) {
            auto const material = event.flags & 0xff;
            if (material == 9 || material == 11) return;
            impact *= .5f;
        }
        Vector3 const relative{event.point.x-body.position.x,event.point.y-body.position.y,event.point.z-body.position.z};
        auto const point = ToBody(relative,body.basis);
        auto impulse = ToBody(event.impulse,body.basis);
        float const inverseLength = 1.0f / std::sqrt((impulse.x*impulse.x+impulse.y*impulse.y)+impulse.z*impulse.z);
        impulse.x *= inverseLength; impulse.y *= inverseLength; impulse.z *= inverseLength;
        if (std::bit_cast<std::int32_t>(impact) > std::bit_cast<std::int32_t>(5.0f))
            AccumulateDamage(damage.aerodynamics,MultiplyOriginalConstant(impact,kAerodynamicImpactScale));
        if (point.x == 0 || point.z == 0) return;
        bool const left = point.x < 0, front = point.z > 0;
        unsigned const wheel = front ? (left ? 0 : 1) : (left ? 3 : 2);
        constexpr float kDirectionalThreshold = .5f;
        // A zero impulse normalizes to NaN in the original. Its x87 JAE tests
        // fall through on unordered comparisons on the right/front sides.
        bool const towardRight = !(impulse.x >= -kDirectionalThreshold);
        bool const towardFront = !(impulse.z >= -kDirectionalThreshold);
        if (point.y < 0 && (left ? impulse.x > kDirectionalThreshold : towardRight)) {
            AccumulateDamage(damage.suspension[wheel],MultiplyOriginalConstant(impact,kSuspensionImpactScale));
            AccumulateDamage(damage.wheels[wheel],MultiplyOriginalConstant(impact,kWheelImpactScale));
        }
        if (front ? (!conditions.rearEngine && towardFront) :
                    (conditions.rearEngine && impulse.z > kDirectionalThreshold))
            AccumulateDamage(damage.engine,MultiplyOriginalConstant(impact,kEngineImpactScale));
    }
}
