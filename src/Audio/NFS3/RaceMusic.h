#pragma once
#include "../StreamingMusic.h"
#include <Shared/Audio/MusicSequence.h>
#include <atomic>
#include <array>
#include <algorithm>

namespace OpenNFS::NFS3 {
    // Main thread supplies intensity; the decoder follows the authored graph
    // only at musical section boundaries. No seeking occurs in the audio callback.
    inline StreamingMusic::SegmentSelection RaceMusicSelection(std::filesystem::path const &music,
                                                               std::shared_ptr<std::atomic<unsigned>> intensity) {
        auto map = music;
        map.replace_extension(".map");
        auto sequence = LibOpenNFS::Shared::MusicSequence::Load(map);
        for (auto const &section : sequence.sections)
            if (section.offset >= std::filesystem::file_size(music)) throw std::runtime_error("Music offset outside stream");
        unsigned const first = sequence.first;
        return [music, sequence=std::move(sequence), intensity=std::move(intensity), current=first, started=false]() mutable {
            if (started) current = sequence.Next(current, std::min(100u, intensity->load(std::memory_order_relaxed))).value_or(sequence.first);
            started = true;
            return StreamingMusic::Segment{music, sequence.sections[current].offset, false};
        };
    }

    inline std::filesystem::path RaceMusicPath(std::filesystem::path const &directory, std::string const &track, unsigned seed) {
        constexpr std::array<char const *, 9> Families{"home", "lost", "atla", "alpi", "home", "lost", "atla", "alpi", "empr"};
        unsigned index = 0;
        if (track.size() == 6 && track.starts_with("trk00") && track.back() >= '0' && track.back() <= '8') index = track.back() - '0';
        return directory / (std::string(Families[index]) + (seed % 2 ? "tech.mus" : "rock.mus"));
    }
}
