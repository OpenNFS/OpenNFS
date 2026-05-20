#include <Shared/GF/GfxFont.h>
#include <bit>
#include <iostream>
#include <stdexcept>

using LibOpenNFS::Shared::GfxFont;

int main(int argc, char **argv) {
    try {
        if (argc == 2) {
            auto const font = GfxFont::Load(argv[1]);
            std::size_t vertices = 0, triangles = 0;
            for (auto const &glyph : font.glyphs) { vertices += glyph.vertices.size(); triangles += glyph.triangles.size(); }
            std::cout << unsigned(font.characterCount) << " glyphs, " << vertices << " vertices, " << triangles << " triangles\n";
            for (unsigned char character : std::string("123GO")) {
                auto const &glyph = font.glyphs[character];
                if (glyph.triangles.size() <= glyph.frontTriangleCount) throw std::runtime_error("Missing original glyph extrusion");
                std::cout << character << ": " << glyph.vertices.size() << " vertices, " << glyph.triangles.size() << " triangles\n";
            }
            return 0;
        }
        std::vector<std::uint8_t> bytes(0x2010 + 3 * 24 + 15);
        bytes[0] = '1'; bytes[1] = 1;
        std::size_t const record = 16 + '1' * 32;
        bytes[record] = bytes[record + 1] = 1;
        bytes[record + 2] = bytes[record + 3] = 3;
        // Serialized pointers must not be followed by a portable reader.
        for (unsigned i = 16; i < 32; ++i) bytes[record + i] = 0xFF;
        auto put = [&](std::size_t at, float value) {
            auto bits = std::bit_cast<std::uint32_t>(value);
            for (unsigned i = 0; i < 4; ++i) bytes[at + i] = static_cast<std::uint8_t>(bits >> (8 * i));
        };
        put(record + 4, 12.f);
        put(0x2010 + 12, 10.f);
        put(0x2010 + 28, 20.f);
        bytes[0x2010 + 72 + 1] = 1; bytes[0x2010 + 72 + 2] = 2;
        auto const font = GfxFont::Read(bytes);
        auto const &one = font.glyphs['1'];
        if (one.advance != 12.f || one.vertices[1][0] != 10.f || one.vertices[2][1] != 20.f || one.triangles[0][2] != 2)
            throw std::runtime_error("Geometric font data changed during parsing");
        auto rejects = [](auto const &data) {
            try { (void)GfxFont::Read(data); } catch (std::runtime_error const &) { return; }
            throw std::runtime_error("Malformed geometric font accepted");
        };
        bytes[0x2010 + 72] = 3; rejects(bytes); bytes[0x2010 + 72] = 0;
        bytes.pop_back(); rejects(bytes);
        std::cout << "Geometric font parsing passed\n";
    } catch (std::exception const &error) { std::cerr << error.what() << '\n'; return 1; }
}
