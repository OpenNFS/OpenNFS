#include "../../src/Loaders/CarLoader.h"
#include "../../src/Physics/NFS3/NFS3Simulation.h"
#include "../../src/Race/RaceSession.h"
#include "../../src/Renderer/Renderer.h"
#include "Scenarios.h"
#include <algorithm>
#include <backends/imgui_impl_opengl3.h>
#include <chrono>
#include <fstream>
#include <iostream>
#include <set>
#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#endif

namespace OpenNFS::Tools {
    bool RunSessionScenario(SceneContext const &context, std::shared_ptr<Track> const &track) {
        auto const &options = context.options;
        auto const &window = context.window;
        auto const &logger = context.logger;
        auto const version = options.version, carVersion = options.carVersion;
        auto &config = Config::get();
        constexpr int width = SceneContext::Width, height = SceneContext::Height;

        bool const drivingProbe = !options.mode.empty() && options.mode == "sustained-driving";
        if (!options.mode.empty() && (options.mode == "sustained-session" || drivingProbe)) {
#ifndef _WIN32
            if (drivingProbe)
                throw std::runtime_error("Scripted key input requires Windows");
#endif
            config.race.nRacers = 7;
            config.race.automaticTransmission = true;
            auto car = CarLoader::LoadCar(carVersion, options.carName.c_str());
            AssetData assets{carVersion, options.carName.c_str(), version, options.trackName.c_str()};
            RaceSession session(window, logger, {}, track, car, assets);
            constexpr unsigned framesPerSecond = 240, duration = 60;
            std::vector<double> samples;
            for (unsigned frame = 0; frame < framesPerSecond * duration; ++frame) {
#ifdef _WIN32
                // Feed only this probe window; never send input to the user's game.
                if (drivingProbe)
                    PostMessage(glfwGetWin32Window(window.get()), WM_KEYDOWN, 'W', 0);
#endif
                glfwPollEvents();
                auto const start = std::chrono::steady_clock::now();
                Renderer::NewFrame();
                session.Update(1.f / framesPerSecond);
                Renderer::EndFrame();
                glFinish();
                if (glGetError() != GL_NO_ERROR)
                    throw std::runtime_error("Sustained race GL error");
                samples.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
                if ((frame + 1) % (framesPerSecond * 5) == 0) {
                    std::sort(samples.begin(), samples.end());
                    std::cout << "Race second=" << (frame + 1) / framesPerSecond << " medianMs=" << samples[samples.size() / 2]
                              << " p95Ms=" << samples[samples.size() * 95 / 100] << " particles=" << session.ActiveParticleCount()
                              << " playerKmh=" << car->GetSpeedKmHour() << std::endl;
                    samples.clear();
                }
            }
            return true;
        }
        if (!options.mode.empty() && options.mode == "start-session") {
            config.race.nRacers = 7;
            config.race.automaticTransmission = true;
            auto car = CarLoader::LoadCar(carVersion, options.carName.c_str());
            AssetData assets{version, options.carName.c_str(), version, options.trackName.c_str()};
            RaceSession session(window, logger, {}, track, car, assets);
            auto const initial = car->GetVehicleRigidBody()->getWorldTransform().getOrigin();
            auto frame = [&] {
                glfwPollEvents();
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                ImGui_ImplOpenGL3_NewFrame();
                ImGui_ImplGlfw_NewFrame();
                ImGui::NewFrame();
                session.Update(1.f / 64);
                Renderer::EndFrame();
                glFinish();
                if (glGetError() != GL_NO_ERROR)
                    throw std::runtime_error("Start scene GL error");
            };
            unsigned maximumParticles = 0;
            for (int tick = 1; tick <= 640; ++tick) {
                frame();
                maximumParticles = std::max(maximumParticles, session.ActiveParticleCount());
                auto const position = car->GetVehicleRigidBody()->getWorldTransform().getOrigin();
                if (tick < 512 && (position - initial).length() > .1f)
                    throw std::runtime_error("Player moved away from grid before green");
                if (tick == 128 || tick == 600) {
                    session.SetPaused(true);
                    auto const particleCount = session.ActiveParticleCount();
                    for (int paused = 0; paused < 16; ++paused)
                        frame();
                    if (car->GetVehicleRigidBody()->getWorldTransform().getOrigin() != position)
                        throw std::runtime_error("Pre-start simulation advanced while paused");
                    if (session.ActiveParticleCount() != particleCount)
                        throw std::runtime_error("Particles advanced while paused");
                    session.SetPaused(false);
                }
                if (tick == 64 || tick == 256 || tick == 320 || tick == 384 || tick == 448 || tick == 512 || tick == 544 || tick == 600) {
                    std::vector<unsigned char> pixels(width * height * 3);
                    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
                    std::ofstream output(options.output + "-" + std::to_string(tick) + ".ppm", std::ios::binary);
                    output << "P6\n" << width << ' ' << height << "\n255\n";
                    for (int y = height - 1; y >= 0; --y)
                        output.write(reinterpret_cast<char *>(pixels.data() + y * width * 3), width * 3);
                }
            }
            std::cout << "Production race start: CAN, pause, stationary grid, lights and GO completed\n";
            std::cout << "Maximum live vehicle particles: " << maximumParticles << '\n';
            return true;
        }
        if (!options.mode.empty() && options.mode == "pause-session") {
            auto car = CarLoader::LoadCar(carVersion, options.carName.c_str());
            AssetData assets{version, options.carName.c_str(), version, options.trackName.c_str()};
            RaceSession session(window, logger, {}, track, car, assets);
            auto frame = [&](float mouseX = -1.f, float mouseY = -1.f, bool pressed = false) {
                glfwPollEvents();
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                ImGui_ImplOpenGL3_NewFrame();
                ImGui_ImplGlfw_NewFrame();
                if (mouseX >= 0) {
                    ImGui::GetIO().AddFocusEvent(true);
                    ImGui::GetIO().AddMousePosEvent(mouseX, mouseY);
                    ImGui::GetIO().AddMouseButtonEvent(0, pressed);
                }
                ImGui::NewFrame();
                session.Update(1.f / 60);
                Renderer::EndFrame();
                glFinish();
                if (glGetError() != GL_NO_ERROR)
                    throw std::runtime_error("Pause scene GL error");
            };
            frame();
            auto simulation = car->GetNFS3Simulation();
            if (!simulation)
                throw std::runtime_error("Pause probe expects NFS3 physics");
            auto const ticks = simulation->TickCount();
            auto const position = car->GetVehicleRigidBody()->getWorldTransform().getOrigin();
            session.SetPaused(true);
            for (int i = 0; i < 60; ++i)
                frame();
            if (simulation->TickCount() != ticks || car->GetVehicleRigidBody()->getWorldTransform().getOrigin() != position)
                throw std::runtime_error("Simulation advanced while paused");
            std::vector<unsigned char> pixels(width * height * 3);
            glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
            std::ofstream output(options.output + "-pause.ppm", std::ios::binary);
            output << "P6\n" << width << ' ' << height << "\n255\n";
            for (int y = height - 1; y >= 0; --y)
                output.write(reinterpret_cast<char const *>(pixels.data() + y * width * 3), width * 3);
            session.SetPaused(false);
            for (int i = 0; i < 10; ++i)
                frame();
            if (simulation->TickCount() <= ticks)
                throw std::runtime_error("Simulation did not resume");
            auto click = [&](float x, float y) {
                // Authored 640x480 pause canvas centred in the 1280x720 probe.
                x = (width - 640.f * height / 480.f) * .5f + x * height / 480.f;
                y *= height / 480.f;
                frame(x, y, false);
                frame(x, y, true);
                frame(x, y, false);
            };
            session.SetPaused(true);
            frame();
            click(320, 150); // Audio page, then Done.
            click(320, 450);
            click(82, 450);
            if (session.IsPaused())
                throw std::runtime_error("Continue button did not resume");
            session.SetPaused(true);
            frame();
            click(320, 450);
            click(230, 410);
            if (!session.AssetChanged())
                throw std::runtime_error("Restart did not request a fresh race");
            session.SetPaused(true);
            frame();
            click(558, 450);
            click(230, 410);
            if (!session.IsFinished())
                throw std::runtime_error("Quit did not request main menu");
            std::cout << "Pause: 60 frozen frames; physics resumed; Audio/Done/Continue/Restart/Quit clicks passed\n";
            return true;
        }

        return false;
    }
} // namespace OpenNFS::Tools
