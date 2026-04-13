#include <Shared/HRZ/TrackSky.h>
#include <iostream>

namespace {
    void Require(bool condition, char const *message) {
        if (!condition) throw std::runtime_error(message);
    }
}

int main() {
    using namespace LibOpenNFS::Shared;
    try {
        std::array<FshTexture,8> textures;
        std::array<FshTexture const *,8> sectors;
        for (unsigned i=0; i<8; ++i) {
            textures[i] = FshTexture("same",1,1,PixelFormat::ARGB32);
            textures[i].RawData() = {3,2,std::uint8_t(i),64};
            sectors[i] = &textures[i];
        }
        auto const strip = JoinHorizon(sectors);
        Require(strip.width==8 && strip.height==1,"horizon sectors must preserve their dimensions");
        for (unsigned i=0; i<8; ++i)
            Require(strip.rgba[i*4]==i && strip.rgba[i*4+1]==2 && strip.rgba[i*4+2]==3 && strip.rgba[i*4+3]==64,
                    "sector joining must preserve order, colours and alpha despite repeated names");
        auto const repeated=ExpandNFS4Horizon(strip,false);
        auto const mirrored=ExpandNFS4Horizon(strip,true);
        for (unsigned i=0; i<16; ++i) {
            Require(repeated.rgba[i*4]==i%8,"NFS4 unmirrored horizon must repeat its eight panels");
            Require(mirrored.rgba[i*4]==(i<8 ? i : 15-i),"NFS4 mirrored horizon must reverse its second half");
            Require(mirrored.rgba[i*4+3]==64,"NFS4 panel expansion must preserve alpha");
        }
        sectors[4] = nullptr;
        bool rejected = false;
        try { (void)JoinHorizon(sectors); } catch (std::runtime_error const &) { rejected = true; }
        Require(rejected,"an incomplete horizon must not silently produce a broken strip");

        auto const path = std::filesystem::temp_directory_path()/"opennfs-track-sky-test.hrz";
        {
            std::ofstream file(path);
            file << "/* The radius of the horizon */\n1700,\n"
                 << "/* The angle of rotation for the horizon in degrees. */\n90,\n"
                 << "/* r,g,b value at top of Gourad shaded SKY area */\n25,10,7\n"
                 << "/* r,g,b values for base of Gourad shaded SKY area */\n221,203,104, /* sun */\n80,90,100,\n";
        }
        HrzFile hrz;
        Require(HrzFile::Load(path.string(),hrz),"HRZ settings must parse");
        Require(hrz.horizon.skyTop==glm::vec3(25,10,7) && hrz.horizon.oppositeSkyBottom==glm::vec3(80,90,100),
                "HRZ colours must accept a missing trailing comma and retain opposite-sun colour");
        Require(hrz.horizon.radius==1700 && std::abs(hrz.horizon.rotationRadians-1.5707963f)<.00001f,
                "HRZ horizon geometry must retain radius and convert degrees to radians");
        std::filesystem::remove(path);
        auto const iniPath=std::filesystem::temp_directory_path()/"opennfs-track-sky-test.ini";
        {
            std::ofstream file(iniPath);
            file << "[strip]\nhrzfRadius=1500\nhrzSkyTopColor=[25,10,7]\nhrzAngle=0.25\nhrzMirror=1\n";
        }
        auto const nfs4=LoadNFS4Horizon(iniPath);
        Require(std::abs(nfs4.rotationRadians-1.5707963f)<.00001f && nfs4.mirror,
                "NFS4 rotation must convert turns to radians and retain mirroring");
        std::filesystem::remove(iniPath);
        std::cout << "Track sky asset tests passed\n";
        return 0;
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
