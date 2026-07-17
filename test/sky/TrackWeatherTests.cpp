#include <Shared/HRZ/TrackWeather.h>
#include <Shared/HRZ/TrackLighting.h>
#include <iostream>
#include "../../src/Renderer/NFS4/WeatherShelter.h"
#include "../../src/Camera/TrackContact.h"

int main(int argc, char **argv) {
    using namespace LibOpenNFS::Shared;
    try {
        auto require = [](bool v, char const *m) { if (!v) throw std::runtime_error(m); };
        using namespace OpenNFS::NFS4;
        RoadScene contactScene; contactScene.rows.resize(3); contactScene.blocks.resize(1);
        contactScene.blocks[0].polygons.resize(1); contactScene.blocks[0].polygons[0].flags=0x21;
        RoadContact contact; contact.row=2; contact.polygon=0;
        auto tracked=OpenNFS::CameraContactFromRoad(contactScene,contact);
        require(tracked && tracked->roadRow==2 && tracked->coveredPolygon,"camera keeps the followed actor's row and covered polygon");
        contact.polygon=-1;
        tracked=OpenNFS::CameraContactFromRoad(contactScene,contact);
        require(tracked && !tracked->coveredPolygon,"leaving a polygon clears camera cover without losing road row");
        contact.row=3;
        require(!OpenNFS::CameraContactFromRoad(contactScene,contact),"invalid actor road falls back to geometric camera lookup");
        require(WeatherShelterRow({0,0,1},{0,0,1},9,10,false)==1,"HS shelter lookahead wraps the lap");
        require(WeatherShelterRow({0,0,1},{0,0,1},0,10,true)==8,"HS reverse shelter lookahead");
        require(WeatherShelterRow({0,0,0},{0,0,1},0,10,true)==2,"HS zero heading takes forward lookahead");
        require(!WeatherSheltered({1,0,0},{0,0,0},{1,0,0},2,0),"HS missing right cover does not borrow left cover");
        require(WeatherSheltered({0,0,0},{0,0,0},{1,0,0},2,0),"HS exact road centre uses left cover");
        require(WeatherSheltered({1,0,0},{0,0,0},{1,0,0},0,0,true),"HS collision polygon can cover an open road");
        std::istringstream lightIni("[fog]\nAmbientRed=99\n[light]\nAmbientRed=10\nAmbientGreen=20\nAmbientBlue=30\n[other]\nAmbientRed=88\n");
        require(ReadTrackLighting(lightIni, true).ambientPercent == std::array<int, 3>{10, 20, 30}, "INI light section");
        std::istringstream lightHrz("/* Ambient Light Percentages (R,G,B) 0-100*/\n5,10,15,\n");
        require(ReadTrackLighting(lightHrz, false).ambientPercent == std::array<int, 3>{5, 10, 15}, "HRZ light percentages");
        require(ApplyNFS4Ambient(0x7f80a0c0, {{-10, 100, 300}}) == 0x7f00a0ff,
                "HS lighting clamps percentages and preserves alpha");
        require(ApplyNFS3Ambient(0x7f806040, {{50, 100, 150}}) == 0x7f406060,
                "NFS3 lighting scales directly above 100 percent");
        require(ApplyNFS4Ambient(0x7f806040, {{50, 100, 150}}) == 0x7f40609f,
                "HS lighting instead interpolates toward white above 100 percent");
        std::istringstream ini("[clouds]\ntype=7\n[weather]\ntype=2\nstartSlice=5\nendSlice=8\nfadeTimeOff=-43840\n[light]\ntype=8\n");
        auto weather = ReadTrackWeather(ini, true);
        require(weather.type == TrackPrecipitation::Snow && weather.startSlice == 5 && weather.endSlice == 8 &&
                weather.fadeTimeOff == -43840, "weather section and signed times");
        std::istringstream hrz("/* type */\n99,\n/* weather parameters for track! */\n/* type */\n1,\n/* stayTimeOn Ticks...*/\n3840,\n");
        weather = ReadTrackWeather(hrz, false);
        require(weather.type == TrackPrecipitation::Rain && weather.stayTimeOn == 3840, "HRZ section and comma values");
        std::istringstream noWeather("[strip]\nhrzfRadius=1500\n");
        require(ReadTrackWeather(noWeather, true).type == TrackPrecipitation::None, "absent weather is dry");
        std::istringstream clamped("[WEATHER]\nTYPE=8\nstartSlice=80\nendSlice=-2\nDENSTIY=130\nfadeTimeOff=-43840\n");
        auto const hs=ReadTrackWeather(clamped,true,10);
        require(hs.type==TrackPrecipitation::Snow && hs.startSlice==9 && hs.endSlice==0 &&
                hs.densityPercent==100 && hs.fadeTimeOff==-43840,"HS clamps and case-insensitive settings");
        std::istringstream density("[weather]\ntype=1\ndenstiy=37\n");
        require(ReadTrackWeather(density,true).densityPercent==37,"HS original misspelled density key");
        for (auto text : {"[weather]\ntype=oops\n", "[weather]\nfade=0\n"}) {
            std::istringstream invalid(text);
            bool rejected = false;
            try { (void)ReadTrackWeather(invalid, true); } catch (std::runtime_error const &) { rejected = true; }
            require(rejected, "invalid weather section rejected");
        }
        require(TrackConditionSuffix(false, false).empty() && TrackConditionSuffix(true, false) == "n" &&
                TrackConditionSuffix(false, true) == "w" && TrackConditionSuffix(true, true) == "nw", "condition filenames");
        unsigned files = 0;
        if (argc == 2) for (auto const &file : std::filesystem::recursive_directory_iterator(argv[1])) {
            if (!file.is_regular_file() || file.path().filename().string().starts_with("._")) continue;
            auto const extension = file.path().extension();
            if (extension == ".hrz" || (extension == ".ini" && file.path().filename().string().starts_with("tr"))) {
                (void)LoadTrackWeather(file.path());
                (void)LoadTrackLighting(file.path());
                ++files;
            }
        }
        std::cout << "Track weather tests passed; " << files << " installed condition files\n";
    } catch (std::exception const &e) { std::cerr << e.what() << '\n'; return 1; }
}
