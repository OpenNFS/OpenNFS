#include "../../src/UI/UIBitmapFont.h"
#include <cassert>
#include <filesystem>
#include <iostream>

int main() {
    auto path = std::filesystem::temp_directory_path() / "opennfs-font-test.ffn";
    std::vector<uint8_t> data(64);
    std::copy_n("FNTF", 4, data.begin());
    data[10] = 1; // One H glyph.
    data[28] = 44; // Bitmap starts after the packed character table.
    data[32] = 'H'; data[34] = 2; data[35] = 2;
    data[40] = 3; data[41] = 1; data[42] = 1;
    data[44] = 0x7a; data[48] = 2; data[50] = 2;
    data[60] = 0x0f; data[61] = 0x87;
    auto write = [&] { std::ofstream f(path, std::ios::binary); f.write(reinterpret_cast<char const *>(data.data()), data.size()); };
    auto rejects = [&] {
        write();
        try { OpenNFS::UIBitmapFont::Load(path.string()); } catch (std::runtime_error const &) { return true; }
        return false;
    };
    write();
    auto font = OpenNFS::UIBitmapFont::Load(path.string());
    assert(font.width == 2 && font.height == 2 && font.baseline == 3);
    assert((font.coverage == std::vector<uint8_t>{0, 255, 136, 119}));
    assert(font.glyphs[0].advance == 3 && font.glyphs[0].left == 1);
    data[36] = 2; assert(rejects()); // Glyph runs outside atlas.
    data[36] = 0; data[28] = 33; assert(rejects()); // Bitmap overlaps character table.
    data[28] = 44; data.resize(61); assert(rejects()); // Truncated packed pixels.
    data.resize(10); assert(rejects()); // Truncated header.
    std::filesystem::remove(path);
    std::cout << "Bitmap font tests passed\n";
}
