#include "../../src/Audio/NFS4/BankPitch.h"
#include <iostream>

namespace OpenNFS::Tools::Audio {

    int InspectPitch(int argc, char **argv) {
        try {
            if (argc != 2)
                throw std::runtime_error("Usage: AudioTool pitch bank.bnk");
            LibOpenNFS::Shared::EaSoundBank bank(argv[1]);
            for (std::size_t slot = 0; slot < bank.Sounds().size(); ++slot) {
                for (std::size_t variant = 0; variant < bank.Sounds()[slot].size(); ++variant) {
                    auto const pitch = OpenNFS::NFS4::BankPitch::Load(bank, slot, variant);
                    std::cout << slot << '\t' << variant << '\t' << pitch.rootNote << '\t' << pitch.baseCents << '\t'
                              << pitch.pitchDepthCents << '\t' << pitch.pitchCurve.size() << '\t' << pitch.modulationCurve.size() << '\n';
                    for (unsigned control = 0; control < 128; ++control)
                        (void)pitch.Rate(60, static_cast<std::uint8_t>(control), 0, 4096);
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
