#include "../../lib/LibOpenNFS/NFS4/PC/FEDATA/FedataFile.h"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>

int main(int argc, char **argv) {
    try {
        using LibOpenNFS::NFS4::FedataFile;
        if (argc == 3) {
            FedataFile data;
            if (!FedataFile::Load(argv[1],data) || data.engineLocation != std::stoi(argv[2]))
                throw std::runtime_error("Real FEData engine location mismatch");
            return 0;
        }
        auto const path = std::filesystem::temp_directory_path() /
            ("opennfs-fedata-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".eng");
        struct Cleanup {
            std::filesystem::path path;
            ~Cleanup() { std::error_code error; std::filesystem::remove(path,error); }
        } cleanup{path};
        for (unsigned location:{0u,1u,2u}) {
            std::vector<unsigned char> bytes(0x482);
            // Deliberately different bytes at file 0x3b9 and runtime+2 (0x3bb).
            bytes[0x3b9]=99; bytes[0x3bb]=static_cast<unsigned char>(location);
            bytes[0x31e]=47;
            bytes[0x37a]=0x12; bytes[0x37b]=0x40;
            bytes[0x382]=3;
            bytes[0x3c8]=0x70; bytes[0x3c9]=4;
            bytes[0x43c]=0x80; bytes[0x43d]=4;
            bytes[0x470]='C'; bytes[0x480]='R';
            {
                std::ofstream file(path,std::ios::binary);
                file.write(reinterpret_cast<char const *>(bytes.data()),bytes.size());
            }
            FedataFile data;
            if (!FedataFile::Load(path.string(),data) || data.engineLocation != location || data.menuName != "C")
                throw std::runtime_error("Engine location must use file offset 0x3bb and preserve menu parsing");
            if (data.serial != 47 || data.vehicleFlags != 0x4012 || data.vehicleClass != 3)
                throw std::runtime_error("Opponent metadata must use file offsets, not runtime offsets");
        }
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
