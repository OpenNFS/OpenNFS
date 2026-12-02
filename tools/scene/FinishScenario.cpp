#include "../../src/GameState/MainMenuState.h"
#include "../../src/Loaders/CarLoader.h"
#include "../../src/Race/RaceSession.h"
#include "../../src/Renderer/Renderer.h"
#include "Scenarios.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <set>

namespace OpenNFS::Tools {
    void ValidateRaceFinish(std::shared_ptr<GLFWwindow> const &window, std::shared_ptr<Logger> const &logger,
                            std::shared_ptr<OpenNFS::Track> const &track, NFSVersion carVersion, char const *carName,
                            std::string const &output) {
        Config::get().race.nRacers = 3;
        Config::get().race.automaticTransmission = true;
        auto car = CarLoader::LoadCar(carVersion, carName);
        if (track->Assets().finishCameraAnimation.size() < 2)
            throw std::runtime_error("Track has no ending CAN for the finish probe");
        AssetData assets{carVersion, carName, track->Assets().nfsVersion, track->Assets().tag};
        std::optional<RaceResults> results;
        auto capture = [&](std::string const &suffix) {
            std::vector<unsigned char> pixels(1280 * 720 * 3);
            glReadPixels(0, 0, 1280, 720, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
            std::ofstream image(output + suffix + ".ppm", std::ios::binary);
            image << "P6\n1280 720\n255\n";
            for (int row = 719; row >= 0; --row)
                image.write(reinterpret_cast<char const *>(pixels.data() + row * 1280 * 3), 1280 * 3);
        };
        {
            RaceSession session(window, logger, {}, track, car, assets);
            auto frame = [&](float seconds) {
                glfwPollEvents();
                Renderer::NewFrame();
                session.Update(seconds);
                Renderer::EndFrame();
                if (glGetError() != GL_NO_ERROR)
                    throw std::runtime_error("Finish sequence GL error");
            };
            for (unsigned tick = 0; tick < 9 * 64; ++tick)
                frame(1.f / 64);
            auto const &road = track->Assets().virtualRoad;
            unsigned visited = 0;
            for (; visited < road.size() * 3 && car->vehicleState.brakePedal < .5f; ++visited) {
                unsigned const row = visited % road.size();
                auto const &point = road[row];
                auto const orientation =
                    glm::conjugate(glm::toQuat(glm::lookAt(point.position, point.position - point.forward, point.normal)));
                auto *hs = car->GetNFS4Simulation();
                auto const progress = hs ? hs->state.raceProgress : OpenNFS::NFS4::RaceProgress{};
                // Script a connected circuit traversal. HS placement resets road
                // contact; preserve and advance its progress explicitly for this probe.
                car->SetPositionOnRoad(point.position + point.respawn - point.normal * .1f, orientation);
                if (hs) {
                    hs->state.raceProgress = progress;
                    OpenNFS::NFS4::UpdateLapCrossing(hs->state.raceProgress, row, road.size(), false);
                    OpenNFS::NFS4::UpdateRaceProgress(hs->state.raceProgress, row, road.size(), false);
                }
                frame(.125f);
            }
            if (car->vehicleState.brakePedal < .5f || visited < road.size())
                throw std::runtime_error("Race did not finish on the final lap");
            capture("-finish");
            session.SetPaused(true);
            frame(10.f);
            if (session.IsFinished())
                throw std::runtime_error("Paused ending CAN advanced");
            session.SetPaused(false);
            double endingSeconds = 0;
            for (unsigned tick = 0; tick < 20 * 64 && !session.IsFinished(); ++tick) {
                car->vehicleState.throttlePedal = 1.f;
                frame(1.f / 64);
                endingSeconds += 1. / 64;
                if (tick == 120)
                    capture("-finish-middle");
                if (car->vehicleState.throttlePedal != 0.f || car->vehicleState.brakePedal != 1.f)
                    throw std::runtime_error("Finish brake override was lost");
                if (tick > 64 && car->vehicleState.requestedGear == Gear::REVERSE)
                    throw std::runtime_error("Finish brakes engaged automatic reverse");
            }
            double const expectedDuration = (track->Assets().finishCameraAnimation.size() - 1) *
                                            OpenNFS::NFS3::CanFrameTicks(track->Assets().finishCameraAnimationTicksPerFrame) / 64.;
            if (std::abs(endingSeconds - expectedDuration) > 1. / 64)
                throw std::runtime_error("Ending CAN did not play for its authored duration");
            results = session.Results();
            if (!results || results->racers.size() != 4 || results->racers.front().lapTicks.size() != 2)
                throw std::runtime_error("Missing post-race timing snapshot");
            std::cout << "Final crossing, brake override, CAN completion and results snapshot passed\n";
        }
        for (bool classic : {false, true}) {
            GameContext context{.window = window, .logger = logger, .loadedAssets = assets};
            context.menuPage = "raceResults";
            context.classicMenu = classic;
            context.raceResults = results;
            MainMenuState menu(context);
            menu.OnEnter();
            Renderer::NewFrame();
            menu.OnUpdate(0);
            Renderer::EndFrame();
            capture(classic ? "-results-classic" : "-results");
            menu.OnExit();
        }
    }
} // namespace OpenNFS::Tools
