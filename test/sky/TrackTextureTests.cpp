#include <Shared/FSH/FshFile.h>
#include <NFS2/TextureTransparency.h>
#include <array>
#include <iostream>

int main(int argc, char **argv) {
    try {
        auto require=[](bool ok, char const *message) { if (!ok) throw std::runtime_error(message); };
        std::vector<uint8_t> colourKeys{0,248,0,255, 0,251,0,255, 0,255,0,255, 0,236,0,255, 8,251,8,255};
        LibOpenNFS::NFS2::ApplyTrackColourKey(colourKeys, NFSVersion::NFS_2_SE);
        require(colourKeys[3] == 0 && colourKeys[7] == 0 && colourKeys[11] == 0 &&
                colourKeys[15] == 255 && colourKeys[19] == 255, "SE green keys leave ordinary foliage opaque");
        require(colourKeys[1] == 0 && colourKeys[5] == 0, "Invisible keys cannot bleed green through filtering");
        // Proving Grounds uses index 255 despite supplying only 128 colours.
        // An unchecked lookup aborted in Debug and read stale memory in Release.
        using namespace LibOpenNFS::Shared;
        FshTexture indexed("short-palette", 3, 1, PixelFormat::Indexed8Bit);
        indexed.GetPalette().Resize(128);
        indexed.GetPalette()[127] = Colour(10, 20, 30, 255);
        indexed.RawData() = {127, 128, 255};
        auto const indexedPixels = indexed.ToARGB32();
        require(indexedPixels[0] == 0xff0a141e && indexedPixels[1] == 0 && indexedPixels[2] == 0,
                "short 8-bit palettes preserve valid colours and make missing entries transparent");
        FshTexture indexed4("short-palette", 2, 1, PixelFormat::Indexed4Bit);
        indexed4.GetPalette().Resize(1);
        indexed4.GetPalette()[0] = Colour(10, 20, 30, 255);
        indexed4.RawData() = {0xf0, 0};
        require(indexed4.ToARGB32() == std::vector<uint32_t>{0xff0a141e, 0}, "short 4-bit palette is bounded too");
        // Separate groups of variants, unrelated text and repeated names match
        // the converted-track layout; mirrored entries are not adjacent pairs.
        std::array<std::string,7> tags{"<nonmirrored>","<nonmirrored>","<mirrored>","<mirrored>","<additive>","", "A1"};
        std::vector<std::uint8_t> bytes(16+tags.size()*8);
        auto put=[&](std::size_t offset, std::uint32_t value) {
            for (unsigned i=0;i<4;++i) bytes[offset+i]=static_cast<std::uint8_t>(value>>(8*i));
        };
        std::copy_n("SHPI",4,bytes.begin());
        put(8,static_cast<std::uint32_t>(tags.size()));
        for (unsigned i=0;i<tags.size();++i) {
            std::copy_n("0000",4,bytes.begin()+16+i*8);
            put(20+i*8,static_cast<std::uint32_t>(bytes.size()));
            auto const entry=bytes.size();
            bytes.resize(entry+20); // 16-byte header and one RGBA texel
            put(entry,0x7d | (tags[i].empty() ? 0 : 20<<8));
            bytes[entry+4]=1; bytes[entry+6]=1;
            bytes[entry+16]=static_cast<std::uint8_t>(i*20); bytes[entry+19]=255;
            if (!tags[i].empty()) {
                auto const attachment=bytes.size();
                bytes.resize(attachment+8+tags[i].size()+1);
                put(attachment,0x6f); put(attachment+4,static_cast<std::uint32_t>(tags[i].size()+1));
                std::copy(tags[i].begin(),tags[i].end(),bytes.begin()+attachment+8);
            }
        }
        put(4,static_cast<std::uint32_t>(bytes.size()));
        LibOpenNFS::Shared::FshArchive all,normal;
        require(all.Load(bytes),"unfiltered fixture loads");
        require(normal.Load(bytes,true),"filtered fixture loads");
        require(all.TextureCount()==7 && normal.TextureCount()==5,"only explicitly mirrored entries are omitted");
        for (unsigned i=0;i<tags.size();++i) {
            auto const &text=all.GetTexture(i).TextAttachments();
            require(tags[i].empty() ? text.empty() : text.size()==1 && text.front()==tags[i],
                    "FSH text attachments preserve the current entry's metadata without its terminator");
        }
        unsigned index=0;
        for (unsigned original : {0u,1u,4u,5u,6u})
            require(normal.GetTexture(index++).ToRGBA()==all.GetTexture(original).ToRGBA(),"filter preserves pixel data and directory order");
        if (argc==2) {
            require(normal.Load(argv[1],true),"installed track archive loads");
            require(normal.TextureCount()==174,"Hometown retains 174 nonmirrored entries");
            require(normal.GetTexture(9).Name()=="0011" && normal.GetTexture(10).Name()=="0012" &&
                    normal.GetTexture(11).Name()=="0013" && normal.GetTexture(12).Name()=="0014",
                    "Hometown grouped variants preserve following texture indices");
            require(normal.GetTexture(20).Name()=="0022","additive tag does not remove the following Hometown texture");
        }
        std::cout<<"Track texture filtering tests passed\n";
    } catch (std::exception const &error) { std::cerr<<error.what()<<'\n'; return 1; }
}
