#include <Shared/FSH/FshArchive.h>
#include <Shared/TrackNames.h>
#include <NFS2/NFS2Loader.h>
#include <NFS2/TextureMapping.h>
#include <Shared/HRZ/TrackSky.h>
#include <iostream>
#include <cstring>

int main(int argc, char **argv) try {
    using namespace LibOpenNFS;
    auto require = [](bool ok, char const *message) { if (!ok) throw std::runtime_error(message); };
    // Odd-width rows have a padding nibble. A local CLUT takes precedence over
    // a deliberately different global palette in the same archive.
    std::vector<uint8_t> bytes(148);
    auto put = [&](unsigned offset, uint32_t value) {
        for (unsigned i=0; i<4; ++i) bytes[offset+i] = uint8_t(value >> (i*8));
    };
    std::copy_n("SHPP",4,bytes.begin()); put(4,148); put(8,2);
    std::copy_n("test",4,bytes.begin()+16); put(20,32);
    std::copy_n("!pal",4,bytes.begin()+24); put(28,100);
    put(32,0x40 | (20<<8)); put(36,3 | (2<<16));
    bytes[48]=0x21; bytes[49]=0xf3; bytes[50]=0x54; bytes[51]=0xe6;
    put(52,0x23); put(56,16); put(100,0x23); put(104,16);
    for (unsigned i=0; i<16; ++i) bytes[68+i*2]=uint8_t(i);
    bytes[118]=0xe0; bytes[119]=3; // Global index 1 is green, local index 1 is red.
    Shared::FshArchive archive;
    require(archive.Load(bytes),"Packed PSH fixture loads");
    auto const &texture=archive.GetTexture(0);
    require(texture.RawData().size()==4,"4-bit archive reads packed rows, not palette bytes");
    auto pixels=texture.ToARGB32();
    for (unsigned i=0; i<6; ++i)
        require(pixels[i]==Shared::Colour::FromABGR16_1555(uint16_t(i+1)).ToARGB32(),"Packed nibbles, row padding or local palette incorrect");
    require(Shared::Colour::FromABGR16_1555(0).a==0 && Shared::Colour::FromABGR16_1555(0x8000).a==255,
            "PS1 transparent zero and opaque black remain distinct");
    std::array<uint8_t,6> const packedPolygon{0x75,1,0,1,2,3};
    NFS2::PS1::POLYGONDATA polygon;
    static_assert(sizeof(polygon)==6);
    std::memcpy(&polygon,packedPolygon.data(),sizeof(polygon));
    require(polygon.texture==373 && polygon.vertex[3]==3,"PS1 polygon keeps the high texture-index byte");
    // Six counts in the 88-byte PS1 block header, paired by LOD. Nonzero
    // secondary groups catch the former three-count-plus-padding layout.
    {
        std::vector<uint8_t> blockBytes(88 + 4*8 + 21*6);
        auto word = [&](size_t offset, uint32_t value, unsigned size) {
            for (unsigned i=0;i<size;++i) blockBytes[offset+i]=uint8_t(value>>(i*8));
        };
        word(0,uint32_t(blockBytes.size()),4); word(4,uint32_t(blockBytes.size()),4);
        word(64,uint32_t(blockBytes.size()-64),4); word(74,4,2);
        for (unsigned i=0;i<6;++i) word(76+i*2,i+1,2);
        auto const path=std::filesystem::temp_directory_path()/"onfs-ps1-lod-test.trk";
        { std::ofstream out(path,std::ios::binary); out.write(reinterpret_cast<char const *>(blockBytes.data()),blockBytes.size()); }
        std::ifstream input(path,std::ios::binary);
        NFS2::TrackBlock<NFS2::PS1> block(input,NFSVersion::NFS_3_PS1);
        input.close(); std::filesystem::remove(path);
        require(block.nLowResPoly==3 && block.nMedResPoly==7 && block.nHighResPoly==11 && block.polygonTable.size()==21,
                "All six PS1 polygon groups are read in LOD order");
    }
    bytes.assign(44,0);
    std::copy_n("SHPP",4,bytes.begin()); put(4,44); put(8,1);
    std::copy_n("test",4,bytes.begin()+16); put(20,24);
    put(24,0x79); put(28,2 | (1<<16)); put(40,0x8000001f);
    require(archive.Load(bytes) && archive.TextureCount()==1,"Direct-colour PSH loads");
    auto const direct=archive.GetTexture(0).ToARGB32();
    require(direct.size()==2 && direct[0]==0xffff0000 && direct[1]==0xff000000,"Direct PS1 pixels are read as 16-bit colour");

    // Independent GPU corner permutations from PAL 800c49bc's five cases.
    constexpr unsigned permutations[5][4]{{1,0,3,2},{2,3,0,1},{2,0,3,1},{3,2,1,0},{1,3,0,2}};
    constexpr unsigned submitted[]{1,0,2,1,2,3};
    TrackTextureAsset atlas; atlas.maxU=.5f; atlas.maxV=.25f;
    for (unsigned flags=0; flags<128; ++flags) {
        std::array<glm::vec2,4> corners{{{0,0},{1,0},{0,1},{1,1}}};
        auto apply = [&](unsigned operation) {
            auto source=corners;
            for (unsigned i=0;i<4;++i) corners[i]=source[permutations[operation][i]];
        };
        if (flags & 0x50) apply(flags & 0x10 ? 0 : 1);
        if (flags & 0x0e) apply(flags & 2 ? 2 : (flags & 4 ? 3 : 4));
        auto const uvs=NFS2::TextureCoordinates(uint16_t(flags<<8),atlas);
        for (unsigned i=0;i<6;++i)
            require(uvs[i]==corners[submitted[i]]*glm::vec2(.5f,.25f),"PS1 UV flags differ from original GPU permutations");
    }
    if (argc==2) {
        auto const directory=std::filesystem::path(argv[1]);
        auto const names=Shared::LoadTrackNames(NFSVersion::NFS_3_PS1,directory);
        require(names.size()==15 && names.at("zzztr00a")=="Hometown" && names.at("zzztr03b")=="Aquatica" &&
            names.at("zzztr08a")=="Space Race" && names.at("zzztr05b")=="Scorpio-7", "Original menu text and physical track mapping");
        NFS2::TrkFile<NFS2::PS1> raw;
        NFS2::ColFile<NFS2::PS1> catalogue;
        require(NFS2::TrkFile<NFS2::PS1>::Load((directory/"zzztr00a.trk").string(),raw,NFSVersion::NFS_3_PS1) &&
            NFS2::ColFile<NFS2::PS1>::Load((directory/"ztr00a.col").string(),catalogue,NFSVersion::NFS_3_PS1),"Hometown source geometry loads");
        auto const remap=catalogue.GetExtraObjectBlock(NFS2::TEXTURE_BLOCK_ID).polyToQfsTexTable;
        for (auto const &[id,name] : names) {
            auto track=NFS2::Loader<NFS2::PS1>::LoadTrack(NFSVersion::NFS_3_PS1,(directory/id).string());
            require(track.nBlocks && !track.virtualRoad.empty() && track.sky,"PS1 track and sky load");
            if (id=="zzztr00a") {
                unsigned highIndices=0;
                for (auto const &super : raw.superBlocks) for (auto const &block : super.trackBlocks) {
                    auto const converted=std::find_if(track.trackBlocks.begin(),track.trackBlocks.end(),
                        [&](auto const &item) { return item.id==block.serialNum; });
                    require(converted!=track.trackBlocks.end(),"Converted track block exists");
                    auto const &indices=converted->track.front().geometry.m_textureIndices;
                    for (unsigned i=0;i<block.nHighResPoly;++i) {
                        auto const source=block.polygonTable.at(block.nLowResPoly+block.nMedResPoly+i).texture;
                        highIndices+=source>255;
                        require(indices.at(i*6)==remap.at(source).texNumber,"Mesh texture index preserves the full COL remapping");
                    }
                }
                require(highIndices>100,"Real track covers indices beyond the first 256 entries");
            }
            if (track.sky->horizon.hasImage) {
                auto const &sky=track.sky->panorama;
                auto const &panel=track.trackTextureAssets.at(0);
                require(std::equal(panel.data.end()-panel.width*4,panel.data.end(),
                    sky.rgba.begin()+size_t(sky.height-1)*sky.width*4),"Cropped horizon sectors align at their bottom edge");
            }
            std::cout << id << " -> " << name << ": " << track.trackTextureAssets.size() << " textures\n";
        }
    }
    std::cout << "PS1 packed textures, palette precedence and all 128 UV flag combinations passed\n";
} catch (std::exception const &error) { std::cerr << error.what() << '\n'; return 1; }
