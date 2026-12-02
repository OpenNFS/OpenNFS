#include "../../src/Audio/NFS4/BankAssets.h"
#include "../../src/Audio/NFS4/BankSampleVoice.h"
#include "../../src/Audio/NFS4/BankVariants.h"
#include "../../src/Audio/NFS4/MusicSelection.h"
#include "../../src/Audio/NFS4/TrackAudioAssets.h"
#include <NFS3/NFS3Loader.h>
#include <NFS4/PC/NFS4Loader.h>
#include <Shared/Audio/EaSoundBank.h>
#include <cmath>
#include <iostream>
#include <set>

namespace OpenNFS::Tools::Audio {

    void CheckAmbience(LibOpenNFS::Track const &track) {
        using namespace OpenNFS::NFS4;
        auto const scene = TrackAudioFromAssets(track);
        auto const sfx = std::filesystem::path(track.basePath).parent_path().parent_path() / "audio" / "sfx";
        std::size_t requests = 0, decodedSlots = 0, decodedVariants = 0, stops = 0, absentRequests = 0, filteredRequests = 0,
                    layeredRequests = 0;
        for (bool night : {false, true})
            for (bool weather : {false, true}) {
                LibOpenNFS::Shared::EaSoundBank bank(sfx / TrackSoundBankName(scene.originalTrack, night, weather));
                std::set<unsigned> decoded;
                TrackAmbienceState state;
                MusicRandom random;
                for (std::size_t block = 0; block < scene.neighbours.size(); ++block) {
                    auto const position = track.trackBlocks[block].position;
                    TrackAmbienceView view{{-position.x, position.y, position.z}, {1, 0, 0}, {0, 0, 1}, 0, scene.originalTrack};
                    for (unsigned frame = 0; frame < 64; ++frame) {
                        auto const traversal = AdvanceTrackAmbience(
                            scene.neighbours[block], scene.sourceCounts, scene.firstEmitters, view, frame, state, random,
                            [&](TrackVoiceControls const &voice) {
                                ++requests;
                                if (unsigned(voice.slot) >= bank.Sounds().size() || bank.Sounds()[voice.slot].empty()) {
                                    // Original assets can omit daytime sounds from a night bank.
                                    // Keep the request visible; middleware decides allocation failure.
                                    ++absentRequests;
                                    return;
                                }
                                bool const firstRequest = decoded.insert(voice.slot).second;
                                unsigned matching = 0;
                                auto const &variants = bank.Sounds()[voice.slot];
                                for (std::size_t variant = 0; variant < variants.size(); ++variant) {
                                    // The track start wrapper retains default note 60 and
                                    // velocity 127; volume/pitch controls are separate.
                                    if (!BankVariantRange::Load(variants[variant]).Matches(60, 127))
                                        continue;
                                    ++matching;
                                    if (firstRequest) {
                                        auto const sample = BankSample::Load(bank, voice.slot, variant);
                                        if (!sample.pcm.Format().sampleFrames)
                                            throw std::runtime_error("Empty track sound sample");
                                        ++decodedVariants;
                                    }
                                }
                                if (firstRequest && matching)
                                    ++decodedSlots;
                                if (!matching)
                                    ++filteredRequests;
                                if (matching > 1)
                                    ++layeredRequests;
                            });
                        if (traversal.stopChannel >= 0)
                            ++stops;
                    }
                }
            }
        std::cout << requests << " ambience requests, " << decodedSlots << " decoded bank slots, " << decodedVariants
                  << " matching variants, " << stops << " loop stops, " << absentRequests << " requests for absent slots, "
                  << filteredRequests << " filtered requests, " << layeredRequests << " layered requests\n";
    }

    template <class Frd, class Loader> void Check(std::filesystem::path const &path) {
        Frd raw;
        if (!Frd::Load(path.string(), raw))
            throw std::runtime_error("Cannot load raw FRD");
        auto const track = Loader::LoadTrack(path.parent_path().string());
        std::size_t sources = 0, roundedCoordinates = 0, multipleSourceBlocks = 0;
        if (track.trackBlocks.size() != raw.trackBlocks.size())
            throw std::runtime_error("Track block count changed");
        for (std::size_t block = 0; block < raw.trackBlocks.size(); ++block) {
            auto const &original = raw.trackBlocks[block].soundsrc;
            auto const &loaded = track.trackBlocks[block].sounds;
            if (original.size() > 1)
                ++multipleSourceBlocks;
            if (loaded.size() != original.size())
                throw std::runtime_error("Sound source count changed");
            for (std::size_t sound = 0; sound < loaded.size(); ++sound) {
                if (!loaded[sound].originalPositionQ16 || loaded[sound].type != original[sound].type)
                    throw std::runtime_error("Missing original sound source data");
                for (unsigned axis = 0; axis < 3; ++axis) {
                    if ((*loaded[sound].originalPositionQ16)[axis] != original[sound].refpoint[axis])
                        throw std::runtime_error("Original sound coordinate changed");
                    double const restored = std::nearbyint(double(loaded[sound].position[axis]) * (axis ? 65536 : -65536));
                    if (restored != original[sound].refpoint[axis])
                        ++roundedCoordinates;
                }
                ++sources;
            }
        }
        std::cout << sources << " sound sources preserved; " << roundedCoordinates
                  << " coordinates lose precision through render positions\n";
        std::cout << multipleSourceBlocks << " blocks contain multiple sound sources\n";
        if (track.nfsVersion == NFSVersion::NFS_4)
            CheckAmbience(track);
    }

    int CheckTrackSound(int argc, char **argv) {
        try {
            if (argc != 3)
                throw std::runtime_error("Usage: AudioTool track 3|4 track.frd");
            if (std::string(argv[1]) == "3")
                Check<LibOpenNFS::NFS3::FrdFile, LibOpenNFS::NFS3::Loader>(argv[2]);
            else if (std::string(argv[1]) == "4")
                Check<LibOpenNFS::NFS4::FrdFile, LibOpenNFS::NFS4::Loader>(argv[2]);
            else
                throw std::runtime_error("Unknown track version");
            return 0;
        } catch (std::exception const &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Audio
