#include "../../lib/LibOpenNFS/NFS4/PC/HeightsFile.h"
#include <chrono>
#include <iostream>
#include <stdexcept>

int main() {
    auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto const path = std::filesystem::temp_directory_path() / ("opennfs-heights-"+std::to_string(stamp)+".sim");
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::error_code error; std::filesystem::remove(path,error); }
    } cleanup{path};
    auto require = [](bool condition, char const *message) {
        if (!condition) throw std::runtime_error(message);
    };
    auto write = [&](std::initializer_list<unsigned char> bytes) {
        std::ofstream file(path,std::ios::binary);
        for (auto byte : bytes) file.put(static_cast<char>(byte));
    };
    try {
        std::vector<float> heights;
        require(LibOpenNFS::NFS4::LoadCeilingHeights(path,2,heights) && heights==std::vector<float>{10,10},
                "missing files must use the original ten-unit fallback");
        write({0,0,0x80,0x3f,0,0,0x20,0x41});
        require(LibOpenNFS::NFS4::LoadCeilingHeights(path,2,heights) && heights==std::vector<float>{1,10},
                "height samples must retain their little-endian float values");
        write({0,0,0x80,0x3f});
        require(!LibOpenNFS::NFS4::LoadCeilingHeights(path,2,heights) && heights==std::vector<float>{1,10},
                "truncation must fail without partially replacing output");
        write({0,0,0x80,0x7f,0,0,0x20,0x41});
        require(!LibOpenNFS::NFS4::LoadCeilingHeights(path,2,heights),"non-finite heights must be rejected");
        require(!LibOpenNFS::NFS4::LoadCeilingHeights(path,1,heights),"extra samples must not mask row-count mismatches");
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
