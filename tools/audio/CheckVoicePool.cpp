#include "../../src/Audio/NFS4/BankVoicePool.h"
#include "../../src/Audio/NFS4/MusicSelection.h"
#include <cmath>
#include <iostream>

namespace OpenNFS::Tools::Audio {

    int CheckVoicePool(int argc, char **argv) {
        try {
            if (argc != 2)
                throw std::runtime_error("Usage: AudioTool voices bank.bnk");
            using namespace OpenNFS::NFS4;
            LibOpenNFS::Shared::EaSoundBank bank(argv[1]);
            LoadedSoundBank assets(bank);
            BankVoicePool pool;
            pool.Bind(3, assets);
            MusicRandom random;
            std::size_t starts = 0, missing = 0, filtered = 0, audible = 0;
            auto render = [&] {
                std::array<float, 882> samples{};
                pool.Mix(samples, 44100, .2f);
                for (auto value : samples) {
                    if (!std::isfinite(value))
                        throw std::runtime_error("Nonfinite bank pool output");
                    if (value != 0)
                        ++audible;
                }
                pool.Tick();
            };
            for (unsigned slot = 0; slot < assets.slots.size(); ++slot) {
                BankVoiceStart request;
                request.bank = 3;
                request.slot = int(slot);
                int const handle = pool.Start(request, random);
                if (assets.slots[slot].variants.empty()) {
                    if (handle != -8)
                        throw std::runtime_error("Sparse bank slot did not return -8");
                    ++missing;
                    continue;
                }
                bool const matches = std::any_of(assets.slots[slot].ranges.begin(), assets.slots[slot].ranges.end(),
                                                 [](auto const &range) { return range.Matches(60, 127); });
                if (!matches) {
                    if (handle != -9)
                        throw std::runtime_error("Filtered bank slot did not return -9");
                    ++filtered;
                    continue;
                }
                if (handle < 0)
                    throw std::runtime_error("Matching bank slot failed playback initialization");
                ++starts;
                for (unsigned tick = 0; tick < 20; ++tick) {
                    pool.SetPitch(handle, int(40 + tick * 2));
                    pool.SetPan(handle, tick < 10 ? 0x3fff : 0xc000);
                    render();
                }
                pool.Release(handle);
                for (unsigned tick = 0; tick < 8; ++tick)
                    render();
                if (pool.Valid(handle))
                    throw std::runtime_error("Released group retained a live handle");
                if (pool.SetVolume(handle, 127) != -8)
                    throw std::runtime_error("Stale handle accepted a volume update");
                for (auto const &voice : pool.Slots())
                    if (voice.status)
                        throw std::runtime_error("Released bank group leaked a reserved slot");
            }
            if (starts && !audible)
                throw std::runtime_error("Bank pool produced no audible samples");
            std::cout << starts << " bank starts, " << missing << " absent slots, " << filtered << " filtered slots, " << audible
                      << " nonzero samples; releases and stale handles verified\n";
            return 0;
        } catch (std::exception const &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Audio
