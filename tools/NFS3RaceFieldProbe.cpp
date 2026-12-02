#include "../src/Loaders/CarLoader.h"
#include "../src/Loaders/TrackLoader.h"
#include "../src/Race/Agents/PlayerAgent.h"
#include "../src/Race/RacerManager.h"
#include "../src/Physics/NFS3/NFS3Simulation.h"
#include "../src/Physics/PhysicsManager.h"
#include "../src/Renderer/Renderer.h"
#include "../src/Race/OrbitalManager.h"
#include <backends/imgui_impl_opengl3.h>
#include <implot.h>
#include <iostream>
#include <bit>

using namespace OpenNFS;
int main(int argc, char **argv) {
    try {
        if (argc < 4 || argc > 6) throw std::runtime_error("Usage: NFS3RaceFieldProbe 3 track car [32|60|64|128|144] [seconds]");
        int const frameRate = argc >= 5 ? std::stoi(argv[4]) : 64;
        if (frameRate != 32 && frameRate != 60 && frameRate != 64 && frameRate != 128 && frameRate != 144) throw std::runtime_error("Unsupported test frame rate");
        int const seconds = argc == 6 ? std::stoi(argv[5]) : 30;
        if (seconds < 1 || seconds > 3600) throw std::runtime_error("Invalid duration");
        auto logger = std::make_shared<Logger>();
        if (std::string(argv[1]) != "3") throw std::runtime_error("This probe requires NFS3");
        auto const version = NFSVersion::NFS_3;

        constexpr int width = 1280, height = 720;
        auto &config = Config::get();
        config.resX = config.windowSizeX = width; config.resY = config.windowSizeY = height;
        config.race.nRacers = 7; config.race.automaticTransmission = false;
        config.display.debugOverlay = false; config.display.raceHud = true;
        config.race.physicsModel = version == NFSVersion::NFS_3 ? PhysicsModel::NFS3_PC : PhysicsModel::NFS4_PC;
        if (!glfwInit()) throw std::runtime_error("GLFW failed");
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GLFW_TRUE);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4); glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        auto window = std::shared_ptr<GLFWwindow>(glfwCreateWindow(width, height, "NFS3 race field probe", nullptr, nullptr), glfwDestroyWindow);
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
            auto track = TrackLoader::Load(version, argv[2]);
            auto car = CarLoader::LoadCar(version, argv[3]);
            PhysicsManager physics(track);
            InputManager input(window);
            auto player = std::make_shared<PlayerAgent>(input, car, track);
            RacerManager field(player, physics, track);
            if (field.racers.size() != 8) throw std::runtime_error("Incomplete field");
            std::vector<glm::vec3> starts;
            std::vector<float> travel(8), speed(8);
            std::vector<int> highestGear(8);
            std::vector<unsigned> resets(8), previousRow(8), forwardRows(8);
            std::vector<RacerState> previousState(8, RacerState::TRACK_FOLLOWING);
            for (auto const &racer : field.racers) {
                if (!racer->vehicle->GetNFS3Simulation()) throw std::runtime_error("Racer uses different physics");
                if (racer != player && racer->vehicle->vehicleState.requestedGear != Gear::GEAR_1)
                    throw std::runtime_error("Opponent did not start in drive");
                starts.push_back(racer->vehicle->carBodyModel.position);
            }
            if (car->vehicleState.requestedGear != Gear::NEUTRAL) throw std::runtime_error("Player manual choice lost");
            std::uint64_t trace = 14695981039346656037ull;
            auto hash = [&](std::uint32_t value) { trace = (trace ^ value) * 1099511628211ull; };
            unsigned ticks = 0;
            physics.SetNFS3PostTick([&] {
                ++ticks;
                for (unsigned index = 0; index < field.racers.size(); ++index) {
                    auto const &racer = field.racers[index];
                    auto const &simulation = *racer->vehicle->GetNFS3Simulation();
                    for (float value : {simulation.Position().x, simulation.Position().y, simulation.Position().z,
                         simulation.State().motion.velocity.x, simulation.State().motion.velocity.y, simulation.State().motion.velocity.z})
                        hash(std::bit_cast<std::uint32_t>(value));
                    hash(simulation.State().powertrain.rpm);
                    hash(simulation.State().powertrain.gear);
                    hash(simulation.State().inputs.steering);
                    if (index) {
                        auto const state = static_cast<RacerAgent const &>(*racer).State();
                        if (state == RacerState::RESETTING && previousState[index] != state) ++resets[index];
                        previousState[index] = state;
                        unsigned const row = simulation.Contact().row;
                        unsigned const count = static_cast<unsigned>(track->Assets().virtualRoad.size());
                        unsigned const delta = (row + count - previousRow[index]) % count;
                        if (ticks > 1 && delta < count / 2) forwardRows[index] += delta;
                        previousRow[index] = row;
                    }
                }
            });
            for (int frame = 0; frame < frameRate * seconds; ++frame) {
                physics.RestoreSimulationMeshes();
                field.Simulate();
                physics.StepSimulation(1.f / frameRate, field.GetRacerResidentTrackblocks());
                for (unsigned i = 1; i < field.racers.size(); ++i) {
                    auto const &vehicle = *field.racers[i]->vehicle;
                    float const distance = glm::length(vehicle.carBodyModel.position - starts[i]);
                    if (!std::isfinite(distance) || !std::isfinite(vehicle.GetSpeedKmHour())) throw std::runtime_error("Invalid field state");
                    travel[i] = std::max(travel[i], distance);
                    speed[i] = std::max(speed[i], vehicle.GetSpeedKmHour());
                    highestGear[i] = std::max(highestGear[i], vehicle.GetNFS3Simulation()->State().powertrain.gear);
                }
                physics.InterpolateVehicleMeshes();
            }
            for (unsigned i = 1; i < field.racers.size(); ++i) {
                std::cout << "Opponent " << i << ": displacement " << travel[i] << ", peak km/h " << speed[i] << ", forward rows " << forwardRows[i] << ", resets " << resets[i] << '\n';
                if (travel[i] < 10 || speed[i] < 20) throw std::runtime_error("Opponent failed to drive");
            }
            physics.SetNFS3PostTick({});
            if (ticks != 64 * seconds) throw std::runtime_error("Unexpected simulation tick count");
            std::cout << "Field trace " << trace << " ticks " << ticks << '\n';
            if (std::none_of(highestGear.begin() + 1, highestGear.end(), [](int gear) { return gear > static_cast<int>(Gear::GEAR_1); }))
                throw std::runtime_error("No opponent shifted automatically");
        }
        ImGui_ImplOpenGL3_Shutdown(); ImGui_ImplGlfw_Shutdown(); ImPlot::DestroyContext(); ImGui::DestroyContext();
        return 0;
    } catch (std::exception const &error) { std::cerr << error.what() << '\n'; return 1; }
}
