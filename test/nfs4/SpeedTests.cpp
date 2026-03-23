#include "../../lib/LibOpenNFS/NFS4/PC/SpeedFile.h"
#include <chrono>
#include <iostream>
#include <stdexcept>

int main() {
    auto const path = std::filesystem::temp_directory_path() /
        ("opennfs-speed-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bin");
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::error_code error; std::filesystem::remove(path,error); }
    } cleanup{path};
    auto require = [](bool condition, char const *message) {
        if (!condition) throw std::runtime_error(message);
    };
    auto write = [&](std::vector<unsigned char> const &bytes) {
        std::ofstream out(path,std::ios::binary);
        for (auto byte:bytes) out.put(static_cast<char>(byte));
    };
    try {
        using namespace LibOpenNFS::NFS4;
        SpeedFile speed;
        require(!LoadSpeedFile(path,3,speed),"missing speed files must fail");
        std::vector<unsigned char> const legacy{0x12,0x30,0x67,0x78,0x56};
        auto full=legacy;
        for (float value:{-2.5f,0.0f,3.75f}) {
            auto bits=std::bit_cast<std::uint32_t>(value);
            for (unsigned shift=0;shift<32;shift+=8) full.push_back(static_cast<unsigned char>(bits>>shift));
        }
        write(full);
        require(LoadSpeedFile(path,3,speed) && speed.packedSpeeds==std::vector<std::uint8_t>{0x12,0x30} &&
                speed.lanes==std::vector<std::uint8_t>{0x67,0x78,0x56} &&
                speed.recoveryOffsets==std::vector<float>{-2.5f,0,3.75f},
                "odd row counts must preserve packed bytes and exact little-endian offsets");
        full.pop_back(); write(full);
        require(!LoadSpeedFile(path,3,speed) && speed.recoveryOffsets.back()==3.75f,
                "truncated input must not partially replace previous data");
        write(legacy);
        require(LoadSpeedFile(path,3,speed) && speed.recoveryOffsets.empty(),
                "legacy files must retain lane bytes and request derived offsets");
        require(!LoadSpeedFile(path,0,speed),"zero rows must fail");
        full.assign(legacy.begin(),legacy.end()); full.resize(17);
        full[7]=0x80; full[8]=0x7f; write(full);
        require(!LoadSpeedFile(path,3,speed),"non-finite offsets must fail");
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
