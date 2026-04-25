#include <NFS4/PC/EngineSoundTable.h>
#include <Shared/Audio/EaSoundBank.h>
#include <algorithm>
#include <iostream>

namespace {
    void Require(bool value, char const *message) {
        if (!value)
            throw std::runtime_error(message);
    }

    void Reject(std::vector<std::uint8_t> const &bytes) {
        bool rejected = false;
        try {
            (void)LibOpenNFS::NFS4::ParseEngineSoundTable(bytes);
        } catch (std::runtime_error const &) {
            rejected = true;
        }
        Require(rejected, "Malformed engine sound table was accepted");
    }
} // namespace

int main(int argc, char **argv) {
    using namespace LibOpenNFS::NFS4;
    try {
        std::vector<std::uint8_t> bytes(0x568);
        auto put = [&](std::size_t offset, std::uint32_t value) {
            for (unsigned i = 0; i < 4; ++i)
                bytes[offset + i] = static_cast<std::uint8_t>(value >> (8 * i));
        };
        put(0, 0x6c445243);
        bytes[4] = 2;
        std::fill(bytes.begin() + 0x20, bytes.begin() + 0x28, 0xff);
        bytes[0x23] = 42; // Enable only a nonzero layer: pointers are field-relative.
        put(0x134, 0x168 - 0x134);
        put(0x154, 0x368 - 0x154);
        for (unsigned i = 0; i < 512; ++i) {
            bytes[0x168 + i] = static_cast<std::uint8_t>(i);
            bytes[0x368 + i] = static_cast<std::uint8_t>(511 - i);
        }
        auto const table = ParseEngineSoundTable(bytes);
        Require(table.layers[0].bankSlot == -1 && table.layers[3].bankSlot == 42, "Sparse layer slots changed");
        Require(table.layers[3].volume[128] == -128 && table.layers[3].volume[511] == -1, "Signed volume curve changed");
        Require(table.layers[3].pitch[0] == 255 && table.layers[3].pitch[511] == 0, "Pitch curve or final entry changed");
        bytes[5] = 1;
        Reject(bytes);
        bytes[5] = 0;
        bytes.pop_back();
        Reject(bytes);
        bytes.push_back(0);
        put(0x134, 0xffffffff);
        Reject(bytes);
        put(0x134, 0);
        Reject(bytes);

        // Optional local asset check: directory containing ENGINE.BNK/.CTB/.LTB.
        if (argc == 2) {
            std::filesystem::path const directory(argv[1]);
            LibOpenNFS::Shared::EaSoundBank bank(directory / "ENGINE.BNK");
            for (auto const *name : {"ENGINE.CTB", "ENGINE.LTB"}) {
                auto const original = LoadEngineSoundTable(directory / name);
                unsigned active = 0;
                for (auto const &layer : original.layers) {
                    if (layer.bankSlot < 0)
                        continue;
                    auto const slot = static_cast<std::size_t>(layer.bankSlot);
                    Require(slot < bank.Sounds().size() && !bank.Sounds()[slot].empty(), "Engine table refers to missing bank slot");
                    Require(!bank.Decode(slot).empty(), "Engine table refers to empty sample");
                    ++active;
                }
                std::cout << name << ": " << active << " layers with decodable bank samples\n";
            }
        }
        std::cout << "Engine sound table bounds, sparse layers and curve tests passed\n";
        return 0;
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
