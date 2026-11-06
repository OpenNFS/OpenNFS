#include <NFS2/NFS2Loader.h>
#include <NFS2/TrackSky.h>
#include <Shared/FSH/FshArchive.h>
#include <Shared/TrackNames.h>
#include <iostream>

using namespace LibOpenNFS;
static void Require(bool condition, char const *message) {
    if (!condition) throw std::runtime_error(message);
}

static void CheckPaddedTexture(bool eightBit) {
    // Both images have eight stored bytes, but their visible rows occupy
    // three bytes. Padding deliberately contains an unrelated palette index.
    std::vector<uint8_t> bytes(64 + (eightBit ? 512 : 32));
    auto put = [&](unsigned offset, uint32_t value) {
        for (unsigned i=0;i<4;++i) bytes[offset+i]=uint8_t(value>>(8*i));
    };
    std::copy_n("SHPP",4,bytes.begin()); put(4,uint32_t(bytes.size())); put(8,1);
    std::copy_n("test",4,bytes.begin()+16); put(20,24);
    put(24,(eightBit ? 0x41 : 0x40) | (24<<8)); put(28,(eightBit ? 3 : 6) | (2<<16));
    put(36,0x4000); // PSH VRAM X also carries the storage quarter-turn flag.
    std::array<uint8_t,8> const indices = eightBit ? std::array<uint8_t,8>{1,2,3,255,4,5,6,255} :
        std::array<uint8_t,8>{0x21,0x43,0x65,0xff,0x87,0xa9,0xcb,0xff};
    std::copy(indices.begin(),indices.end(),bytes.begin()+40);
    put(48,0x23); put(52,eightBit ? 256 : 16);
    for (unsigned i=0;i<16;++i) bytes[64+i*2]=uint8_t(i);
    Shared::FshArchive archive;
    Require(archive.Load(bytes),"Padded PSH fixture loads");
    auto const &texture=archive.GetTexture(0);
    Require(texture.StorageRotated(),"PSH preserves packed-image orientation");
    Require(texture.RawData().size()==8,"PSH reads word-aligned rows");
    auto const pixels=texture.ToARGB32();
    for (unsigned i=0;i<pixels.size();++i)
        Require(pixels[i]==Shared::Colour::FromABGR16_1555(uint16_t(i+1)).ToARGB32(),"PSH skips row padding");
}

int main(int argc, char **argv) try {
    CheckPaddedTexture(false); CheckPaddedTexture(true);
    auto const fixture=std::filesystem::temp_directory_path()/"onfs-nfs2ps1-track-tests";
    std::filesystem::create_directories(fixture);
    {
        std::vector<uint8_t> bytes(88+4*6+21*8);
        auto put = [&](unsigned offset, uint32_t value, unsigned size) {
            for (unsigned i=0;i<size;++i) bytes[offset+i]=uint8_t(value>>(8*i));
        };
        put(0,uint32_t(bytes.size()),4); put(4,uint32_t(bytes.size()),4);
        put(64,uint32_t(bytes.size()-64),4); put(74,4,2);
        for (unsigned i=0;i<6;++i) put(76+2*i,i+1,2);
        auto const path=fixture/"groups.trk";
        { std::ofstream file(path,std::ios::binary); file.write(reinterpret_cast<char const *>(bytes.data()),bytes.size()); }
        for (auto version : {NFSVersion::NFS_2, NFSVersion::NFS_2_SE, NFSVersion::NFS_2_PS1}) {
            std::ifstream file(path,std::ios::binary);
            NFS2::TrackBlock<NFS2::PC> block(file,version);
            Require(block.nLowResPoly==3 && block.nMedResPoly==7 && block.nHighResPoly==11 && block.polygonTable.size()==21,
                    "NFS2 reads all six polygon groups");
        }
        std::filesystem::remove(path);
    }
    {
        auto const path=fixture/"sky.hrz";
        { std::ofstream file(path); file << "1,1000,90,500,-250,750,375,600,225,237,166,59,4,64,77,0,118,97,237,166,59,150,110,30"; }
        Track track(NFSVersion::NFS_2_PS1,"sky",(fixture/"sky").string());
        for (unsigned i=0;i<8;++i) {
            unsigned const width=i==0 ? 2 : 4, height=i==0 ? 1 : 2;
            std::vector<uint8_t> pixels(width*height*4,255);
            for (unsigned p=0;p<width*height;++p) pixels[p*4]=uint8_t(i+1);
            track.trackTextureAssets.emplace(i,TrackTextureAsset(i,width,height,std::move(pixels)));
        }
        auto const sky=NFS2::LoadSky(track);
        Require(sky.horizon.baseHeight==-250 && sky.horizon.imageTop==600 && sky.horizon.imageBottom==225,
                "PS1 horizon heights use the PS1 layout");
        Require(sky.horizon.skyTop==glm::vec3(0,118,97) && sky.panorama.width==64 && sky.panorama.height==2,
                "PS1 colours and unequal panel sizes");
        Require(sky.panorama.rgba[3]==0 && sky.panorama.rgba[64*4]==1 && sky.panorama.rgba[(64+63)*4]==1,
                "Cropped panels are bottom aligned and mirrored");
        std::filesystem::remove(path);
    }
    std::filesystem::remove(fixture);
    if (argc==2) {
        std::filesystem::path const root=argv[1];
        auto const names=Shared::LoadTrackNames(NFSVersion::NFS_2_PS1,root);
        Require(names.size()==7 && names.at("ztr00")=="Proving Grounds" && names.at("ztr06")=="Mediterraneo" &&
                names.at("ztr08")=="Monolithic Studios","Installed NFS2 menu names");
        for (auto const &[id,name] : names) {
            auto const track=NFS2::Loader<NFS2::PC>::LoadTrack(NFSVersion::NFS_2_PS1,(root/id).string());
            NFS2::TrkFile<NFS2::PC> raw;
            Require(NFS2::TrkFile<NFS2::PC>::Load((root/(id+".trk")).string(),raw,NFSVersion::NFS_2_PS1),"Raw track loads");
            Require(track.sky && !track.sky->panorama.rgba.empty(),"Installed PS1 horizon loads");
            unsigned polygons=0;
            for (auto const &super : raw.superBlocks) for (auto const &block : super.trackBlocks) {
                unsigned const count=block.polygonGroups[4]+block.polygonGroups[5];
                polygons+=count;
                auto const found=std::find_if(track.trackBlocks.begin(),track.trackBlocks.end(),
                    [&](auto const &b) { return b.id==block.serialNum; });
                Require(found!=track.trackBlocks.end() && found->track.front().geometry.m_textureIndices.size()==count*6,
                        "Rendered mesh contains the complete high-detail groups");
            }
            if (id=="ztr00") {
                Require(polygons==17709,"Proving Grounds full-detail polygon count");
                Require(track.globalObjects.size()==2 && !track.globalObjects[0].animation.empty() &&
                    !track.globalObjects[1].animation.empty(),"Both authored placements of the global animated mesh exist");
            }
            std::cout << id << " -> " << name << ": " << polygons << " full-detail polygons\n";
        }
    }
    std::cout << "NFS2 PS1 track tests passed\n";
} catch (std::exception const &error) { std::cerr << error.what() << '\n'; return 1; }
