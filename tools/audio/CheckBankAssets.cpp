#include "../../src/Audio/NFS4/BankAssets.h"
#include "../../src/Audio/NFS4/BankParameters.h"
#include "../../src/Audio/NFS4/MusicSelection.h"
#include <Shared/Audio/EaSoundBank.h>
#include <iostream>
#include <set>

namespace OpenNFS::Tools::Audio {

    int CheckBankAssets(int argc, char **argv) {
        try {
            if (argc != 3)
                throw std::runtime_error("Usage: AudioTool bank-assets extracted-car-directory sfx-directory");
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
                    for (bool weather : {false, true})
                        paths.insert(sfx / TrackSoundBankName(track, night, weather));
            std::size_t variants = 0, frames = 0, repeatedControls = 0, inheritedDetune = 0;
            for (auto const &path : paths) {
                LibOpenNFS::Shared::EaSoundBank bank(path);
                for (std::size_t slot = 0; slot < bank.Sounds().size(); ++slot) {
                    BankParameters parameters;
                    MusicRandom random;
                    for (std::size_t variant = 0; variant < bank.Sounds()[slot].size(); ++variant) {
                        auto const &header = bank.Sounds()[slot][variant];
                        parameters.BeginVariant();
                        std::map<unsigned, int> finalControls;
                        for (auto const &property : header.controlProperties) {
                            if (finalControls.contains(property.code))
                                ++repeatedControls;
                            finalControls[property.code] = property.value;
                            parameters.Apply(property.code, property.value, random);
                        }
                        for (auto const &[code, bytes] : header.encodedProperties) {
                            if (code < 0x26 && bytes.size() <= 4 &&
                                (!finalControls.contains(code) || finalControls.at(code) != header.SignedProperty(code)))
                                throw std::runtime_error("Ordered bank controls disagree with final property values");
                        }
                        if (!header.encodedProperties.contains(0x24) && parameters.values[0x24])
                            ++inheritedDetune;
                        frames += bank.Decode(slot, variant).size() / bank.Sounds()[slot][variant].format.channels;
                        ++variants;
                    }
                }
            }
            std::cout << "Resolved and decoded " << paths.size() << " banks, " << variants << " variants, " << frames << " frames\n";
            std::cout << repeatedControls << " repeated scalar controls; " << inheritedDetune << " variants inherit note detuning\n";
            return 0;
        } catch (std::exception const &error) {
            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Audio
