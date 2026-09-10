#include "../src/Loaders/CarLoader.h"
#include "../src/Loaders/TrackLoader.h"
#include "../src/Race/Agents/PlayerAgent.h"
#include "../src/Physics/PhysicsManager.h"
#include "../src/Renderer/Renderer.h"
#include "../src/Race/OrbitalManager.h"
#include <backends/imgui_impl_opengl3.h>
#include <implot.h>
#include <chrono>
#include <fstream>
#include <iostream>
#include <set>

using namespace OpenNFS;
int main(int argc, char **argv) {
    try {
        if (argc != 7) throw std::runtime_error("Usage: RaceSceneProbe 3|4 track car road-row day|night output-prefix");
        auto logger = std::make_shared<Logger>();
        auto const version = std::string(argv[1]) == "4" ? NFSVersion::NFS_4 : NFSVersion::NFS_3;
        bool const night = std::string(argv[5]) == "night";
        constexpr int width = 1280, height = 720;
        auto &config = Config::get();
        config.resX = config.windowSizeX = width; config.resY = config.windowSizeY = height;
        config.debugOverlay = false; config.raceHud = true;
        config.nfs3Physics = version == NFSVersion::NFS_3; config.hsPhysics = version == NFSVersion::NFS_4;
        if (!glfwInit()) throw std::runtime_error("GLFW failed");
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GLFW_TRUE);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4); glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        auto window = std::shared_ptr<GLFWwindow>(glfwCreateWindow(width, height, "Race scene probe", nullptr, nullptr), glfwDestroyWindow);
        if (!window) throw std::runtime_error("Hidden GL context failed");
        glfwMakeContextCurrent(window.get()); glewExperimental = GL_TRUE;
        if (glewInit() != GLEW_OK) throw std::runtime_error("GLEW failed");
        while (glGetError() != GL_NO_ERROR) {}
        glEnable(GL_DEBUG_OUTPUT); glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        glDebugMessageCallback([](GLenum, GLenum type, GLuint, GLenum, GLsizei, GLchar const *message, void const *) {
            if (type == GL_DEBUG_TYPE_ERROR) std::cerr << "GL driver: " << message << '\n';
        }, nullptr);
        glEnable(GL_DEPTH_TEST); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glViewport(0, 0, width, height);
        ImGui::CreateContext(); ImPlot::CreateContext(); ImGui::GetIO().IniFilename = nullptr;
        ImGui_ImplGlfw_InitForOpenGL(window.get(), true); ImGui_ImplOpenGL3_Init("#version 330 core");
        {
            LibOpenNFS::Shared::TrackConditions conditions;
            conditions.night = night;
            auto track = TrackLoader::Load(version, argv[2], conditions);
            PhysicsManager physics(track);
            InputManager input(window);
            std::vector<std::shared_ptr<CarAgent>> racers;
            int const row = std::stoi(argv[4]);
            for (int i = 0; i < 2; ++i) {
                auto car = CarLoader::LoadCar(version, argv[3]);
                auto racer = std::make_shared<PlayerAgent>(input, car, track);
                physics.RegisterVehicle(car);
                racer->ResetToVroad((row + int(track->virtualRoad.size()) - i * 4) % track->virtualRoad.size(), 0);
                car->vehicleState.headlightsActive = true;
                car->UpdateMeshesToTransform(car->GetVehicleRigidBody()->getWorldTransform());
                racers.push_back(racer);
            }
            BaseCamera camera(FOLLOW_CAR, input);
            auto const &body = racers.front()->vehicle->carBodyModel;
            auto const forward = body.orientation * glm::vec3(0,0,1);
            camera.position = body.position - forward * 6.f + glm::vec3(0,2,0);
            camera.viewMatrix = glm::lookAt(camera.position, body.position + forward * 10.f, glm::vec3(0,1,0));
            camera.projectionMatrix = glm::perspective(glm::radians(65.f), float(width) / height, .1f, 800.f);
            camera.UpdateFrustum();
            HermiteCamera hermite({}, input);
            OrbitalManager orbital;
            orbital.Configure(track->sky.get(), night, conditions.weather);
            orbital.Update(camera);
            auto const direction = orbital.GetActiveGlobalLight()->position;
            auto const matrices = orbital.GetActiveGlobalLight()->cascadeData.lightSpaceMatrices;
            for (int frame = 0; frame < 144; ++frame) orbital.Update(camera);
            if (orbital.GetActiveGlobalLight()->position != direction ||
                orbital.GetActiveGlobalLight()->cascadeData.lightSpaceMatrices != matrices)
                throw std::runtime_error("Lighting drifted while the camera was stationary");
            if (night && glm::length(glm::vec3(orbital.GetActiveGlobalLight()->colour)) != 0)
                throw std::runtime_error("Daylight remained active at night");
            GlobalLight zenith(glm::vec3(0), glm::vec3(0, 200, 0));
            zenith.UpdateCascades(camera);
            for (auto const &matrix : zenith.cascadeData.lightSpaceMatrices)
                for (int column = 0; column < 4; ++column)
                    for (int row = 0; row < 4; ++row)
                        if (!std::isfinite(matrix[column][row])) throw std::runtime_error("Invalid overhead-light shadow matrix");
            Renderer renderer(window, logger, {}, track, physics.debugDrawer);
            ParamData parameters;
            parameters.drawMinimap = false;
            AssetData assets{version, argv[3], version, argv[2]};
            RaceStanding standing{1,2,1,2,100,100,{}, {},false};
            std::vector<unsigned char> without;
            for (bool mirror : {false, true}) {
                config.rearViewMirror = mirror;
                std::vector<double> frameTimes;
                for (int frame = 0; frame < 50; ++frame) {
                    glfwPollEvents();
                    auto const start = std::chrono::steady_clock::now();
                    Renderer::NewFrame();
                    renderer.Render(0, 1.f/60, camera, hermite, orbital.GetActiveGlobalLight(), parameters, assets, racers, {}, nullptr, standing);
                    Renderer::EndFrame();
                    glFinish();
                    if (auto error = glGetError(); error != GL_NO_ERROR) throw std::runtime_error("Scene GL error: " + std::to_string(error));
                    if (frame >= 10) frameTimes.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
                }
                std::vector<unsigned char> pixels(width * height * 3);
                glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
                if (!mirror) without = pixels;
                else {
                    auto const directory = std::filesystem::path(RESOURCE_PATH) / (version == NFSVersion::NFS_4 ? "NFS_4/data/gameart" : "NFS_3/gamedata/dashhud");
                    auto layout = HudLayout::Load(directory / (version == NFSVersion::NFS_4 ? "hud0.pos" : "edef.pos"),
                                                 version);
                    auto const *rectangle = layout.Find(version == NFSVersion::NFS_4 ? "RearView" : "RacerRearView");
                    if (!rectangle) throw std::runtime_error("Mirror rectangle missing");
                    size_t changed{}; std::set<unsigned> colours;
                    for (int y = int((1 - rectangle->y - rectangle->height) * height) + 5; y < int((1 - rectangle->y) * height) - 5; ++y)
                        for (int x = int(rectangle->x * width) + 5; x < int((rectangle->x + rectangle->width) * width) - 5; ++x) {
                            size_t const offset = (y * width + x) * 3;
                            if (pixels[offset] != without[offset] || pixels[offset+1] != without[offset+1] || pixels[offset+2] != without[offset+2]) ++changed;
                            colours.insert((unsigned(pixels[offset]) << 16) | (unsigned(pixels[offset+1]) << 8) | pixels[offset+2]);
                        }
                    if (changed < 200 || colours.size() < 16) throw std::runtime_error("Mirror scene is empty or unchanged");
                    size_t outsideChanges{};
                    for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
                        float const topY = float(height - 1 - y);
                        if (x >= rectangle->x * width - 5 && x <= (rectangle->x + rectangle->width) * width + 5 &&
                            topY >= rectangle->y * height - 5 && topY <= (rectangle->y + rectangle->height) * height + 5) continue;
                        size_t const offset = (y * width + x) * 3;
                        if (pixels[offset] != without[offset] || pixels[offset+1] != without[offset+1] || pixels[offset+2] != without[offset+2]) ++outsideChanges;
                    }
                    if (outsideChanges) throw std::runtime_error("Mirror changed the main scene outside its rectangle: " + std::to_string(outsideChanges));
                    std::cout << "Mirror region: " << changed << " changed pixels, " << colours.size() << " colours\n";
                }
                std::string const filename = std::string(argv[6]) + (mirror ? "-on.ppm" : "-off.ppm");
                std::ofstream out(filename, std::ios::binary);
                out << "P6\n" << width << ' ' << height << "\n255\n";
                for (int y = height - 1; y >= 0; --y) out.write(reinterpret_cast<char const *>(pixels.data() + y * width * 3), width * 3);
                if (!out) throw std::runtime_error("Scene capture failed");
                std::sort(frameTimes.begin(), frameTimes.end());
                std::cout << "Mirror " << (mirror ? "on" : "off") << ": median " << frameTimes[20]
                          << " ms/frame, p95 " << frameTimes[38] << " ms\n";
            }
        }
        ImGui_ImplOpenGL3_Shutdown(); ImGui_ImplGlfw_Shutdown(); ImPlot::DestroyContext(); ImGui::DestroyContext();
        window.reset(); glfwTerminate();
    } catch (std::exception const &error) { std::cerr << error.what() << '\n'; return 1; }
}
