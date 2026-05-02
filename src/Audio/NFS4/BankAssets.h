#pragma once

#include <array>
#include <filesystem>
#include <stdexcept>
#include <string>

namespace OpenNFS::NFS4 {
    // Logical handles in the original game's 29-entry bank table (0x005cf098).
    enum class SoundBank : unsigned {
        Player = 0, OtherCars = 1, Effects = 2, Track = 3, Rain = 4,
        Siren = 5, Countdown = 6, Lap = 7, Assistant = 10, SecondPlayer = 22
    };

    struct CarBankNames {
        char const *archiveFile;
        char const *fallbackFile;
    };

    // 0x0042aa20: the opponent bank keeps its own samples in split-screen mode.
    inline CarBankNames CarSoundBankNames(SoundBank bank, bool splitScreen) {
        if (bank != SoundBank::Player && bank != SoundBank::OtherCars && bank != SoundBank::SecondPlayer)
            throw std::invalid_argument("Not a car sound bank");
        if (splitScreen && bank != SoundBank::OtherCars) return {"scareng.bnk", "sengine.bnk"};
        if (bank == SoundBank::Player) return {"careng.bnk", "engine.bnk"};
        return {"ocareng.bnk", "genocar.bnk"};
    }

    // OpenNFS consumes the files extracted from the original VIV archive.
    inline std::filesystem::path ResolveCarSoundBank(std::filesystem::path const &carDirectory,
                                                     std::filesystem::path const &sfxDirectory,
                                                     SoundBank bank, bool splitScreen = false) {
        auto const names = CarSoundBankNames(bank, splitScreen);
        auto const archived = carDirectory / names.archiveFile;
        return std::filesystem::is_regular_file(archived) ? archived : sfxDirectory / names.fallbackFile;
    }

    // 0x0042b920, track-number table at 0x005aed20. These are original game
    // track indices, not OpenNFS track enumeration or alphabetical directory order.
    inline std::string TrackSoundBankName(unsigned originalTrack, bool night, bool weather) {
        static constexpr std::array<unsigned, 19> BankNumbers{12, 15, 10, 13, 16, 14, 11, 17, 17, 17, 0, 1, 2, 3, 4, 5, 6, 7, 8};
        if (originalTrack >= BankNumbers.size()) throw std::out_of_range("Original sound track index");
        unsigned const number = BankNumbers[originalTrack];
        return std::string("tram") + char('0' + number / 10) + char('0' + number % 10) +
               (night ? "n" : "") + (weather ? "w" : "") + ".bnk";
    }
}
