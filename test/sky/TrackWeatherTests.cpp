#include <Shared/HRZ/TrackWeather.h>
#include <iostream>

int main(int argc, char **argv) {
    using namespace LibOpenNFS::Shared;
    try {
        auto require = [](bool v, char const *m) { if (!v) throw std::runtime_error(m); };
        std::istringstream ini("[clouds]\ntype=7\n[weather]\ntype=2\nstartSlice=5\nendSlice=8\nfadeTimeOff=-43840\n[light]\ntype=8\n");
        auto weather = ReadTrackWeather(ini, true);
        require(weather.type == TrackPrecipitation::Snow && weather.startSlice == 5 && weather.endSlice == 8 &&
                weather.fadeTimeOff == -43840, "weather section and signed times");
        std::istringstream hrz("/* type */\n99,\n/* weather parameters for track! */\n/* type */\n1,\n/* stayTimeOn Ticks...*/\n3840,\n");
        weather = ReadTrackWeather(hrz, false);
        require(weather.type == TrackPrecipitation::Rain && weather.stayTimeOn == 3840, "HRZ section and comma values");
        std::istringstream noWeather("[strip]\nhrzfRadius=1500\n");
        require(ReadTrackWeather(noWeather, true).type == TrackPrecipitation::None, "absent weather is dry");
        for (auto text : {"[weather]\ntype=3\n", "[weather]\ntype=oops\n", "[weather]\nfade=0\n"}) {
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
                ++files;
            }
        }
        std::cout << "Track weather tests passed; " << files << " installed condition files\n";
    } catch (std::exception const &e) { std::cerr << e.what() << '\n'; return 1; }
}
