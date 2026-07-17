#include <Shared/HRZ/TrackSky.h>
#include <iostream>
#include "../../src/Renderer/NFS3/FogDistance.h"
#include "../../src/Renderer/GlideFog.h"
#include "../../src/Renderer/FogRegions.h"
#include "../../src/Renderer/NFS4/FogDistance.h"

namespace {
    void Require(bool condition, char const *message) {
        if (!condition) throw std::runtime_error(message);
    }
}

int main() {
    using namespace LibOpenNFS::Shared;
    try {
        auto const fogTable=OpenNFS::GlideFog::Generate(1.f/500.f);
        Require(fogTable[0]==1 && fogTable[16]==8 && fogTable[32]==102 && fogTable[63]==255,
                "Glide fog must retain the original driver byte values across depth exponents");
        Require(OpenNFS::GlideFog::Depth(0)==1 && OpenNFS::GlideFog::Depth(4)==2 &&
                OpenNFS::GlideFog::Depth(32)==256,"Glide table depths use four entries per exponent");
        OpenNFS::NFS3::FogDistance fogDistance;
        Require(OpenNFS::NFS3::FogDistance::SkyScale(900,.5f)==4 &&
                OpenNFS::NFS3::FogDistance::SkyScale(1100,.5f)==6,
                "Sky scale retains nearest-even rounding at half steps");
        Require(OpenNFS::NFS3::FogDistance::ScaledRange(0,15)==7500 &&
                OpenNFS::NFS3::FogDistance::SkyScale(1500,1.f)==0,
                "Sky fog accepts zero density and the full-horizon zero scale");
        Require(!fogDistance.SetDensity(50,false),"Initially disabled fog sends no update");
        Require(fogDistance.SetDensity(50,true)==250,"Fog density converts to driver range");
        Require(!fogDistance.SetDensity(0,true) && fogDistance.Density()==50,
                "Zero density preserves the previous original driver state");
        Require(fogDistance.SetDensity(80,false)==500 && !fogDistance.SetDensity(80,false),
                "Disabling fog resets its range only once");
        Require(fogDistance.SetDensity(100,true)==5 && fogDistance.SetDensity(101,true)==5,
                "Dense fog retains the original minimum range");
        Require(OpenNFS::NFS4::FogDistance::WorldRange(0)==0 &&
                OpenNFS::NFS4::FogDistance::GlideRange(4095)==4095 &&
                OpenNFS::NFS4::FogDistance::GlideRange(4096)==0,
                "HS preserves zero-density disable and the installed Glide integer-range boundary");
        std::array<FogRegion,2> fogRegions{};
        for (auto &region:fogRegions) { region.centreSlice=5; region.endSlice=10; }
        fogRegions[1].centre.density=50;
        Require(OpenNFS::Fog::EvaluateFogRegions(5,{},fogRegions).density==0 &&
                OpenNFS::Fog::EvaluateFogRegions(5,{},fogRegions,OpenNFS::Fog::ZeroDensityRegions::Ignore).density==50,
                "Only HS skips all-zero density region slots");
        std::array<FshTexture,8> textures;
        FshTexture sun("SUNN",1,1,PixelFormat::ARGB32);
        sun.AddTextAttachment("A0 B45 R30 INFRONT NOADD");
        auto const moon=ReadSunMetadata(&sun);
        Require(moon.enabled && moon.theta==0 && moon.rho==.125f && moon.radius==300 &&
                moon.inFront && !moon.rotates && !moon.additive,"Moon metadata retains geometry and blend flags");
        Require(!ReadSunMetadata(nullptr).enabled,"Missing sun texture disables the sun");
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
            file << "/*Fog Color (r,g,b) and Density (%), (%)effect on pixmap*/\n134,134,140,5,70,\n"
                    "/*Number of Dynamic Fog Regions*/\n1,\n/*Fog Region 1*/\n"
                    "134,134,140,5,\n183,184,190,55,\n183,184,190,70,\n150,\n175,\n200,\n";
            file << "/* The radius of the horizon */\n1700,\n"
                 << "/* The angle of rotation for the horizon in degrees. */\n90,\n"
                 << "/* r,g,b value at top of Gourad shaded SKY area */\n25,10,7\n"
                 << "/* r,g,b values for base of Gourad shaded SKY area */\n221,203,104, /* sun */\n80,90,100,\n";
            file << "/*Cloud Type 0, 1 additive, 2 blend*/\n1,\n/*Fog Clouds?*/\n1,\n"
                    "/*Visual Height 100-1000*/\n500,\n/*Cloud dome offset*/\n-100,250,\n"
                    "/*Cloud bright (0-255), Cloud Variance (< bright), Nimbus Effect(%)*/\n235,208,80,\n"
                    "/*WindSpeed (clouds) mph, dir*/\n10,100,\n";
        }
        HrzFile hrz;
        Require(HrzFile::Load(path.string(),hrz),"HRZ settings must parse");
        Require(hrz.horizon.skyTop==glm::vec3(25,10,7) && hrz.horizon.oppositeSkyBottom==glm::vec3(80,90,100),
                "HRZ colours must accept a missing trailing comma and retain opposite-sun colour");
        Require(hrz.horizon.radius==1700 && std::abs(hrz.horizon.rotationRadians-1.5707963f)<.00001f,
                "HRZ horizon geometry must retain radius and convert degrees to radians");
        auto const nfs3Clouds=LoadNFS3Clouds(path);
        auto const fog=LoadNFS3Fog(path);
        Require(fog.base.density==5 && fog.base.colour[2]==140 && std::abs(fog.horizonAmount-.7f)<.000001f &&
                fog.regions.size()==1 && fog.regions[0].centreSlice==175 && fog.regions[0].centre.density==55,
                "HRZ fog retains base and region settings in file order");
        Require(nfs3Clouds.format==CloudFormat::NFS3 && nfs3Clouds.height==750 && nfs3Clouds.offset==-100 &&
                nfs3Clouds.nimbus==0 && nfs3Clouds.brightness==235 && nfs3Clouds.variance==208 &&
                nfs3Clouds.windSpeed==10 && nfs3Clouds.windDirection==100 && nfs3Clouds.type==1,
                "NFS3 clouds must preserve original height scaling and integer nimbus conversion");
        {
            std::ofstream file(path);
            file << "/*Number of Dynamic Fog Regions*/\n0,\n/*Fog Region 1*/\n"
                    "/*Cloud Type*/\n1,\n";
        }
        Require(LoadNFS3Fog(path).regions.empty(),"Zero-region HRZ must ignore leftover region comments");
        std::filesystem::remove(path);
        auto const iniPath=std::filesystem::temp_directory_path()/"opennfs-track-sky-test.ini";
        {
            std::ofstream file(iniPath);
            file << "[strip]\nhrzfRadius=1500\nhrzSkyTopColor=[25,10,7]\nhrzAngle=0.25\nhrzMirror=1\n";
            file << "[clouds]\ncloudType=2\ncloudBright=300\ncloudVariance=400\ncloudNimbus=0.65\n"
                    "cloudYOffset=-175\ncloudHeight=850\ncloudUscale=0\ncloudVscale=2\n"
                    "cloudFog=0\ncloudVisualHeight=600\nwindSpeed=12\nwindDir=200\n"
                    "[sun]\ncloudHeight=999\nhasSun=1\nangleTheta=0.56\nangleRho=0.13\nradius=250\n"
                    "rotates=1\nadditive=1\ninFront=0\n";
        }
        auto const nfs4=LoadNFS4Horizon(iniPath);
        auto const iniSun=LoadNFS4Sun(iniPath,&sun);
        Require(iniSun.enabled && iniSun.theta==.56f && iniSun.radius==250 && iniSun.rotates &&
                iniSun.additive && !iniSun.inFront,"Explicit HS sun settings override texture metadata");
        Require(!LoadNFS4Sun(iniPath,nullptr).enabled,"INI cannot enable a missing sun texture");
        Require(std::abs(nfs4.rotationRadians-1.5707963f)<.00001f && nfs4.mirror,
                "NFS4 rotation must convert turns to radians and retain mirroring");
        auto const clouds=LoadNFS4Clouds(iniPath);
        Require(clouds.type==2 && clouds.brightness==255 && clouds.variance==255 && !clouds.fog,
                "Cloud flags and bounded brightness must load");
        Require(clouds.height==850 && clouds.offset==-175 && clouds.uScale==1 && clouds.vScale==2 &&
                clouds.visualHeight==600 && clouds.windSpeed==12 && clouds.windDirection==200,
                "Cloud geometry and wind must load only from the clouds section");
        {
            std::ofstream file(iniPath);
            file << "[FOG]\n fogColor = [260,-1,33]\nfogDensity=150\nfogHorizon=1.5\nfogNumRegions=33\n"
                    "[fog region 0]\nstartSlice=-5\ncenterSlice=4\nendSlice=3\n"
                    "s_color=[1,2,3]\nc_color=[4,5,6]\ne_color=[7,8,9]\n"
                    "s_density=-10\nc_density=120\ne_density=30\n"
                    "[fog region 1]\nstartSlice=99\ncenterSlice=-1\nendSlice=999\n"
                    "[other]\nfogDensity=20\n";
        }
        auto const hsFog=LoadNFS4Fog(iniPath,10);
        Require(hsFog.base.density==100 && hsFog.horizonAmount==1 && hsFog.base.colour[0]==4 &&
                hsFog.base.colour[1]==255 && hsFog.regions.size()==31,"HS fog retains colour bytes and original limits");
        Require(hsFog.regions[0].startSlice==0 && hsFog.regions[0].centreSlice==4 && hsFog.regions[0].endSlice==4 &&
                hsFog.regions[0].start.density==0 && hsFog.regions[0].centre.density==100 &&
                hsFog.regions[0].end.colour[2]==9,"HS fog clamps ordered region rows and densities");
        Require(hsFog.regions[1].startSlice==9 && hsFog.regions[1].centreSlice==9 && hsFog.regions[1].endSlice==9 &&
                hsFog.regions[30].centre.density==0,"HS fog bounds rows by the track and retains empty slots");
        std::filesystem::remove(iniPath);
        std::cout << "Track sky asset tests passed\n";
        return 0;
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
