#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>

namespace OpenNFS::NFS4 {
    struct EngineAudioInput {
        int rpm{}, idleRPM{}, redlineRPM{};
        std::uint8_t throttle{};
        bool alternateScale{}, boosted{};
        int slotGroupBlend{30}; // Original stationary/close-listener setting.
    };

    class EnginePlayback {
      public:
        EnginePlayback(std::filesystem::path const &carDirectory, std::filesystem::path const &fallbackDirectory);
        ~EnginePlayback();
        // Single simulation-thread producer, once per 32 Hz physics tick.
        void Update(EngineAudioInput const &input);
        std::uint64_t DroppedUpdates() const;
        std::uint64_t AudibleFrames() const;

      private:
        struct Playback;
        std::unique_ptr<Playback> m_playback;
    };
} // namespace OpenNFS::NFS4
