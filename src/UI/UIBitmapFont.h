#pragma once

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>

namespace OpenNFS {
    // NFS3 FFN: a 32-byte header, packed 11-byte glyph records, then a
    // 16-byte bitmap header and a high-nibble-first 4-bit coverage atlas.
    struct UIBitmapFont {
        struct Glyph {
            uint16_t code, x, y;
            uint8_t width, height, advance;
            int8_t left, top;
        };
        uint16_t width{}, height{};
        float baseline{0};
        std::vector<Glyph> glyphs;
        std::vector<uint8_t> coverage;

        static UIBitmapFont Load(std::string const &path) {
            std::ifstream file(path, std::ios::binary);
            std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file), {}};
            auto u16 = [&bytes](size_t at) -> uint16_t {
                if (at + 2 > bytes.size()) throw std::runtime_error("Truncated FFN");
                return bytes[at] | (uint16_t(bytes[at + 1]) << 8);
            };
            auto u32 = [&u16](size_t at) -> uint32_t { return u16(at) | (uint32_t(u16(at + 2)) << 16); };
            if (bytes.size() < 32 || std::string(bytes.begin(), bytes.begin() + 4) != "FNTF")
                throw std::runtime_error("Invalid FFN header: " + path);
            size_t const count = u16(10), bitmap = u32(28);
            if (32 + count * 11 > bitmap || bitmap + 16 > bytes.size() || bytes[bitmap] != 0x7a)
                throw std::runtime_error("Invalid FFN bitmap: " + path);
            UIBitmapFont font;
            font.width = u16(bitmap + 4);
            font.height = u16(bitmap + 6);
            size_t const pixels = size_t(font.width) * font.height;
            if (!pixels || bitmap + 16 + (pixels + 1) / 2 > bytes.size())
                throw std::runtime_error("Truncated FFN atlas: " + path);
            font.coverage.resize(pixels);
            for (size_t i = 0; i < pixels; ++i) {
                uint8_t const packed = bytes[bitmap + 16 + i / 2];
                font.coverage[i] = ((i % 2 == 0 ? packed >> 4 : packed & 15) * 17);
            }
            for (size_t i = 0; i < count; ++i) {
                size_t const at = 32 + i * 11;
                Glyph glyph{u16(at), u16(at + 4), u16(at + 6), bytes[at + 2], bytes[at + 3],
                            bytes[at + 8], int8_t(bytes[at + 9]), int8_t(bytes[at + 10])};
                if (glyph.x + glyph.width > font.width || glyph.y + glyph.height > font.height)
                    throw std::runtime_error("FFN glyph outside atlas: " + path);
                if (glyph.code == 'H') font.baseline = glyph.top + glyph.height;
                font.glyphs.push_back(glyph);
            }
            if (font.baseline <= 0) throw std::runtime_error("Missing FFN baseline glyph");
            return font;
        }
    };
} // namespace OpenNFS
