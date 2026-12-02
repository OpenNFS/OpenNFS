#include "../../src/Audio/NFS4/BankVolume.h"
#include <iostream>

namespace OpenNFS::Tools::Audio {

    int InspectVolume(int argc, char **argv) {
        try {
            if (argc != 2)
                throw std::runtime_error("Usage: AudioTool volume bank.bnk");
            LibOpenNFS::Shared::EaSoundBank bank(argv[1]);
            for (std::size_t slot = 0; slot < bank.Sounds().size(); ++slot) {
                for (std::size_t variant = 0; variant < bank.Sounds()[slot].size(); ++variant) {
                    auto const volume = OpenNFS::NFS4::BankVolume::Load(bank, slot, variant);
                    auto state = volume.InitialEnvelope(127);
                    for (unsigned tick = 0; tick < 1024; ++tick) {
                        (void)volume.Level(state);
                        if (OpenNFS::NFS4::AdvanceVoiceEnvelope(state, volume.envelope).stopped)
                            break;
                    }
                    std::cout << slot << '\t' << variant << '\t' << volume.envelope.size() << '\t' << volume.volumeCurve.size() << '\t'
                              << volume.modulationCurve.size() << '\n';
                }
            }
            return 0;
        } catch (std::exception const &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Audio
