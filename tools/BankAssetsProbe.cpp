#include "../src/Audio/NFS4/BankAssets.h"
#include <Shared/Audio/EaSoundBank.h>
#include <iostream>
#include <set>

int main(int argc, char **argv) {
    try {
        if (argc != 3) throw std::runtime_error("Usage: BankAssetsProbe extracted-car-directory sfx-directory");
        using namespace OpenNFS::NFS4;
        std::filesystem::path const car = argv[1], sfx = argv[2];
        std::set<std::filesystem::path> paths;
        for (bool split : {false, true}) {
            for (auto bank : {SoundBank::Player, SoundBank::OtherCars, SoundBank::SecondPlayer}) {
                auto const path = ResolveCarSoundBank(car, sfx, bank, split);
                std::cout << "Car bank " << unsigned(bank) << ", split " << split << ": " << path << '\n';
                paths.insert(path);
                paths.insert(sfx / CarSoundBankNames(bank, split).fallbackFile);
            }
        }
        for (unsigned track = 0; track < 19; ++track)
            for (bool night : {false, true})
                for (bool weather : {false, true}) paths.insert(sfx / TrackSoundBankName(track, night, weather));
        std::size_t variants = 0, frames = 0;
        for (auto const &path : paths) {
            LibOpenNFS::Shared::EaSoundBank bank(path);
            for (std::size_t slot = 0; slot < bank.Sounds().size(); ++slot) {
                for (std::size_t variant = 0; variant < bank.Sounds()[slot].size(); ++variant) {
                    frames += bank.Decode(slot, variant).size() / bank.Sounds()[slot][variant].format.channels;
                    ++variants;
                }
            }
        }
        std::cout << "Resolved and decoded " << paths.size() << " banks, " << variants << " variants, " << frames << " frames\n";
        return 0;
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
