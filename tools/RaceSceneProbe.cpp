#include "../src/Loaders/CarLoader.h"
#include "../src/Loaders/TrackLoader.h"
#include "../src/Physics/CollisionMasks.h"
#include "../src/Physics/PhysicsManager.h"
#include "../src/Physics/BulletVehicle.h"
#include "../src/Race/Agents/PlayerAgent.h"
#include "../src/Race/Agents/RacerAgent.h"
#include "../src/Camera/CarCamera.h"
#include "../src/Race/OrbitalManager.h"
#include "../src/Race/RaceSession.h"
#include "../src/Physics/NFS3/NFS3Simulation.h"
#include "../src/Renderer/Renderer.h"
#include "../src/Menu/MenuCatalog.h"
#include "../src/Menu/TrackPreviewCache.h"
#include "../src/GameState/TrackSelectionState.h"
#include "../src/Race/VehicleSelection.h"
#include "../src/GameState/MainMenuState.h"
#include <Shared/ParticleAssets.h>
#include <Shared/FSH/FshArchive.h>
#include <backends/imgui_impl_opengl3.h>
#include <chrono>
#include <fstream>
#include <implot.h>
#include <iostream>
#include <set>
#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#endif

using namespace OpenNFS;
static void ValidateRaceFinish(std::shared_ptr<GLFWwindow> const &window, std::shared_ptr<Logger> const &logger,
                               std::shared_ptr<OpenNFS::Track> const &track, NFSVersion carVersion,
                               char const *carName, std::string const &output) {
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
            Renderer::NewFrame(); session.Update(seconds); Renderer::EndFrame();
            if (glGetError() != GL_NO_ERROR) throw std::runtime_error("Finish sequence GL error");
        };
        for (unsigned tick = 0; tick < 9 * 64; ++tick) frame(1.f / 64);
        auto const &road = track->Assets().virtualRoad;
        unsigned visited = 0;
        for (; visited < road.size() * 3 && car->vehicleState.brakePedal < .5f; ++visited) {
            unsigned const row = visited % road.size();
            auto const &point = road[row];
            auto const orientation = glm::conjugate(glm::toQuat(glm::lookAt(point.position,
                point.position - point.forward, point.normal)));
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
        if (session.IsFinished()) throw std::runtime_error("Paused ending CAN advanced");
        session.SetPaused(false);
        double endingSeconds = 0;
        for (unsigned tick = 0; tick < 20 * 64 && !session.IsFinished(); ++tick) {
            car->vehicleState.throttlePedal = 1.f;
            frame(1.f / 64);
            endingSeconds += 1. / 64;
            if (tick == 120) capture("-finish-middle");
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
        context.menuPage = "raceResults"; context.classicMenu = classic; context.raceResults = results;
        MainMenuState menu(context);
        menu.OnEnter();
        Renderer::NewFrame(); menu.OnUpdate(0); Renderer::EndFrame();
        capture(classic ? "-results-classic" : "-results");
        menu.OnExit();
    }
}

static void ValidateSkidCache(std::filesystem::path const &textureArchive, bool groundMarks) {
    using namespace OpenNFS::NFS4::SkidMarks;
    SkidMarkRenderer renderer;
    renderer.LoadOriginalTextures(textureArchive, groundMarks);
    std::vector<BlockMarks> blocks(2);
    struct Random { unsigned Next() { return 0; } } random;
    Quad mark{{{-.5f, 0, -.5f}, {.5f, 0, -.5f}}, {{-.5f, 0, .5f}, {.5f, 0, .5f}}, 143, 143, 1};
    auto projection = glm::ortho(-2.f, 2.f, -2.f, 2.f, .1f, 20.f);
    auto capture = [&](float x) {
        glClearColor(.7f, .7f, .7f, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        auto view = glm::lookAt(glm::vec3(x, 5, 0), glm::vec3(x, 0, 0), glm::vec3(0, 0, -1));
        renderer.RenderOriginal(projection, view, blocks);
        std::vector<unsigned char> pixels(1280 * 720 * 3);
        glReadPixels(0, 0, 1280, 720, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
        if (glGetError() != GL_NO_ERROR) throw std::runtime_error("Skid cache GL error");
        return pixels;
    };
    auto const blank = capture(0);
    for (unsigned i = 0; i < MarksPerBlock; ++i) blocks[0].Add(mark, {}, random);
    auto const initial = capture(0);
    if (initial == blank || capture(0) != initial) throw std::runtime_error("Skid cache lost unchanged geometry");
    // Move the whole full ring without changing count or next. Its bounds and
    // GPU contents must refresh, including for a second camera in the same frame.
    mark.start.left.x += 10; mark.start.right.x += 10;
    mark.end.left.x += 10; mark.end.right.x += 10;
    for (unsigned i = 0; i < MarksPerBlock; ++i) blocks[0].Add(mark, {}, random);
    if (capture(0) != blank || capture(-10) != initial)
        throw std::runtime_error("Skid cache failed ring replacement or camera culling");
    blocks.clear();
    if (capture(0) != blank) throw std::runtime_error("Skid cache survived clear");
    blocks.resize(2);
    for (unsigned i = 0; i < MarksPerBlock; ++i) blocks[1].Add(mark, {}, random);
    if (capture(-10) != initial) throw std::runtime_error("Skid cache failed reuse after clear");
    std::cout << "Skid cache: stable pixels, full-ring replacement, two views and clear/reuse passed\n";
}

static void ValidateFallbackAI(std::shared_ptr<OpenNFS::Track> const &track, NFSVersion carVersion, char const *carName) {
    Config::get().race.automaticTransmission = true;
    Config::get().race.physicsModel = PhysicsModel::BULLET;
    auto car = CarLoader::LoadCar(carVersion, carName);
    auto racer = std::make_shared<RacerAgent>(RacerData{"Probe", carName}, car, track, 1);
    PhysicsManager physics(track);
    physics.RegisterVehicle(racer->vehicle);
    racer->ResetToVroad(0, 0);
    unsigned resets = 0, reverses = 0;
    int progress = 0;
    unsigned previousRow = 0;
    float maximumSpeed = 0;
    for (unsigned tick = 0; tick < 64 * 600; ++tick) {
        auto const before = racer->State();
        racer->Simulate(1.f / 64);
        resets += before != RacerState::RESETTING && racer->State() == RacerState::RESETTING;
        reverses += before != RacerState::STUCK_REVERSING && racer->State() == RacerState::STUCK_REVERSING;
        int delta = int(racer->RoadRow()) - int(previousRow), count = int(track->Assets().virtualRoad.size());
        if (delta > count / 2)
            delta -= count;
        if (delta < -count / 2)
            delta += count;
        progress += delta;
        previousRow = racer->RoadRow();
        physics.StepSimulation(1.f / 64, {racer->m_nearestTrackblockID});
        maximumSpeed = std::max(maximumSpeed, racer->vehicle->GetSpeedKmHour());
        if (tick % 640 == 639)
            std::cout << "AI second=" << (tick + 1) / 64 << " row=" << previousRow << " progress=" << progress
                      << " speed=" << racer->vehicle->GetSpeedKmHour() << " resets=" << resets << " reverses=" << reverses
                      << '\n';
    }
    std::cout << "Fallback AI: progress=" << progress << "/" << track->Assets().virtualRoad.size() << " maximumSpeed=" << maximumSpeed
              << '\n';
    if (progress < int(track->Assets().virtualRoad.size()) || resets > 6)
        throw std::runtime_error("Fallback AI failed sustained driving");
}
static void ValidateAIProgress(std::shared_ptr<OpenNFS::Track> const &track, char const *carName) {
    Config::get().race.automaticTransmission = true;
    auto car = CarLoader::LoadCar(NFSVersion::NFS_3, carName);
    auto racer = std::make_shared<RacerAgent>(RacerData{"Probe", carName}, car, track, 1);
    PhysicsManager physics(track);
    physics.RegisterVehicle(racer->vehicle);
    racer->ResetToIndexInTrackblock(0, 1, 0);
    unsigned resets = 0, furthestBlock = 0;
    physics.SetNFS3ControlTick([&] {
        auto const before = racer->State();
        racer->Simulate();
        resets += before != RacerState::RESETTING && racer->State() == RacerState::RESETTING;
        furthestBlock = std::max(furthestBlock, racer->m_nearestTrackblockID);
    });
    for (unsigned tick = 0; tick < 64 * 60; ++tick)
        physics.StepSimulation(1.f / 64, {racer->m_nearestTrackblockID});
    physics.SetNFS3ControlTick({});
    std::cout << "AI opening-minute run: furthest block " << furthestBlock << ", resets " << resets << '\n';
    if (resets || furthestBlock < 10) throw std::runtime_error("AI failed to advance cleanly beyond the opening section");
}
static void ValidateTrackEffects(OpenNFS::Track &track, PhysicsManager &physics) {
    unsigned animated = 0;
    if (track.Assets().nfsVersion == NFSVersion::NFS_4) {
        std::vector<glm::mat4> before;
        for (auto const &entity : track.globalEntities)
            if (entity->Animated())
                before.push_back(entity->Model().ModelMatrix);
        if (!before.empty()) {
            bool moved = false;
            for (unsigned tick = 0; tick < 128; ++tick) {
                physics.StepSimulation(1.f / 64, {});
                unsigned index = 0;
                for (auto const &entity : track.globalEntities)
                    if (entity->Animated()) {
                        // Rotation-only animations and complete loops also advance.
                        auto const &initial = before[index++];
                        for (unsigned column = 0; column < 4; ++column)
                            moved |= glm::distance(entity->Model().ModelMatrix[column], initial[column]) > .001f;
                    }
            }
            for (auto const &entity : track.globalEntities)
                if (entity->Animated()) {
                    auto const box = entity->GetAABB();
                    for (unsigned axis = 0; axis < 3; ++axis)
                        if (!std::isfinite(box.min[axis]) || !std::isfinite(box.max[axis]))
                            throw std::runtime_error("Invalid HS animation bounds");
                }
            if (!moved)
                throw std::runtime_error("HS scenery animation did not advance");
            std::cout << "High Stakes animation clock and bounds verified\n";
        }
    }
    std::vector<LibOpenNFS::TrackEntity const *> scenery;
    for (auto const &block : track.Assets().trackBlocks)
        for (auto const &object : block.objects) scenery.push_back(&object);
    for (auto const &object : track.Assets().globalObjects) scenery.push_back(&object);
    for (auto const *source : scenery) {
            auto const &object = *source;
            if (object.animation.empty())
                continue;
            Entity at60(object), at144(object);
            for (unsigned i = 0; i < 600; ++i)
                at60.Update(1.f / 60);
            for (unsigned i = 0; i < 1440; ++i)
                at144.Update(1.f / 144);
            if (glm::distance(at60.Model().position, at144.Model().position) > .01f)
                throw std::runtime_error("Animation depends on render cadence");
            auto const bounds = at60.GetAABB();
            for (auto vertex : object.geometry.m_vertices) {
                auto const world = glm::vec3(at60.Model().ModelMatrix * glm::vec4(vertex, 1));
                if (glm::any(glm::lessThan(world, bounds.min - glm::vec3(.001f))) ||
                    glm::any(glm::greaterThan(world, bounds.max + glm::vec3(.001f))))
                    throw std::runtime_error("Animation escaped its culling bounds");
            }
            ++animated;
        }
    std::cout << "Verified " << animated << " scenery animations at 60/144 Hz\n";
    for (auto const &block : track.perTrackblockEntities)
        for (auto const &entity : block) {
            if (!entity->Dynamic())
                continue;
            if (track.Assets().nfsVersion == NFSVersion::NFS_4 && physics.GetNFS4RoadScene()) {
                if (entity->RigidBody()->getInvMass() != 0.f)
                    throw std::runtime_error("HS prop was not anchored before break");
                entity->AnchorProp(false);
            }
            auto const start = entity->RigidBody()->getWorldTransform().getOrigin();
            btBoxShape shape(btVector3(1, 1, 1));
            btRigidBody collider(0.f, nullptr, &shape);
            collider.setCollisionFlags(btCollisionObject::CF_KINEMATIC_OBJECT);
            collider.setActivationState(DISABLE_DEACTIVATION);
            btTransform transform;
            transform.setIdentity();
            transform.setOrigin(start - btVector3(5, 0, 0));
            collider.setWorldTransform(transform);
            collider.setInterpolationWorldTransform(transform);
            auto world = physics.GetDynamicsWorld();
            world->addRigidBody(&collider, COL_CAR, COL_DYNAMIC_TRACK);
            for (unsigned tick = 0; tick < 64; ++tick) {
                transform.setOrigin(start + btVector3(-5 + float(tick) * .125f, 0, 0));
                collider.setWorldTransform(transform);
                world->stepSimulation(1.f / 64, 0);
            }
            world->removeRigidBody(&collider);
            entity->Update();
            if ((entity->RigidBody()->getWorldTransform().getOrigin() - start).length() < .1f)
                throw std::runtime_error("Dynamic prop did not respond to contact");
            if (glm::distance(entity->Model().position,
                OpenNFS::Utils::bulletToGlm(entity->RigidBody()->getWorldTransform().getOrigin())) > .001f)
                throw std::runtime_error("Visible prop did not follow its collision body");
            std::cout << "Validated " << animated << " animated meshes at 60/144 Hz and dynamic prop contact\n";
            return;
        }
}

int main(int argc, char **argv) {
    try {
        if (argc < 7 || argc > 9)
            throw std::runtime_error("Usage: RaceSceneProbe 2|se|2ps1|3|ps1|4 track car road-row day|night output-prefix [map-mode|grazing|grid|paint|cameraN|textures|bullet|fallback-ai|fallback-ai3] [car-version] (2/se/PS1 default to an NFS4 car; fallback-ai3 uses NFS3)");
        auto logger = std::make_shared<Logger>();
        if (argc >= 8 && std::string(argv[7]) == "texture-audit") {
            LibOpenNFS::Shared::FshArchive archive;
            if (!archive.Load(argv[2])) throw std::runtime_error(archive.LastError());
            std::map<uint32_t, unsigned> colours;
            for (auto const &texture : archive.Textures()) {
                auto const pixels = texture.ToRGBA();
                for (size_t p = 0; p < pixels.size(); p += 4)
                    if (pixels[p+1] > 200 && pixels[p] < 20 && pixels[p+2] < 20)
                        ++colours[pixels[p] | pixels[p+1] << 8 | pixels[p+2] << 16];
            }
            for (auto [colour, count] : colours) std::cout << std::hex << colour << std::dec << ": " << count << '\n';
            return 0;
        }

        auto const version = std::string(argv[1]) == "2ps1" ? NFSVersion::NFS_2_PS1 : std::string(argv[1]) == "ps1" ? NFSVersion::NFS_3_PS1 : std::string(argv[1]) == "4" ? NFSVersion::NFS_4 :
            std::string(argv[1]) == "2" ? NFSVersion::NFS_2 : std::string(argv[1]) == "se" ? NFSVersion::NFS_2_SE : NFSVersion::NFS_3;
        bool const bulletProbe = argc >= 8 && std::string(argv[7]) == "bullet";
        bool const textureProbe = argc >= 8 && std::string(argv[7]) == "textures";
        bool const surfaceParticleProbe = argc >= 8 && std::string(argv[7]) == "particle-surfaces";
        bool const particleProbe = surfaceParticleProbe || (argc >= 8 && std::string(argv[7]) == "particles");
        auto carVersion = bulletProbe || version == NFSVersion::NFS_2_PS1 || version == NFSVersion::NFS_3_PS1 || version == NFSVersion::NFS_2 || version == NFSVersion::NFS_2_SE ? NFSVersion::NFS_4 : version;
        if (argc == 9) {
            std::string const source = argv[8];
            carVersion = source == "2" ? NFSVersion::NFS_2 : source == "se" ? NFSVersion::NFS_2_SE :
                         source == "2ps1" ? NFSVersion::NFS_2_PS1 : source == "ps1" ? NFSVersion::NFS_3_PS1 :
                         source == "3" ? NFSVersion::NFS_3 : NFSVersion::NFS_4;
        }
        bool const night = std::string(argv[5]) == "night";
        constexpr int width = 1280, height = 720;
        auto &config = Config::get();
        config.resX = config.windowSizeX = width; config.resY = config.windowSizeY = height;
        config.display.debugOverlay = false; config.display.raceHud = true;
        config.race.physicsModel = bulletProbe || version == NFSVersion::NFS_2_PS1 || version == NFSVersion::NFS_3_PS1 || version == NFSVersion::NFS_2 || version == NFSVersion::NFS_2_SE ? PhysicsModel::BULLET :
            version == NFSVersion::NFS_3 ? PhysicsModel::NFS3_PC : PhysicsModel::NFS4_PC;
        if (argc == 9) config.race.physicsModel = PhysicsModel::BULLET;
        if (bulletProbe || particleProbe) config.race.automaticTransmission = true;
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
            if (argc >= 8 && std::string(argv[7]).starts_with("car-select")) {
                auto car = CarLoader::LoadCar(carVersion, argv[3]);
                if (!car->assetData.metadata.colours.empty()) car->SetColour(car->assetData.metadata.colours.front());
                if (std::string(argv[7]) == "car-select-no-bias") car->assetData.metadata.wheelDepthBiasMetres = 0;
                if (std::string(argv[7]) == "car-select-wheels") car->carBodyModel.enabled = false;
                VehicleSelection selection(window, {}, car);
                for (int frame = 0; frame < 2; ++frame) {
                    Renderer::NewFrame();
                    glClearColor(.15f, .18f, .22f, 1);
                    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                    if (std::string(argv[7]) == "car-select-cull") { glEnable(GL_CULL_FACE); glCullFace(GL_BACK); }
                    else glDisable(GL_CULL_FACE);
                    selection.Update(frame == 0 ? std::stof(argv[4]) : 0.f, float(width) / height, false, 0);
                    Renderer::EndFrame();
                }
                std::vector<unsigned char> pixels(width * height * 3);
                glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
                std::ofstream output(std::string(argv[6]) + ".ppm", std::ios::binary);
                output << "P6\n" << width << ' ' << height << "\n255\n";
                for (int row = height - 1; row >= 0; --row)
                    output.write(reinterpret_cast<char const *>(pixels.data() + row * width * 3), width * 3);
                if (glGetError() != GL_NO_ERROR) throw std::runtime_error("Car selection GL error");
                return 0;
            }
            if (argc >= 8 && std::string(argv[7]) == "track-select") {
                GameContext context;
                context.window = window; context.logger = logger;
                NfsAssetList installed; installed.tag = version; installed.tracks = {argv[2]};
                context.installedNFS = {installed};
                context.loadedAssets.trackTag = version; context.loadedAssets.track = argv[2];
                auto const name = TrackMenuValue(version, argv[2], "name", argv[2]);
                std::cout << "Track selection: " << name << '\n';
                if (version != NFSVersion::NFS_4 && name == argv[2]) throw std::runtime_error("Track name missing");
                for (bool classic : {false, true}) {
                    context.classicMenu = classic;
                    TrackSelectionState selection(context);
                    selection.OnEnter();
                    for (int frame = 0; frame < 10; ++frame) {
                        Renderer::NewFrame(); selection.OnUpdate(.1f); Renderer::EndFrame();
                    }
                    if (glGetError() != GL_NO_ERROR) throw std::runtime_error("Selection preview GL error");
                    std::vector<unsigned char> pixels(width * height * 3);
                    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
                    std::ofstream output(std::string(argv[6]) + (classic ? "-classic.ppm" : "-modern.ppm"), std::ios::binary);
                    output << "P6\n" << width << ' ' << height << "\n255\n";
                    for (int row = height - 1; row >= 0; --row)
                        output.write(reinterpret_cast<char const *>(pixels.data() + row * width * 3), width * 3);
                    selection.OnExit();
                }
                return 0;
            }
            LibOpenNFS::Shared::TrackConditions conditions;
            conditions.night = night;
            auto track = TrackLoader::Load(version, argv[2], conditions);
            if (argc >= 8 && std::string(argv[7]) == "props") {
                PhysicsManager physics(track);
                unsigned solid{}, dynamic{};
                std::vector<std::pair<Entity *, btVector3>> solidPositions;
                for (auto const &block : track->perTrackblockEntities) for (auto const &entity : block) {
                    if (!entity->Collidable() || entity->Type() == LibOpenNFS::EntityType::ROAD) continue;
                    if (!entity->RigidBody()->isInWorld()) throw std::runtime_error("Collidable prop missing from physics world");
                    if (entity->Dynamic()) ++dynamic;
                    else {
                        ++solid;
                        if (entity->RigidBody()->getInvMass() != 0) throw std::runtime_error("Solid prop has mass");
                        solidPositions.emplace_back(entity.get(), entity->RigidBody()->getWorldTransform().getOrigin());
                    }
                }
                if (!solid || !dynamic) throw std::runtime_error("Probe track needs both solid and knockable props");
                ValidateTrackEffects(*track, physics);
                for (auto const &[entity, position] : solidPositions)
                    if (entity->RigidBody()->getWorldTransform().getOrigin() != position)
                        throw std::runtime_error("Solid prop moved during contact simulation");
                std::cout << "Registered " << solid << " solid and " << dynamic << " knockable props\n";
                return 0;
            }

            if (argc >= 8 && std::string(argv[7]) == "finish-session") {
                ValidateRaceFinish(window, logger, track, carVersion, argv[3], argv[6]);
                return 0;
            }
            if (argc >= 8 && std::string(argv[7]) == "skid-cache") {
                ValidateSkidCache(version == NFSVersion::NFS_4 ?
                    std::filesystem::path(track->Assets().basePath).parent_path().parent_path() / "gameart/sfx.fsh" :
                    std::filesystem::path(RESOURCE_PATH) / "NFS_3/gamedata/render/pc/sfx.fsh", version == NFSVersion::NFS_4);
                return 0;
            }
            if (argc>=8 && (std::string(argv[7])=="fallback-ai" || std::string(argv[7])=="fallback-ai3")) {
                ValidateFallbackAI(track,argc == 9 ? carVersion : std::string(argv[7])=="fallback-ai3" ? NFSVersion::NFS_3 : NFSVersion::NFS_4,argv[3]);
                return 0;
            }
            if (version == NFSVersion::NFS_3_PS1)
                std::cout << "Track selector label: " << TrackMenuValue(version,argv[2],"name",argv[2]) << '\n';
            unsigned textureClips = 0;
            auto reportTextures = [&](auto const &objects, unsigned block) {
                for (auto const &object : objects)
                    for (auto const &clip : object.geometry.textureAnimations) {
                        if (textureClips++ < 12) std::cout << "Texture animation block=" << block << " frames=" << clip.frames.size()
                            << " first=" << clip.frames.front().texture << " seconds=" << clip.frameSeconds << '\n';
                    }
            };
            for (auto const &block : track->Assets().trackBlocks) {
                reportTextures(block.track, block.id); reportTextures(block.objects, block.id);
            }
            reportTextures(track->Assets().globalObjects, 9999);
            std::cout << "Texture clips=" << textureClips << '\n';
            if (argc >= 8 && std::string(argv[7]) == "ai") {
                ValidateAIProgress(track, argv[3]);
                ImGui_ImplOpenGL3_Shutdown(); ImGui_ImplGlfw_Shutdown(); ImPlot::DestroyContext(); ImGui::DestroyContext();
                track.reset(); window.reset(); glfwTerminate();
                return 0;
            }
            bool const drivingProbe = argc >= 8 && std::string(argv[7]) == "sustained-driving";
            if (argc >= 8 && (std::string(argv[7]) == "sustained-session" || drivingProbe)) {
#ifndef _WIN32
                if (drivingProbe) throw std::runtime_error("Scripted key input requires Windows");
#endif
                config.race.nRacers = 7;
                config.race.automaticTransmission = true;
                auto car = CarLoader::LoadCar(carVersion, argv[3]);
                AssetData assets{carVersion, argv[3], version, argv[2]};
                RaceSession session(window, logger, {}, track, car, assets);
                constexpr unsigned framesPerSecond = 240, duration = 60;
                std::vector<double> samples;
                for (unsigned frame = 0; frame < framesPerSecond * duration; ++frame) {
#ifdef _WIN32
                    // Feed only this probe window; never send input to the user's game.
                    if (drivingProbe) PostMessage(glfwGetWin32Window(window.get()), WM_KEYDOWN, 'W', 0);
#endif
                    glfwPollEvents();
                    auto const start = std::chrono::steady_clock::now();
                    Renderer::NewFrame();
                    session.Update(1.f / framesPerSecond);
                    Renderer::EndFrame();
                    glFinish();
                    if (glGetError() != GL_NO_ERROR) throw std::runtime_error("Sustained race GL error");
                    samples.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
                    if ((frame + 1) % (framesPerSecond * 5) == 0) {
                        std::sort(samples.begin(), samples.end());
                        std::cout << "Race second=" << (frame + 1) / framesPerSecond << " medianMs=" << samples[samples.size() / 2]
                                  << " p95Ms=" << samples[samples.size() * 95 / 100] << " particles=" << session.ActiveParticleCount()
                                  << " playerKmh=" << car->GetSpeedKmHour() << std::endl;
                        samples.clear();
                    }
                }
                return 0;
            }
            if (argc >= 8 && std::string(argv[7]) == "start-session") {
                config.race.nRacers = 7;
                config.race.automaticTransmission = true;
                auto car = CarLoader::LoadCar(carVersion, argv[3]);
                AssetData assets{version, argv[3], version, argv[2]};
                RaceSession session(window, logger, {}, track, car, assets);
                auto const initial = car->GetVehicleRigidBody()->getWorldTransform().getOrigin();
                auto frame = [&] {
                    glfwPollEvents(); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                    ImGui_ImplOpenGL3_NewFrame(); ImGui_ImplGlfw_NewFrame(); ImGui::NewFrame();
                    session.Update(1.f / 64); Renderer::EndFrame(); glFinish();
                    if (glGetError() != GL_NO_ERROR) throw std::runtime_error("Start scene GL error");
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
                        for (int paused = 0; paused < 16; ++paused) frame();
                        if (car->GetVehicleRigidBody()->getWorldTransform().getOrigin() != position)
                            throw std::runtime_error("Pre-start simulation advanced while paused");
                        if (session.ActiveParticleCount() != particleCount)
                            throw std::runtime_error("Particles advanced while paused");
                        session.SetPaused(false);
                    }
                    if (tick == 64 || tick == 256 || tick == 320 || tick == 384 || tick == 448 || tick == 512 || tick == 544 || tick == 600) {
                        std::vector<unsigned char> pixels(width * height * 3);
                        glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
                        std::ofstream output(std::string(argv[6]) + "-" + std::to_string(tick) + ".ppm", std::ios::binary);
                        output << "P6\n" << width << ' ' << height << "\n255\n";
                        for (int y = height - 1; y >= 0; --y)
                            output.write(reinterpret_cast<char *>(pixels.data() + y * width * 3), width * 3);
                    }
                }
                std::cout << "Production race start: CAN, pause, stationary grid, lights and GO completed\n";
                std::cout << "Maximum live vehicle particles: " << maximumParticles << '\n';
                return 0;
            }
            if (argc >= 8 && std::string(argv[7]) == "pause-session") {
                auto car = CarLoader::LoadCar(carVersion, argv[3]);
                AssetData assets{version, argv[3], version, argv[2]};
                RaceSession session(window, logger, {}, track, car, assets);
                auto frame = [&](float mouseX = -1.f, float mouseY = -1.f, bool pressed = false) {
                    glfwPollEvents();
                    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                    ImGui_ImplOpenGL3_NewFrame(); ImGui_ImplGlfw_NewFrame();
                    if (mouseX >= 0) {
                        ImGui::GetIO().AddFocusEvent(true);
                        ImGui::GetIO().AddMousePosEvent(mouseX, mouseY);
                        ImGui::GetIO().AddMouseButtonEvent(0, pressed);
                    }
                    ImGui::NewFrame(); session.Update(1.f / 60); Renderer::EndFrame(); glFinish();
                    if (glGetError() != GL_NO_ERROR) throw std::runtime_error("Pause scene GL error");
                };
                frame();
                auto simulation = car->GetNFS3Simulation();
                if (!simulation) throw std::runtime_error("Pause probe expects NFS3 physics");
                auto const ticks = simulation->TickCount();
                auto const position = car->GetVehicleRigidBody()->getWorldTransform().getOrigin();
                session.SetPaused(true);
                for (int i = 0; i < 60; ++i) frame();
                if (simulation->TickCount() != ticks || car->GetVehicleRigidBody()->getWorldTransform().getOrigin() != position)
                    throw std::runtime_error("Simulation advanced while paused");
                std::vector<unsigned char> pixels(width * height * 3);
                glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
                std::ofstream output(std::string(argv[6]) + "-pause.ppm", std::ios::binary);
                output << "P6\n" << width << ' ' << height << "\n255\n";
                for (int y = height - 1; y >= 0; --y)
                    output.write(reinterpret_cast<char const *>(pixels.data() + y * width * 3), width * 3);
                session.SetPaused(false);
                for (int i = 0; i < 10; ++i) frame();
                if (simulation->TickCount() <= ticks) throw std::runtime_error("Simulation did not resume");
                auto click = [&](float x, float y) {
                    // Authored 640x480 pause canvas centred in the 1280x720 probe.
                    x = (width - 640.f * height / 480.f) * .5f + x * height / 480.f;
                    y *= height / 480.f;
                    frame(x, y, false); frame(x, y, true); frame(x, y, false);
                };
                session.SetPaused(true); frame();
                click(320, 150); // Audio page, then Done.
                click(320, 450);
                click(82, 450);
                if (session.IsPaused()) throw std::runtime_error("Continue button did not resume");
                session.SetPaused(true); frame();
                click(320, 450); click(230, 410);
                if (!session.AssetChanged()) throw std::runtime_error("Restart did not request a fresh race");
                session.SetPaused(true); frame();
                click(558, 450); click(230, 410);
                if (!session.IsFinished()) throw std::runtime_error("Quit did not request main menu");
                std::cout << "Pause: 60 frozen frames; physics resumed; Audio/Done/Continue/Restart/Quit clicks passed\n";
                return 0;
            }
            PhysicsManager physics(track);
            InputManager input(window);
            std::vector<std::shared_ptr<CarAgent>> racers;
            std::unique_ptr<RacerManager> gridManager;
            bool const gridProbe = argc >= 8 && std::string(argv[7]) == "grid";
            int const row = std::stoi(argv[4]);
            if (gridProbe) {
                config.race.nRacers = 7;
                auto car = CarLoader::LoadCar(carVersion, argv[3]);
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
                        physics.GetDynamicsWorld()->contactPairTest(vehicle.GetVehicleRigidBody(),
                            racers[j]->vehicle->GetVehicleRigidBody(), contact);
                        if (contact.overlap) throw std::runtime_error("Starting cars overlap");
                    }
                    if (auto const *simulation = vehicle.GetNFS4Simulation(); simulation &&
                        simulation->state.raceProgress.reverseCrossings != 1)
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
                    if (offset.length() > .5f) throw std::runtime_error("Starting grid jumped on simulation startup");
                }
                std::cout << "Grid placement stable through " << placementTicks << " startup ticks\n";
            }
            for (int i = 0; !gridProbe && i < 2; ++i) {
                auto car = CarLoader::LoadCar(carVersion, argv[3]);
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
                for (auto const &block : track->Assets().trackBlocks) blocks.push_back(block.id);
                bool shifted = false;
                for (unsigned tick = 0; tick < 640; ++tick) {
                    car->ApplyAccelerationForce(true, false);
                    physics.StepSimulation(1.f/64, blocks);
                    shifted |= vehicle->output.gear > 2;
                    if (tick % 64 == 63) {
                        std::cout << "Bullet second=" << (tick+1)/64 << " speed=" << car->GetVehicleRigidBody()->getLinearVelocity().length()
                                  << " gear=" << vehicle->output.gear << " rpm=" << vehicle->output.rpm
                                  << " force=" << vehicle->output.engineForce[2] << '\n';
                    }
                }
                if (!shifted) throw std::runtime_error("Bullet automatic failed to leave first gear in ten seconds");
                return 0;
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
                for (auto const &block : track->Assets().trackBlocks) blocks.push_back(block.id);
                unsigned peak = 0;
                physics.SetRaceStartTick(512);
                for (unsigned tick = 0; tick < 704; ++tick) {
                    for (auto const &racer : racers) racer->vehicle->ApplyAccelerationForce(true, false);
                    physics.StepSimulation(1.f/64, blocks);
                    peak = std::max(peak, particles.ActiveCount());
                }
                if (!peak) throw std::runtime_error("Standing launch produced no tyre particles");
                std::cout << "Standing launch peak particles: " << peak << '\n';
                physics.SetNFS4PostTick({}); physics.SetNFS3PostTick({});
            }
            BaseCamera camera(FOLLOW_CAR, input);
            auto const &body = racers.front()->vehicle->carBodyModel;
            auto const forward = body.orientation * glm::vec3(0,0,1);
            if (surfaceParticleProbe) {
                auto const right = body.orientation * glm::vec3(1,0,0);
                for (unsigned tick = 0; tick < 96; ++tick) {
                    particles.Advance(tick);
                    for (unsigned effect = 0; effect < 3; ++effect) {
                        WheelParticleInput wheel;
                        wheel.position = body.position + right * (float(effect)-1.f)*3.f + forward*3.f;
                        wheel.position.y -= .3f;
                        wheel.velocity = forward*20.f; wheel.speed = 20; wheel.right = right;
                        wheel.wheel = 2; wheel.touching = true;
                        wheel.surface = effect == 0 ? 5 : (effect == 1 ? 4 : 1);
                        wheel.weather = effect == 2 ? 1 : 0;
                        particles.Emit(tick, wheel);
                    }
                }
                std::cout << "Surface fixture particles: " << particles.ActiveCount() << '\n';
            }
            camera.position = body.position - forward * 6.f + glm::vec3(0,2,0);
            camera.viewMatrix = glm::lookAt(camera.position, body.position + forward * 10.f, glm::vec3(0,1,0));
            if (gridProbe) {
                camera.position = body.position - forward * 7.f + glm::vec3(0,15,0);
                camera.viewMatrix = glm::lookAt(camera.position, body.position + forward * 14.f, glm::vec3(0,1,0));
            }
            bool const grazingProbe = argc >= 8 && std::string(argv[7]) == "grazing";
            if (grazingProbe) {
                camera.position = body.position + forward * 5.f + glm::vec3(0,.25f,0);
                camera.viewMatrix = glm::lookAt(camera.position, camera.position + forward * 50.f - glm::vec3(0,1,0), glm::vec3(0,1,0));
            }
            camera.projectionMatrix = glm::perspective(glm::radians(65.f), float(width) / height, .1f, 800.f);
            bool const cameraProbe = argc >= 8 && std::string(argv[7]).starts_with("camera");
            if (cameraProbe) {
                CarCamera driving(input);
                driving.SetView(static_cast<DrivingView>(std::stoi(std::string(argv[7]).substr(6))));
                driving.FollowCar(racers.front()->vehicle, 1.f / 60, false);
                camera.position = driving.position;
                camera.viewMatrix = driving.viewMatrix;
                camera.interiorVehicle = driving.interiorVehicle;
                auto const cockpit = racers.front()->vehicle->assetData.metadata.cockpit;
                if (cockpit) {
                    unsigned transparent = 0;
                    for (std::size_t i = 3; i < cockpit->rgba.size(); i += 4) transparent += cockpit->rgba[i] < 128;
                    std::cout << "Cockpit: " << cockpit->width << 'x' << cockpit->height << ", " << cockpit->meshes.size()
                              << " meshes, " << transparent << " transparent pixels\n";
                }
            }
            if (textureProbe) {
                bool found = false;
                auto aim = [&](auto const &objects) {
                    for (auto const &object : objects) {
                        if (found || object.geometry.textureAnimations.empty()) continue;
                        auto const &g = object.geometry;
                        auto const vertex = g.textureAnimations.front().firstVertex;
                        glm::vec3 centre(0);
                        for (size_t i = 0; i < 6; ++i) centre += g.m_vertices.at(vertex+i) / 6.f;
                        centre += g.position;
                        auto normal = glm::normalize(g.m_normals.at(vertex));
                        auto nearest = track->Assets().virtualRoad.front().position;
                        for (auto const &road : track->Assets().virtualRoad)
                            if (glm::distance(road.position, centre) < glm::distance(nearest, centre)) nearest = road.position;
                        float const side = glm::dot(nearest - centre, normal) >= 0 ? -1.f : 1.f;
                        camera.position = centre + normal * (8.f * side) + glm::vec3(0,2,0);
                        std::cout << "Texture camera target " << centre.x << "," << centre.y << "," << centre.z << " normal " << normal.x << "," << normal.y << "," << normal.z << "\n";
                        camera.viewMatrix = glm::lookAt(camera.position, centre, glm::abs(normal.y) > .9f ? glm::vec3(0,0,1) : glm::vec3(0,1,0));
                        found = true;
                    }
                };
                for (auto const &block : track->Assets().trackBlocks) { aim(block.track); aim(block.objects); }
                aim(track->Assets().globalObjects);
                if (!found) throw std::runtime_error("Track contains no texture animations");
            }
            camera.UpdateFrustum();
            if (argc >= 8 && std::string(argv[7]) == "paint") {
                auto car = racers.front()->vehicle;
                CarRenderer paintRenderer;
                GlobalLight light(body.position, camera.position + glm::vec3(0,5,0));
                light.colour = glm::vec4(1.f); light.attenuation = {1,0,0};
                std::vector<unsigned char> red;
                for (unsigned variant = 0; variant < 2; ++variant) {
                    auto paint = car->assetData.metadata.colours.at(0);
                    paint.colour = variant ? glm::vec4(0,0,1,1) : glm::vec4(1,0,0,1);
                    car->SetColour(paint);
                    glClearColor(.05f,.05f,.05f,1);
                    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                    paintRenderer.Render(car, camera, {&light}, 0, true);
                    if (glGetError() != GL_NO_ERROR) throw std::runtime_error("Paint shader GL failure");
                    std::vector<unsigned char> pixels(width * height * 3);
                    glReadPixels(0,0,width,height,GL_RGB,GL_UNSIGNED_BYTE,pixels.data());
                    if (!variant) red = pixels;
                    else {
                        unsigned recoloured = 0;
                        for (size_t pixel = 0; pixel < pixels.size(); pixel += 3)
                            recoloured += red[pixel] > red[pixel+2] + 30 && pixels[pixel+2] > pixels[pixel] + 30;
                        if (recoloured < 3000) throw std::runtime_error("Primary paint did not recolour the car body");
                        std::cout << "Primary paint changed " << recoloured << " body pixels from red to blue\n";
                    }
                    std::ofstream out(std::string(argv[6]) + (variant ? "-blue.ppm" : "-red.ppm"), std::ios::binary);
                    out << "P6\n" << width << ' ' << height << "\n255\n";
                    for (int y = height-1; y >= 0; --y) out.write(reinterpret_cast<char const *>(pixels.data()+y*width*3),width*3);
                }
                return 0;
            }
            HermiteCamera hermite({}, input);
            OrbitalManager orbital;
            orbital.Configure(track->Assets().sky.get(), night, conditions.weather);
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
            parameters.drawMinimap = argc >= 8;
            if (argc >= 8 && !cameraProbe && !gridProbe && !grazingProbe && !textureProbe && !particleProbe)
                for (int mode = 0; mode < std::stoi(argv[7]); ++mode)
                    renderer.CycleMap();
            std::array<RaceFieldEntry, 8> field{{
                {"Wild One", 1, false, -2.50, {1,1,.85f}}, {"Gotcha", 2, false, -2.14, {.6f,.9f,1}},
                {"Ram Rod", 3, false, -1.51, {.5f,.6f,.6f}}, {"Lead Foot", 4, false, -1.12, {.1f,1,.2f}},
                {"PLAYER", 5, true, 0., {1,1,1}}, {"Ace", 6, false, .57, {1,1,.8f}},
                {"Dead Beat", 7, false, {}, {0,.6f,1}}, {"Mulligan", 8, false, 62.34, {1,0,0}}}};
            AssetData assets{version, argv[3], version, argv[2]};
            RaceStanding standing{1,2,1,2,100,100,{}, {},false};
            std::vector<unsigned char> without;
            for (bool mirror : {false, true}) {
                config.display.rearViewMirror = mirror && !textureProbe;
                if (textureProbe && mirror) physics.UpdateTrackPresentation(.16f);
                std::vector<double> frameTimes;
                for (int frame = 0; frame < 50; ++frame) {
                    glfwPollEvents();
                    auto const start = std::chrono::steady_clock::now();
                    Renderer::NewFrame();
                    renderer.Render(0, 1.f / 60, camera, hermite, orbital.GetActiveGlobalLight(), parameters, assets, racers, {}, nullptr,
                                    standing, nullptr, {}, field, particleProbe ? &particles : nullptr);
                    Renderer::EndFrame();
                    glFinish();
                    if (auto error = glGetError(); error != GL_NO_ERROR) throw std::runtime_error("Scene GL error: " + std::to_string(error));
                    if (frame >= 10) frameTimes.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
                }
                std::vector<unsigned char> pixels(width * height * 3);
                glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
                if (!mirror) without = pixels;
                else if (textureProbe) {
                    size_t changes = 0;
                    for (size_t i = 0; i < pixels.size(); ++i) changes += pixels[i] != without[i];
                    if (changes < 100) throw std::runtime_error("Animated texture did not change rendered pixels");
                    std::cout << "Animated texture changed " << changes << " colour channels\n";
                } else {
                    auto const directory = std::filesystem::path(RESOURCE_PATH) / (version == NFSVersion::NFS_4 ? "NFS_4/data/gameart" : "NFS_3/gamedata/dashhud");
                    auto layout = HudLayout::Load(directory / (version == NFSVersion::NFS_4 ? "hud0.pos" : "edef.pos"),
                                                 version == NFSVersion::NFS_4 ? NFSVersion::NFS_4 : NFSVersion::NFS_3);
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
            ValidateTrackEffects(*track, physics);
        }
        ImGui_ImplOpenGL3_Shutdown(); ImGui_ImplGlfw_Shutdown(); ImPlot::DestroyContext(); ImGui::DestroyContext();
        window.reset(); glfwTerminate();
    } catch (std::exception const &error) { std::cerr << error.what() << '\n'; return 1; }
}
