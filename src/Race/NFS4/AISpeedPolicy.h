#pragma once
#include "../../Physics/Shared/OriginalFloat.h"
#include <algorithm>
#include <array>
#include <cstdint>

namespace OpenNFS::NFS4 {
    struct AIDriverSpeedTraits {
        int skill{}, minimumSkill{}, maximumSkill{2};
        bool steadySpeed{};
        int speedClass{2}; // Original driver-table field; 0 and 1 reduce speed.
    };

    // Race progress includes completed laps, unlike the wrapped road-row index.
    struct AICatchUpContext {
        bool enabled{}, referencePresent{};
        int racerCount{}, position{}, referencePosition{};
        int progress{}, referenceProgress{}, playerCount{1};
        float aheadAdjustment{}, aheadDistance{}, behindAdjustment{}, behindDistance{};
    };

    struct AISpeedParameters {
        float profileSpeed{}, oppositeSpeed{}, performanceSpeed{}, raceSpeedFactor{1}, speedBoost{1};
        AIDriverSpeedTraits driver;
        AICatchUpContext catchUp;
        std::uint32_t raceTick{};
        int track{}, gameMode{};
        unsigned surface{}, weather{};
        bool reversedRace{}, oppositeDirection{}, blendSurfaceGrip{}, disableSpeedScaling{};
    };
    struct AISpeedTarget { float desiredSpeed{}, multiplier{}; };

    inline int ResolveAISkill(AIDriverSpeedTraits const &driver) { // 0x0040a140
        return driver.skill < driver.minimumSkill ? driver.minimumSkill : std::min(driver.skill,driver.maximumSkill);
    }

    // 0x004107b0. Driver variation repeats every 512 ticks.
    inline float DriverSpeedFactor(AIDriverSpeedTraits const &driver, std::uint32_t tick, int gameMode) {
        using ClassicPhysics::MultiplyOriginalConstant;
        int const skill = ResolveAISkill(driver);
        constexpr float kLowSkill = .91f, kMediumSkill = .95f, kHighSkill = 1.05f;
        constexpr float kModeTwoHighSkill = 1.1f;
        float factor = gameMode == 2 ? (skill == 0 ? kMediumSkill : skill == 1 ? 1 : kModeTwoHighSkill) :
                                      (skill == 0 ? kLowSkill : skill == 1 ? kMediumSkill : kHighSkill);
        if (!driver.steadySpeed) {
            unsigned const phase = (tick >> 7) & 3;
            if (phase == 1) factor = MultiplyOriginalConstant(factor, 1.05);
            if (phase == 3) factor = MultiplyOriginalConstant(factor, .95);
        }
        if (driver.speedClass == 0) factor = MultiplyOriginalConstant(factor, .95);
        if (driver.speedClass == 1) factor = MultiplyOriginalConstant(factor, .97);
        return factor;
    }

    // 0x00410950. Keep the reference-car policy outside race ownership so an
    // enhanced driver can replace catch-up without replacing the physics.
    inline float CatchUpSpeedFactor(AICatchUpContext const &race) {
        if (!race.enabled || !race.referencePresent || race.racerCount < 2 ||
            race.position < 1 || race.position > race.racerCount) return 1;
        constexpr float kPositionWeight = .125f, kLeadingReferenceMultiplier = 2;
        constexpr float kMultiplePlayersMaximumBoost = .05f;
        constexpr double kDistanceToRows = 13.0/60;
        float const positionWeight = 1-std::abs(std::clamp(float(race.referencePosition-race.position)*kPositionWeight,-1.f,1.f));
        bool const ahead = race.progress > race.referenceProgress;
        float const distance = ahead ? race.aheadDistance : race.behindDistance;
        int const threshold = int(ClassicPhysics::MultiplyOriginalConstant(distance,kDistanceToRows));
        bool const withinThreshold = ahead ? race.progress < race.referenceProgress+threshold :
                                  race.progress > race.referenceProgress-threshold;
        float adjustment = withinThreshold ? 0 : (ahead ? race.aheadAdjustment : race.behindAdjustment)*positionWeight;
        if (race.referencePosition == 1) adjustment *= kLeadingReferenceMultiplier;
        if (race.playerCount > 1) adjustment = std::min(adjustment,kMultiplePlayersMaximumBoost);
        return adjustment+1;
    }

    inline float TrackSpeedFactor(int track, bool reversedRace) { // 0x0041d1f0
        if (track == 12 || track == 16) return 1.03f;
        if (track == 15) return 1.06f;
        if (track == 18 && !reversedRace) return 1.07f;
        return 1;
    }

    // 0x004108e0. Speed reductions use a different table from tire-force grip.
    inline float SurfaceSpeedFactor(unsigned surface, unsigned weather, bool blend) {
        constexpr std::array<float,3> kNormal{1,.87f,.75f};
        constexpr std::array<float,3> kReduced{.9f,.783f,.675f};
        constexpr std::array<float,3> kSurfaceSix{.8f,.696f,.6f};
        constexpr std::array<float,3> kSurfaceEight{.6f,.522f,.45f};
        auto const &speeds = surface == 6 ? kSurfaceSix : surface == 8 ? kSurfaceEight :
                            (surface == 3 || surface == 9 || surface == 13 || surface == 15) ? kReduced : kNormal;
        float const factor = speeds.at(weather);
        return blend ? (factor+1)*.5f : factor;
    }

    // 0x00411230. Profile speed is the byte at roadRow/2, or 64 when the
    // original profile-disabled switch is set. Keep asset lookup at the caller.
    inline AISpeedTarget CalculateAISpeed(AISpeedParameters const &p) {
        constexpr float kModeTwoScale = 1.05f, kModeTwoMaximum = 1.1f;
        constexpr double kBoostThreshold = 67.0545;
        float raceFactor = p.raceSpeedFactor;
        if (p.gameMode == 2) raceFactor *= kModeTwoScale;
        float speed = p.oppositeDirection ? p.oppositeSpeed : p.profileSpeed;
        if (!p.oppositeDirection && speed > kBoostThreshold && p.speedBoost > 1) {
            // Each x87 arithmetic instruction rounds to 24 significant bits;
            // the threshold itself is a binary64 operand, not a float literal.
            float const excess = float(double(speed)-kBoostThreshold);
            float const boosted = excess*p.speedBoost;
            speed = float(double(boosted)+kBoostThreshold);
        }
        speed = std::min(speed,p.performanceSpeed*raceFactor);
        if (p.gameMode == 2) speed *= kModeTwoScale;
        float multiplier = DriverSpeedFactor(p.driver,p.raceTick,p.gameMode)*CatchUpSpeedFactor(p.catchUp);
        multiplier = (multiplier*raceFactor)*TrackSpeedFactor(p.track,p.reversedRace);
        if (p.gameMode == 2) multiplier *= kModeTwoScale;
        multiplier = std::min(multiplier,p.gameMode == 2 ? kModeTwoMaximum : 1.f);
        if (p.disableSpeedScaling) multiplier = 1;
        multiplier *= SurfaceSpeedFactor(p.surface,p.weather,p.blendSurfaceGrip);
        speed *= multiplier;
        if (p.reversedRace) speed = -speed;
        if (p.oppositeDirection) speed = -speed;
        return {speed,multiplier};
    }
}
