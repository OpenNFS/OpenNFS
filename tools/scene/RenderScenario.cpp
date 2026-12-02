#include "../../src/Camera/CarCamera.h"
#include "../../src/Loaders/CarLoader.h"
#include "../../src/Physics/BulletVehicle.h"
#include "../../src/Race/Agents/PlayerAgent.h"
#include "../../src/Race/OrbitalManager.h"
#include "../../src/Race/RacerManager.h"
#include "../../src/Renderer/Renderer.h"
#include "Scenarios.h"
#include <Shared/ParticleAssets.h>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <set>

namespace OpenNFS::Tools {
    void RenderRaceScene(SceneContext const &context, std::shared_ptr<Track> const &track) {
        auto const &options = context.options;
        auto const &window = context.window;
        auto const &logger = context.logger;
        auto const version = options.version, carVersion = options.carVersion;
        auto &config = Config::get();
        constexpr int width = SceneContext::Width, height = SceneContext::Height;
        bool const night = options.night, bulletProbe = options.Bullet(), textureProbe = options.TextureAnimation();
        bool const surfaceParticleProbe = options.SurfaceParticles(), particleProbe = options.Particles();
        LibOpenNFS::Shared::TrackConditions conditions;
        conditions.night = night;

        PhysicsManager physics(track);
        InputManager input(window);
        std::vector<std::shared_ptr<CarAgent>> racers;
        std::unique_ptr<RacerManager> gridManager;
        bool const gridProbe = !options.mode.empty() && options.mode == "grid";
        int const row = std::stoi(options.roadRow.c_str());
        if (gridProbe) {
            config.race.nRacers = 7;
            auto car = CarLoader::LoadCar(carVersion, options.carName.c_str());
            auto player = std::make_shared<PlayerAgent>(input, car, track);
            gridManager = std::make_unique<RacerManager>(player, physics, track);
            racers = gridManager->racers;
            for (size_t i = 0; i < racers.size(); ++i) {
                auto const &vehicle = *racers[i]->vehicle;
                auto const origin = vehicle.GetVehicleRigidBody()->getWorldTransform().getOrigin();
                std::cout << "Grid " << i << ": " << origin.x() << ',' << origin.y() << ',' << origin.z() << '\n';
                for (size_t j = 0; j < i; ++j) {
                    struct Contact : btCollisionWorld::ContactResultCallback {
                        bool overlap{};
                        btScalar addSingleResult(btManifoldPoint &point, btCollisionObjectWrapper const *, int, int,
                                                 btCollisionObjectWrapper const *, int, int) override {
                            overlap |= point.getDistance() < -.01f;
                            return 0;
                        }
                    } contact;
                    physics.GetDynamicsWorld()->contactPairTest(vehicle.GetVehicleRigidBody(), racers[j]->vehicle->GetVehicleRigidBody(),
                                                                contact);
                    if (contact.overlap)
                        throw std::runtime_error("Starting cars overlap");
                }
                if (auto const *simulation = vehicle.GetNFS4Simulation();
                    simulation && simulation->state.raceProgress.reverseCrossings != 1)
                    throw std::runtime_error("Grid crossing would complete a lap");
            }
            std::cout << "Eight-car starting grid has no overlapping chassis\n";
            std::vector<btVector3> initialPositions;
            for (auto const &racer : racers)
                initialPositions.push_back(racer->vehicle->GetVehicleRigidBody()->getWorldTransform().getOrigin());
            unsigned const placementTicks = version == NFSVersion::NFS_3 ? 128 : 1;
            for (unsigned tick = 0; tick < placementTicks; ++tick)
                physics.StepSimulation(1.f / 64, gridManager->GetRacerResidentTrackblocks());
            for (size_t i = 0; i < racers.size(); ++i) {
                auto offset = racers[i]->vehicle->GetVehicleRigidBody()->getWorldTransform().getOrigin() - initialPositions[i];
                offset.setY(0);
                if (offset.length() > .5f)
                    throw std::runtime_error("Starting grid jumped on simulation startup");
            }
            std::cout << "Grid placement stable through " << placementTicks << " startup ticks\n";
        }
        for (int i = 0; !gridProbe && i < 2; ++i) {
            auto car = CarLoader::LoadCar(carVersion, options.carName.c_str());
            auto racer = std::make_shared<PlayerAgent>(input, car, track);
            physics.RegisterVehicle(car);
            racer->ResetToVroad((row + int(track->Assets().virtualRoad.size()) - i * 4) % track->Assets().virtualRoad.size(), 0);
            car->vehicleState.headlightsActive = true;
            car->UpdateMeshesToTransform(car->GetVehicleRigidBody()->getWorldTransform());
            racers.push_back(racer);
        }
        if (bulletProbe) {
            auto car = racers.front()->vehicle;
            auto *vehicle = static_cast<BulletVehicle *>(car->GetVehicle());
            std::vector<uint32_t> blocks;
            for (auto const &block : track->Assets().trackBlocks)
                blocks.push_back(block.id);
            bool shifted = false;
            for (unsigned tick = 0; tick < 640; ++tick) {
                car->ApplyAccelerationForce(true, false);
                physics.StepSimulation(1.f / 64, blocks);
                shifted |= vehicle->output.gear > 2;
                if (tick % 64 == 63) {
                    std::cout << "Bullet second=" << (tick + 1) / 64
                              << " speed=" << car->GetVehicleRigidBody()->getLinearVelocity().length() << " gear=" << vehicle->output.gear
                              << " rpm=" << vehicle->output.rpm << " force=" << vehicle->output.engineForce[2] << '\n';
                }
            }
            if (!shifted)
                throw std::runtime_error("Bullet automatic failed to leave first gear in ten seconds");
            return;
        }
        VehicleParticles particles;
        if (particleProbe) {
            particles = VehicleParticles(LibOpenNFS::Shared::LoadVehicleParticles(
                std::filesystem::path(track->Assets().basePath).parent_path().parent_path(), version, night));
        }
        if (particleProbe && !surfaceParticleProbe) {
            physics.SetNFS4PostTick([&](OpenNFS::NFS4::SimulationContext const &context) {
                particles.UpdateNFS4(context.tick, *physics.GetNFS4RoadScene(), racers);
            });
            physics.SetNFS3PostTick([&] { particles.UpdateNFS3(racers); });
            std::vector<uint32_t> blocks;
            for (auto const &block : track->Assets().trackBlocks)
                blocks.push_back(block.id);
            unsigned peak = 0;
            physics.SetRaceStartTick(512);
            for (unsigned tick = 0; tick < 704; ++tick) {
                for (auto const &racer : racers)
                    racer->vehicle->ApplyAccelerationForce(true, false);
                physics.StepSimulation(1.f / 64, blocks);
                peak = std::max(peak, particles.ActiveCount());
            }
            if (!peak)
                throw std::runtime_error("Standing launch produced no tyre particles");
            std::cout << "Standing launch peak particles: " << peak << '\n';
            physics.SetNFS4PostTick({});
            physics.SetNFS3PostTick({});
        }
        BaseCamera camera(FOLLOW_CAR, input);
        auto const &body = racers.front()->vehicle->carBodyModel;
        auto const forward = body.orientation * glm::vec3(0, 0, 1);
        if (surfaceParticleProbe) {
            auto const right = body.orientation * glm::vec3(1, 0, 0);
            for (unsigned tick = 0; tick < 96; ++tick) {
                particles.Advance(tick);
                for (unsigned effect = 0; effect < 3; ++effect) {
                    WheelParticleInput wheel;
                    wheel.position = body.position + right * (float(effect) - 1.f) * 3.f + forward * 3.f;
                    wheel.position.y -= .3f;
                    wheel.velocity = forward * 20.f;
                    wheel.speed = 20;
                    wheel.right = right;
                    wheel.wheel = 2;
                    wheel.touching = true;
                    wheel.surface = effect == 0 ? 5 : (effect == 1 ? 4 : 1);
                    wheel.weather = effect == 2 ? 1 : 0;
                    particles.Emit(tick, wheel);
                }
            }
            std::cout << "Surface fixture particles: " << particles.ActiveCount() << '\n';
        }
        camera.position = body.position - forward * 6.f + glm::vec3(0, 2, 0);
        camera.viewMatrix = glm::lookAt(camera.position, body.position + forward * 10.f, glm::vec3(0, 1, 0));
        if (gridProbe) {
            camera.position = body.position - forward * 7.f + glm::vec3(0, 15, 0);
            camera.viewMatrix = glm::lookAt(camera.position, body.position + forward * 14.f, glm::vec3(0, 1, 0));
        }
        bool const grazingProbe = !options.mode.empty() && options.mode == "grazing";
        if (grazingProbe) {
            camera.position = body.position + forward * 5.f + glm::vec3(0, .25f, 0);
            camera.viewMatrix = glm::lookAt(camera.position, camera.position + forward * 50.f - glm::vec3(0, 1, 0), glm::vec3(0, 1, 0));
        }
        camera.projectionMatrix = glm::perspective(glm::radians(65.f), float(width) / height, .1f, 800.f);
        bool const cameraProbe = !options.mode.empty() && options.mode.starts_with("camera");
        if (cameraProbe) {
            CarCamera driving(input);
            driving.SetView(static_cast<DrivingView>(std::stoi(options.mode.substr(6))));
            driving.FollowCar(racers.front()->vehicle, 1.f / 60, false);
            camera.position = driving.position;
            camera.viewMatrix = driving.viewMatrix;
            camera.interiorVehicle = driving.interiorVehicle;
            auto const cockpit = racers.front()->vehicle->assetData.metadata.cockpit;
            if (cockpit) {
                unsigned transparent = 0;
                for (std::size_t i = 3; i < cockpit->rgba.size(); i += 4)
                    transparent += cockpit->rgba[i] < 128;
                std::cout << "Cockpit: " << cockpit->width << 'x' << cockpit->height << ", " << cockpit->meshes.size() << " meshes, "
                          << transparent << " transparent pixels\n";
            }
        }
        if (textureProbe) {
            bool found = false;
            auto aim = [&](auto const &objects) {
                for (auto const &object : objects) {
                    if (found || object.geometry.textureAnimations.empty())
                        continue;
                    auto const &g = object.geometry;
                    auto const vertex = g.textureAnimations.front().firstVertex;
                    glm::vec3 centre(0);
                    for (size_t i = 0; i < 6; ++i)
                        centre += g.m_vertices.at(vertex + i) / 6.f;
                    centre += g.position;
                    auto normal = glm::normalize(g.m_normals.at(vertex));
                    auto nearest = track->Assets().virtualRoad.front().position;
                    for (auto const &road : track->Assets().virtualRoad)
                        if (glm::distance(road.position, centre) < glm::distance(nearest, centre))
                            nearest = road.position;
                    float const side = glm::dot(nearest - centre, normal) >= 0 ? -1.f : 1.f;
                    camera.position = centre + normal * (8.f * side) + glm::vec3(0, 2, 0);
                    std::cout << "Texture camera target " << centre.x << "," << centre.y << "," << centre.z << " normal " << normal.x << ","
                              << normal.y << "," << normal.z << "\n";
                    camera.viewMatrix =
                        glm::lookAt(camera.position, centre, glm::abs(normal.y) > .9f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0));
                    found = true;
                }
            };
            for (auto const &block : track->Assets().trackBlocks) {
                aim(block.track);
                aim(block.objects);
            }
            aim(track->Assets().globalObjects);
            if (!found)
                throw std::runtime_error("Track contains no texture animations");
        }
        camera.UpdateFrustum();
        if (!options.mode.empty() && options.mode == "paint") {
            auto car = racers.front()->vehicle;
            CarRenderer paintRenderer;
            GlobalLight light(body.position, camera.position + glm::vec3(0, 5, 0));
            light.colour = glm::vec4(1.f);
            light.attenuation = {1, 0, 0};
            std::vector<unsigned char> red;
            for (unsigned variant = 0; variant < 2; ++variant) {
                auto paint = car->assetData.metadata.colours.at(0);
                paint.colour = variant ? glm::vec4(0, 0, 1, 1) : glm::vec4(1, 0, 0, 1);
                car->SetColour(paint);
                glClearColor(.05f, .05f, .05f, 1);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                paintRenderer.Render(car, camera, {&light}, 0, true);
                if (glGetError() != GL_NO_ERROR)
                    throw std::runtime_error("Paint shader GL failure");
                std::vector<unsigned char> pixels(width * height * 3);
                glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
                if (!variant)
                    red = pixels;
                else {
                    unsigned recoloured = 0;
                    for (size_t pixel = 0; pixel < pixels.size(); pixel += 3)
                        recoloured += red[pixel] > red[pixel + 2] + 30 && pixels[pixel + 2] > pixels[pixel] + 30;
                    if (recoloured < 3000)
                        throw std::runtime_error("Primary paint did not recolour the car body");
                    std::cout << "Primary paint changed " << recoloured << " body pixels from red to blue\n";
                }
                std::ofstream out(options.output + (variant ? "-blue.ppm" : "-red.ppm"), std::ios::binary);
                out << "P6\n" << width << ' ' << height << "\n255\n";
                for (int y = height - 1; y >= 0; --y)
                    out.write(reinterpret_cast<char const *>(pixels.data() + y * width * 3), width * 3);
            }
            return;
        }
        HermiteCamera hermite({}, input);
        OrbitalManager orbital;
        orbital.Configure(track->Assets().sky.get(), night, conditions.weather);
        orbital.Update(camera);
        auto const direction = orbital.GetActiveGlobalLight()->position;
        auto const matrices = orbital.GetActiveGlobalLight()->cascadeData.lightSpaceMatrices;
        for (int frame = 0; frame < 144; ++frame)
            orbital.Update(camera);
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
                    if (!std::isfinite(matrix[column][row]))
                        throw std::runtime_error("Invalid overhead-light shadow matrix");
        Renderer renderer(window, logger, {}, track, physics.debugDrawer);
        ParamData parameters;
        parameters.drawMinimap = !options.mode.empty();
        if (!options.mode.empty() && !cameraProbe && !gridProbe && !grazingProbe && !textureProbe && !particleProbe)
            for (int mode = 0; mode < std::stoi(options.mode.c_str()); ++mode)
                renderer.CycleMap();
        std::array<RaceFieldEntry, 8> field{{{"Wild One", 1, false, -2.50, {1, 1, .85f}},
                                             {"Gotcha", 2, false, -2.14, {.6f, .9f, 1}},
                                             {"Ram Rod", 3, false, -1.51, {.5f, .6f, .6f}},
                                             {"Lead Foot", 4, false, -1.12, {.1f, 1, .2f}},
                                             {"PLAYER", 5, true, 0., {1, 1, 1}},
                                             {"Ace", 6, false, .57, {1, 1, .8f}},
                                             {"Dead Beat", 7, false, {}, {0, .6f, 1}},
                                             {"Mulligan", 8, false, 62.34, {1, 0, 0}}}};
        AssetData assets{version, options.carName.c_str(), version, options.trackName.c_str()};
        RaceStanding standing{1, 2, 1, 2, 100, 100, {}, {}, false};
        std::vector<unsigned char> without;
        for (bool mirror : {false, true}) {
            config.display.rearViewMirror = mirror && !textureProbe;
            if (textureProbe && mirror)
                physics.UpdateTrackPresentation(.16f);
            std::vector<double> frameTimes;
            for (int frame = 0; frame < 50; ++frame) {
                glfwPollEvents();
                auto const start = std::chrono::steady_clock::now();
                Renderer::NewFrame();
                renderer.Render(0, 1.f / 60, camera, hermite, orbital.GetActiveGlobalLight(), parameters, assets, racers, {}, nullptr,
                                standing, nullptr, {}, field, particleProbe ? &particles : nullptr);
                Renderer::EndFrame();
                glFinish();
                if (auto error = glGetError(); error != GL_NO_ERROR)
                    throw std::runtime_error("Scene GL error: " + std::to_string(error));
                if (frame >= 10)
                    frameTimes.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
            }
            std::vector<unsigned char> pixels(width * height * 3);
            glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
            if (!mirror)
                without = pixels;
            else if (textureProbe) {
                size_t changes = 0;
                for (size_t i = 0; i < pixels.size(); ++i)
                    changes += pixels[i] != without[i];
                if (changes < 100)
                    throw std::runtime_error("Animated texture did not change rendered pixels");
                std::cout << "Animated texture changed " << changes << " colour channels\n";
            } else {
                auto const directory =
                    std::filesystem::path(RESOURCE_PATH) / (version == NFSVersion::NFS_4 ? "NFS_4/data/gameart" : "NFS_3/gamedata/dashhud");
                auto layout = HudLayout::Load(directory / (version == NFSVersion::NFS_4 ? "hud0.pos" : "edef.pos"),
                                              version == NFSVersion::NFS_4 ? NFSVersion::NFS_4 : NFSVersion::NFS_3);
                auto const *rectangle = layout.Find(version == NFSVersion::NFS_4 ? "RearView" : "RacerRearView");
                if (!rectangle)
                    throw std::runtime_error("Mirror rectangle missing");
                size_t changed{};
                std::set<unsigned> colours;
                for (int y = int((1 - rectangle->y - rectangle->height) * height) + 5; y < int((1 - rectangle->y) * height) - 5; ++y)
                    for (int x = int(rectangle->x * width) + 5; x < int((rectangle->x + rectangle->width) * width) - 5; ++x) {
                        size_t const offset = (y * width + x) * 3;
                        if (pixels[offset] != without[offset] || pixels[offset + 1] != without[offset + 1] ||
                            pixels[offset + 2] != without[offset + 2])
                            ++changed;
                        colours.insert((unsigned(pixels[offset]) << 16) | (unsigned(pixels[offset + 1]) << 8) | pixels[offset + 2]);
                    }
                if (changed < 200 || colours.size() < 16)
                    throw std::runtime_error("Mirror scene is empty or unchanged");
                size_t outsideChanges{};
                for (int y = 0; y < height; ++y)
                    for (int x = 0; x < width; ++x) {
                        float const topY = float(height - 1 - y);
                        if (x >= rectangle->x * width - 5 && x <= (rectangle->x + rectangle->width) * width + 5 &&
                            topY >= rectangle->y * height - 5 && topY <= (rectangle->y + rectangle->height) * height + 5)
                            continue;
                        size_t const offset = (y * width + x) * 3;
                        if (pixels[offset] != without[offset] || pixels[offset + 1] != without[offset + 1] ||
                            pixels[offset + 2] != without[offset + 2])
                            ++outsideChanges;
                    }
                if (outsideChanges)
                    throw std::runtime_error("Mirror changed the main scene outside its rectangle: " + std::to_string(outsideChanges));
                std::cout << "Mirror region: " << changed << " changed pixels, " << colours.size() << " colours\n";
            }
            std::string const filename = options.output + (mirror ? "-on.ppm" : "-off.ppm");
            std::ofstream out(filename, std::ios::binary);
            out << "P6\n" << width << ' ' << height << "\n255\n";
            for (int y = height - 1; y >= 0; --y)
                out.write(reinterpret_cast<char const *>(pixels.data() + y * width * 3), width * 3);
            if (!out)
                throw std::runtime_error("Scene capture failed");
            std::sort(frameTimes.begin(), frameTimes.end());
            std::cout << "Mirror " << (mirror ? "on" : "off") << ": median " << frameTimes[20] << " ms/frame, p95 " << frameTimes[38]
                      << " ms\n";
        }
        ValidateTrackEffects(*track, physics);
    }
} // namespace OpenNFS::Tools
