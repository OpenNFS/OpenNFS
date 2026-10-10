#include "../../src/UI/Utf8.h"
#include <Common/TextEncoding.h>
#include <NFS4/PC/FEDATA/FedataFile.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

static void Require(bool condition) {
    if (!condition) throw std::runtime_error("Menu text regression");
}
static std::vector<uint32_t> Decode(std::string_view text) {
    std::vector<uint32_t> result;
    while (!text.empty()) result.push_back(OpenNFS::NextUtf8CodePoint(text));
    return result;
}
int main() {
    auto const name = LibOpenNFS::Windows1252ToUtf8("La Ni\xf1" "a");
    Require(name == "La Ni\xc3\xb1" "a");
    Require(Decode(name) == std::vector<uint32_t>{'L', 'a', ' ', 'N', 'i', 0xf1, 'a'});
    Require(Decode("\xf1" "a") == std::vector<uint32_t>{0xfffd, 'a'});
    for (auto const malformed : {"\xc2", "\xe2\x82", "\xf0\x9f\x92", "\xc0\xaf", "\xed\xa0\x80", "\xf4\x90\x80\x80"})
        for (auto code : Decode(malformed)) Require(code == 0xfffd);
    Require(Decode("\xe2\x82\xac\xf0\x9f\x98\x80") == std::vector<uint32_t>{0x20ac, 0x1f600});
    Require(LibOpenNFS::Windows1252ToUtf8("\x93Hi\x94") == "\xe2\x80\x9cHi\xe2\x80\x9d");

    // Exercise the loader boundary, not just the conversion helper.
    std::vector<char> bytes(0x500);
    auto offset = [&](size_t at, unsigned value) {
        for (unsigned i = 0; i < 4; ++i) bytes[at + i] = static_cast<char>(value >> (8 * i));
    };
    offset(LibOpenNFS::NFS4::MENU_NAME_FILEPOS_OFFSET, bytes.size());
    for (char c : std::string("La Ni\xf1" "a")) bytes.push_back(c);
    bytes.push_back(0);
    offset(LibOpenNFS::NFS4::COLOUR_TABLE_OFFSET, bytes.size());
    for (char c : std::string("Gr\xfc" "n")) bytes.push_back(c);
    bytes.push_back(0);
    auto const path = std::filesystem::temp_directory_path() / "opennfs-menu-text-test.eng";
    { std::ofstream file(path, std::ios::binary); file.write(bytes.data(), bytes.size()); }
    LibOpenNFS::NFS4::FedataFile metadata;
    Require(LibOpenNFS::NFS4::FedataFile::Load(path.string(), metadata));
    std::filesystem::remove(path);
    Require(metadata.menuName == name);
    Require(metadata.primaryColourNames.at(0) == "Gr\xc3\xbc" "n");
    std::cout << "Legacy menu names, colours and bounded UTF-8 decoding passed\n";
}
