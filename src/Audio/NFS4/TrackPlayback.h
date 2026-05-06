#pragma once
#include "TrackAudioAssets.h"
#include <filesystem>
#include <memory>

namespace OpenNFS::NFS4 {
    struct TrackAudioStats {
        std::uint64_t audibleFrames{}, requests{}, starts{}, failedStarts{}, droppedUpdates{};
        bool failed{};
    };
    class TrackPlayback {
      public:
        TrackPlayback(TrackAmbienceScene scene, std::filesystem::path const &bank);
        ~TrackPlayback();
        // One producer, once per rendered view. The audio thread evaluates the
        // controller and starts samples using the same random stream in order.
        void Update(unsigned block, TrackAmbienceView const &view, std::uint32_t frame);
        TrackAudioStats Stats() const;
      private:
        struct Playback;
        std::unique_ptr<Playback> m_playback;
    };
}
