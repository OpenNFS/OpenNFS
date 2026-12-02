#include "../../src/GameState/MainMenuState.h"
#include "../../src/Menu/RaceLoadingScreen.h"
#include "../../src/Menu/TrackModelPreview.h"
#include "../../src/Menu/VehiclePerformance.h"
#include "../../src/UI/UIDropdown.h"
#include "../../src/UI/UIImage.h"
#include "../../src/UI/UIManager.h"
#include "../../src/UI/UIShape.h"
#include "../GraphicsContext.h"
#include <GLFW/glfw3.h>
#include <NFS3/NFS3Loader.h>
#include <NFS4/PC/FEDATA/FedataFile.h>
#include <fstream>
#include <g3log/logworker.hpp>
#include <iostream>

namespace OpenNFS::Tools::Render {

    int CaptureMenu(int argc, char **argv) {
        try {
            if (argc != 3 && argc != 4)
                throw std::runtime_error(
                    "Usage: RenderTool menu modern|compact|classic|modern-track|classic-track|modern-dropdown|classic-dropdown output.ppm "
                    "[NFS3-car-path], or loading output.ppm [stage]");
            auto worker = g3::LogWorker::createLogWorker();
            g3::initializeLogging(worker.get());
            bool const classic = std::string(argv[1]).starts_with("classic");
            bool const settings = std::string(argv[1]).ends_with("-settings");
            bool const track = std::string(argv[1]).ends_with("-track");
            bool const play = std::string(argv[1]) == "modern-play";
            bool const race = play || std::string(argv[1]).ends_with("-race");
            bool const compact = std::string(argv[1]) == "compact";
            int const width = classic || compact ? 1280 : 1600, height = classic ? 960 : compact ? 720 : 900;
            OpenNFS::Tools::GraphicsContext graphics(width, height);
            OpenNFS::Config::get().resX = width;
            OpenNFS::Config::get().resY = height;
            {
                if (std::string(argv[1]) == "loading") {
                    OpenNFS::RaceLoadingScreen screen(NFSVersion::NFS_3, "trk000");
                    glViewport(0, 0, width, height);
                    glClearColor(0, 0, 0, 1);
                    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                    screen.Render(argc == 4 ? static_cast<unsigned>(std::stoul(argv[3])) : 0);
                    if (auto error = glGetError(); error != GL_NO_ERROR)
                        throw std::runtime_error("Loading screen draw error: " + std::to_string(error));
                } else {
                    OpenNFS::GameContext context;
                    context.classicMenu = classic;
                    auto const page = play       ? "mainMenu"
                                      : settings ? "settings"
                                      : race     ? "raceSetup"
                                      : track    ? "trackSelection"
                                                 : "vehicleSelection";
                    OpenNFS::UIManager ui(context.MenuLayoutPath(page), {});
                    if (race && !ui.GetElementWithID("physics"))
                        throw std::runtime_error("Race setup has no physics selector");
                    std::unique_ptr<OpenNFS::TrackModelPreview> model;
                    if (settings) {
                        ui.SetOptions("raceHud", {"HUD: Automatic", "HUD: NFS3", "HUD: NFS4", "HUD: Off"}, 2);
                        ui.SetOptions("hudInstruments", {"Gauges: Digital", "Gauges: Analog"}, 0);
                    } else if (race) {
                        ui.SetText("physicsNotice", "NFS3 player physics; opponents currently use Bullet.");
                        ui.SetOptions("physics", {"Physics: Bullet", "Physics: NFS3"}, 1);
                        ui.SetOptions("transmission", {"Transmission: Manual", "Transmission: Auto"}, 1);
                    } else if (track) {
                        model = std::make_unique<OpenNFS::TrackModelPreview>();
                        if (!model->Load(NFSVersion::NFS_3, "trk000"))
                            throw std::runtime_error("Track model missing");
                        auto route = std::static_pointer_cast<OpenNFS::UIImage>(ui.GetElementWithID("routePreview"));
                        route->resource = model->Render(0);
                        route->visible = true;
                        ui.SetOptions("trackName", {"Hometown", "Redrock Ridge", "Atlantica"}, 0);
                    } else {
                        LibOpenNFS::Car car(LibOpenNFS::Car::MetaData(), NFSVersion::NFS_3, "fixture");
                        car.physicsData.torqueCurve = {0,   80,  110, 150, 180, 200, 230, 250, 260, 270, 280,
                                                       285, 280, 275, 265, 250, 225, 200, 170, 140, 100};
                        if (argc == 4)
                            car = LibOpenNFS::NFS3::Loader::LoadCar(argv[3], "performance-probe-car");
                        auto const data = OpenNFS::DescribePerformance(car, true);
                        ui.SetText("carName", "Performance preview");
                        for (auto const &element : ui.m_uiElements)
                            if (element->id.starts_with("performance") || element->id.starts_with("torque"))
                                element->visible = true;
                        for (size_t i = 0; i < data.lines.size(); ++i)
                            ui.SetText("performanceRow" + std::to_string(i), data.lines[i]);
                        ui.SetText("torqueTitle", "TORQUE CURVE (relative to peak)");
                        ui.SetText("torqueAxis", data.torqueAxis);
                        std::static_pointer_cast<OpenNFS::UIShape>(ui.GetElementWithID("torqueGraph"))->samples = data.torque;
                    }
                    if (std::string(argv[1]).ends_with("-dropdown")) {
                        std::vector<std::string> names{"Ferrari F355", "Lamborghini Diablo SV", "Mercedes CLK GTR"};
                        if (std::string(argv[1]).find("nfs4") != std::string::npos) {
                            names.clear();
                            for (auto const &directory : std::filesystem::directory_iterator("assets/car/NFS_4")) {
                                LibOpenNFS::NFS4::FedataFile data;
                                if (LibOpenNFS::NFS4::FedataFile::Load((directory.path() / "fedata.eng").string(), data))
                                    names.push_back(data.menuName);
                            }
                            if (names.empty())
                                throw std::runtime_error("No NFS4 menu metadata found");
                            std::sort(names.begin(), names.end());
                        }
                        ui.SetOptions("carName", names, 0);
                        auto dropdown = std::static_pointer_cast<OpenNFS::UIDropdown>(ui.GetElementWithID("carName"));
                        dropdown->ConfigurePopup(width, height);
                        dropdown->Open();
                        // Draw every scrolling window, including accented names near the end.
                        for (size_t i = 0; i < names.size(); ++i) {
                            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                            ui.Render();
                            dropdown->MoveHighlight(1);
                        }
                        std::cout << "Rendered " << names.size() << " dropdown names\n";
                    }
                    glViewport(0, 0, width, height);
                    glEnable(GL_BLEND);
                    glEnable(GL_DEPTH_TEST);
                    glClearColor(.08f, .09f, .1f, 1);
                    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                    ui.Render();
                }
                std::vector<unsigned char> pixels(width * height * 3);
                glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
                if (auto error = glGetError(); error != GL_NO_ERROR)
                    throw std::runtime_error("UI OpenGL error: " + std::to_string(error));
                std::ofstream out(argv[2], std::ios::binary);
                out << "P6\n" << width << ' ' << height << "\n255\n";
                for (int y = height - 1; y >= 0; --y)
                    out.write(reinterpret_cast<char const *>(pixels.data() + y * width * 3), width * 3);
                if (!out)
                    throw std::runtime_error("Capture write failed");
            }

        } catch (std::exception const &error) {

            std::cerr << error.what() << '\n';
            return 1;
        }
        return 0;
    }

} // namespace OpenNFS::Tools::Render
