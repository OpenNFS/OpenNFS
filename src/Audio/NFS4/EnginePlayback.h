#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <array>
#include <vector>

namespace OpenNFS::NFS4 {
    struct NearbyEngineInput {
        bool active{};
        int pitch{}, distanceSquared{}, pan{}, doppler{65536};
        unsigned carIndex{};
    };
    struct EngineAudioInput {
        int rpm{}, idleRPM{}, redlineRPM{};
        std::uint8_t throttle{};
        bool alternateScale{}, boosted{};
        // Original fixed-point listener controls. Neutral defaults are useful
        // for non-spatial playback; RaceSession supplies world-space conversion.
        int distanceControl{}, directionControl{}, panControl{}, rateControl{65536};
        bool splitScreen{};
        int playerIndex{};
        std::array<NearbyEngineInput, 4> nearby{};
        // Host mix defaults; the original dispatcher applies these controls.
        int effectsVolume{127}, otherEngineVolume{100};
    };

    class EnginePlayback {
      public:
        EnginePlayback(std::filesystem::path const &carDirectory, std::filesystem::path const &fallbackDirectory,
                       std::vector<std::filesystem::path> const &racerDirectories = {});
        ~EnginePlayback();
        // Single simulation-thread producer, once per 32 Hz physics tick.
        void Update(EngineAudioInput const &input);
        std::uint64_t DroppedUpdates() const;
        std::uint64_t AudibleFrames() const;
        std::uint64_t SpatialFrames() const;
        std::uint64_t NearbyAudibleFrames() const;

      private:
        struct Playback;
        std::unique_ptr<Playback> m_playback;
    };
} // namespace OpenNFS::NFS4
