#include <NFS2/PerformanceData.h>
#include <iostream>
#include <stdexcept>

int main(int argc, char **argv) {
    try {
        std::array<uint8_t, 356> bytes{};
        auto write = [&](size_t offset, int32_t value) {
            for (int i = 0; i < 4; ++i) bytes[offset+i] = (uint32_t(value) >> (i*8)) & 255;
        };
        write(0, 1230 * 65536); write(4, 8); write(8, 8);
        write(20, 290 * 65536); write(52, 65536);
        for (int i = 0; i < 41; ++i) write(76+i*4, (200+i) * 65536);
        write(240, 8600); write(244, 90 * 65536); write(252, 10 * 65536);
        write(256, 32768); write(292, 3 * 65536); write(312, 3 * 65536);
        auto data = LibOpenNFS::NFS2::ReadPerformanceData(bytes);
        if (!data || data->mass != 1230 || data->maxSpeed != 324 || data->torqueCurve.size() != 41 ||
            data->torqueCurve.back() != 240 || data->maximumBrakingDeceleration != 10)
            throw std::runtime_error("Performance units or table decoding failed");
        write(4, 200);
        if (LibOpenNFS::NFS2::ReadPerformanceData(bytes) ||
            LibOpenNFS::NFS2::ReadPerformanceData(std::span(bytes).first(355)))
            throw std::runtime_error("Invalid performance record accepted");
        // A two-symbol Huffman alphabet: escape (0) and 'A' (65).
        // Decode one A, repeat it twice, then terminate explicitly.
        std::vector<uint8_t> packed{0x30, 0xfb, 0, 0, 3, 0};
        unsigned bitCount = 48;
        auto bits = [&](uint32_t value, unsigned width) {
            while (width--) {
                if (bitCount % 8 == 0) packed.push_back(0);
                packed[bitCount / 8] |= ((value >> width) & 1) << (7 - bitCount % 8);
                ++bitCount;
            }
        };
        auto number = [&](uint32_t value) {
            unsigned width = 2;
            while (value + 4 >= (1u << (width + 1))) ++width;
            bits(1, width - 1);
            bits(value + 4 - (1u << width), width);
        };
        number(2); number(0); number(64);
        bits(1, 1); bits(0, 1); number(2);
        bits(0, 1); number(0); bits(1, 1);
        if (LibOpenNFS::Shared::DecompressQfs3(packed, 3) != std::vector<uint8_t>{65, 65, 65})
            throw std::runtime_error("QFS3 literal/repeat decoding failed");
        packed[0] = 0x32;
        if (LibOpenNFS::Shared::DecompressQfs3(packed, 3) != std::vector<uint8_t>{65, 130, 195})
            throw std::runtime_error("QFS3 delta decoding failed");
        auto mustReject = [](auto decode) {
            try { decode(); } catch (std::runtime_error const &) { return; }
            throw std::runtime_error("Malformed compressed stream accepted");
        };
        mustReject([&] { LibOpenNFS::Shared::DecompressQfs3(packed, 2); });
        for (size_t size = 0; size < packed.size(); ++size)
            mustReject([&] { LibOpenNFS::Shared::DecompressQfs3(std::span(packed).first(size), 3); });
        // RefPack uses a distinct LZ format. Exercise overlapping copies,
        // malformed offsets, truncated commands and advertised size mismatch.
        std::vector<uint8_t> refpack{0x10, 0xfb, 0, 0, 4, 1, 0, 65, 0xfc};
        if (LibOpenNFS::Shared::QfsCompression::Decompress(refpack) != std::vector<uint8_t>{65, 65, 65, 65})
            throw std::runtime_error("RefPack overlapping copy failed");
        for (size_t size = 0; size < refpack.size(); ++size)
            mustReject([&] { LibOpenNFS::Shared::QfsCompression::Decompress(refpack.data(), size); });
        refpack[6] = 10;
        mustReject([&] { LibOpenNFS::Shared::QfsCompression::Decompress(refpack); });
        refpack[6] = 0; refpack[4] = 3;
        mustReject([&] { LibOpenNFS::Shared::QfsCompression::Decompress(refpack); });
        unsigned count{};
        if (argc == 2) {
            for (auto const &file : std::filesystem::directory_iterator(argv[1])) {
                auto const name = file.path().filename().string();
                if ((file.path().extension() != ".dat" && file.path().extension() != ".qda") || !name.starts_with('p')) continue;
                auto car = LibOpenNFS::NFS2::LoadPerformanceData(file.path());
                if (!car) throw std::runtime_error("Failed performance file: " + name);
                ++count;
                std::cout << name << ": " << car->mass << " kg, " << car->maxSpeed << " km/h\n";
            }
            if (!count) throw std::runtime_error("No real performance files tested");
        }
        std::cout << "Performance decoding passed; " << count << " installed records\n";
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
