// Real-asset simulation smoke test. No game assets are distributed with this tool.
#include "../../src/Physics/NFS4/NFS4CarpAdapter.h"
#include "../../src/Physics/NFS4/NFS4TrackAdapter.h"
#include "../../src/Race/NFS4/AIRaceAssets.h"
#include "../../src/Race/NFS4/SkidMarkSimulation.h"
#include "../../src/Audio/NFS4/MusicSelection.h"
#include <NFS4/PC/NFS4Loader.h>
#include <NFS4/PC/HeightsFile.h>
#include <iostream>

int main(int argc, char **argv) {
    if (argc != 4 && argc != 5) {
        std::cerr << "Usage: NFS4DriveProbe car-directory extraction-directory track-frd [--recovery|--ai|--skids]\n";
        return 2;
    }
    try {
        namespace Physics = OpenNFS::NFS4;
        bool const testRecovery = argc == 5 && std::string(argv[4]) == "--recovery";
        bool const testAI = argc == 5 && std::string(argv[4]) == "--ai";
        bool const testSkids = argc == 5 && std::string(argv[4]) == "--skids";
        if (argc == 5 && !testRecovery && !testAI && !testSkids) throw std::runtime_error("Unknown probe option");
        auto const car = LibOpenNFS::NFS4::Loader::LoadCar(argv[1], argv[2], NFSVersion::NFS_4);
        LibOpenNFS::NFS4::FrdFile frd;
        if (!LibOpenNFS::NFS4::FrdFile::Load(argv[3], frd)) throw std::runtime_error("Cannot load FRD");
        LibOpenNFS::NFS4::CollisionData collision;
        collision.virtualRoad = frd.vroadBlocks;
        if (!LibOpenNFS::NFS4::LoadCeilingHeights(std::filesystem::path(argv[3]).parent_path() / "heights.sim",
            collision.virtualRoad.size(), collision.ceilingHeights)) throw std::runtime_error("Cannot load ceiling heights");
        auto const directory=std::filesystem::path(argv[3]).parent_path();
        if (!LibOpenNFS::NFS4::LoadSpeedFile(directory/"spdfa.bin",collision.virtualRoad.size(),collision.forwardSpeed) ||
            !LibOpenNFS::NFS4::LoadSpeedFile(directory/"spdra.bin",collision.virtualRoad.size(),collision.reverseSpeed))
            throw std::runtime_error("Cannot load speed profiles");
        for (auto const &block : frd.trackBlocks)
            collision.blocks.push_back({block.header, block.vertices, block.polyVroadData, block.polygonData, block.xobj, block.xobj2});
        auto const roads = Physics::RoadsFromTrack(collision);
        auto const roadside = Physics::RoadsideObjectsFromTrack(collision);
        Physics::RoadsideState roadsideState;
        Physics::SimulationScene const scene{roads, {}, roadside,
            [&](Physics::CollisionBody const &body, Physics::RoadsideObject const &object) {
                return roadsideState.Resolve(body, object).response;
            }};
        Physics::SimulationVehicle vehicle;
        vehicle.parameters = Physics::ParametersFromCarp(car.physicsData);
        vehicle.parameters.rearEngine = car.metadata.nfs4RearEngine;
        auto const half = car.metadata.nfs4ModelHalfSize;
        vehicle.state.collision = Physics::PrepareCollisionBody(car.physicsData.mass, {half.x, half.y, half.z}, 1, .87f);
        vehicle.state.collision.vehicle = true;
        vehicle.state.collision.body.surfaceResponse = 1;
        auto const &row = roads.rows.at(0);
        auto position = row.position;
        position.y += half.y;
        Physics::ResetSimulation(vehicle, roads, position, row.basis);
        if (testRecovery) {
            for (unsigned axis=3;axis<9;++axis) vehicle.state.collision.body.basis[axis] *= -1;
            vehicle.state.collision.body.normalInBody.y = -1;
        }
        std::array<Physics::SimulationVehicle *,1> vehicles{&vehicle};
        Physics::OriginalRandom random;
        Physics::SimulationContext context;
        std::unique_ptr<Physics::AIRaceSimulation> race;
        Physics::SimulationCallbacks callbacks;
        if (testAI) {
            vehicle.parameters.road.playerVehicle = false;
            race = std::make_unique<Physics::AIRaceSimulation>(
                Physics::RaceProfileFromTrack(collision.forwardSpeed,roads,false),
                Physics::RaceProfileFromTrack(collision.reverseSpeed,roads,true),Physics::AILaunchRandom{0xf874af01u,1});
            Physics::AIRaceDecisionParameters policy;
            policy.lane.track = Physics::OriginalTrackIndex(directory.filename().string());
            policy.fieldSize = policy.racerCount = 1;
            race->Register(vehicle,Physics::AIControllerFromCarp(car.physicsData),policy);
            callbacks = race->Callbacks();
        }
        float maximumSpeed = 0;
        float recoveredSpeed = 0;
        int maximumProgress = 0;
        std::array<Physics::WheelMarkTrail, 4> trails;
        std::array<glm::vec3, 4> dimensions;
        std::array<char const *, 4> const names{":HLFW", ":HRFW", ":HRRW", ":HLRW"};
        for (unsigned wheel = 0; wheel < 4; ++wheel) {
            dimensions[wheel] = {.18f, .19f, .19f};
            for (auto const &mesh : car.metadata.meshes) {
                if (mesh.name != names[wheel] || mesh.m_vertices.empty()) continue;
                auto minimum = mesh.m_vertices.front(), maximum = minimum;
                for (auto const &vertex : mesh.m_vertices) { minimum = glm::min(minimum, vertex); maximum = glm::max(maximum, vertex); }
                dimensions[wheel] = (maximum - minimum) * .5f;
            }
        }
        std::vector<Physics::SkidMarks::BlockMarks> marks(roads.blocks.size());
        Physics::MusicRandom markRandom;
        std::size_t emitted = 0, stored = 0, badNormals = 0;
        std::cout << "tick,x,y,z,speed,rpm,gear,row,airborne,recovery_countdown,recovery_requests\n";
        for (; context.tick < (testRecovery ? 3072u : 1280u); ++context.tick) {
            bool const throttle = testRecovery || context.tick < 640;
            vehicle.command = {static_cast<std::uint8_t>(throttle ? 255 : 0),
                               static_cast<std::uint8_t>(throttle ? 0 : 255), 2, 0, false};
            if (testAI) vehicle.command = {};
            if (testSkids && context.tick >= 320 && context.tick < 640) {
                vehicle.command.steering = 64;
                vehicle.command.handbrake = true;
            }
            Physics::StepSimulation(vehicles, scene, context, random,callbacks);
            auto const &state = vehicle.state;
            auto const &body = state.collision.body;
            if (testSkids) {
                for (unsigned wheel = 0; wheel < 4; ++wheel) {
                    auto quad = Physics::SampleWheelMark(state, roads, context.tick, wheel, dimensions[wheel], trails[wheel]);
                    if (!quad) continue;
                    ++emitted;
                    auto const &contact = state.wheelRoads[wheel];
                    float const normalLength = contact.normal.x * contact.normal.x + contact.normal.y * contact.normal.y + contact.normal.z * contact.normal.z;
                    badNormals += normalLength < .5f || normalLength > 1.5f;
                    stored += marks.at(contact.block).Add(*quad, frd.trackBlocks.at(contact.block).header.ptCentre, markRandom);
                }
            }
            if (!std::isfinite(body.position.x + body.position.y + body.position.z + body.velocity.x + body.velocity.y + body.velocity.z))
                throw std::runtime_error("Non-finite simulation state");
            maximumSpeed = std::max(maximumSpeed, body.planarSpeed);
            maximumProgress = std::max(maximumProgress,state.raceProgress.totalRowsTravelled);
            if (state.recoveryRequests > 0) recoveredSpeed = std::max(recoveredSpeed,body.planarSpeed);
            if (context.tick % 64 == 0)
                std::cout << context.tick << ',' << body.position.x << ',' << body.position.y << ',' << body.position.z << ','
                          << body.planarSpeed << ',' << state.handling.powertrain.rpm << ',' << int(state.handling.input.gears.gear)
                          << ',' << state.preparedRoad.contact.row << ',' << state.road.landing.airborneTicks
                          << ',' << state.recoveryCountdown << ',' << state.recoveryRequests << '\n';
        }
        if (maximumSpeed < 2) throw std::runtime_error("Car did not accelerate");
        if (testAI && maximumProgress < 10) throw std::runtime_error("AI did not advance through the track");
        if (testRecovery && (vehicle.state.recoveryRequests == 0 || recoveredSpeed < 2))
            throw std::runtime_error("Overturned car did not recover and resume driving");
        if (testSkids) {
            std::cout << "skids_emitted=" << emitted << " stored=" << stored << " bad_normals=" << badNormals << '\n';
            if (stored == 0 || badNormals) throw std::runtime_error("Driving did not produce valid skid marks");
        }
        return 0;
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
