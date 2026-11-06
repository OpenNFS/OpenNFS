#include "RacerManager.h"

#include <fstream>
#include <json/json.hpp>

#include "../Loaders/CarLoader.h"
#include "Agents/RacerAgent.h"
#include "NFS4/AIRaceAssets.h"
#include "OpponentRoster.h"
#include "StartingGrid.h"
#include <map>
#include "../Physics/NFS4/NFS4CarpAdapter.h"
#include "../Physics/NFS3/NFS3CarpAdapter.h"
#include "../Physics/NFS3/NFS3Simulation.h"
#include "../Physics/NFS4/NFS4TrackAdapter.h"

using json = nlohmann::json;

namespace OpenNFS {
    RacerManager::RacerManager(std::shared_ptr<PlayerAgent> const &playerAgent, PhysicsManager &physicsManager,
                               std::shared_ptr<Track> const &track)
        : m_physicsManager(physicsManager), m_currentTrack(track) {
        this->_LoadRacerData(RACER_NAME_PATH);
        this->_InitialisePlayerVehicle(playerAgent, physicsManager);
        this->_SpawnRacers(physicsManager);
        this->_PlaceStartingGrid();
        if (playerAgent->vehicle->GetNFS3Simulation()) {
            physicsManager.SetNFS3ControlTick([this] {
                if (!m_simulationEnabled) return;
                for (auto const &racer : racers)
                    if (racer->Type() == AgentType::AI && racer->vehicle->GetNFS3Simulation()) racer->Simulate();
            });
        }
        if (playerAgent->vehicle->GetNFS4Simulation()) {
            m_nfs4Rules = std::make_unique<NFS4::RaceRules>(2);
            auto const &collision = *track->Assets().nfs4Collision;
            auto const roads = NFS4::RoadsFromTrack(collision);
            // Reproducible startup state from the original image's separate AI
            // generator (0x005b2c44/48); race seed selection remains external.
            constexpr NFS4::AILaunchRandom initialLaunchRandom{0xf874af01u,1};
            m_nfs4Race = std::make_unique<NFS4::AIRaceSimulation>(
                NFS4::RaceProfileFromTrack(collision.forwardSpeed,roads,false),
                NFS4::RaceProfileFromTrack(collision.reverseSpeed,roads,true),initialLaunchRandom);
            int const trackIndex = NFS4::OriginalTrackIndex(track->Assets().name);
            for (std::size_t index=0; index<racers.size(); ++index) {
                auto &car = *racers[index]->vehicle;
                auto *simulation = car.GetNFS4Simulation();
                if (!simulation) throw std::logic_error("NFS4 race contains an incompatible vehicle");
                bool const player = racers[index] == playerAgent;
                simulation->parameters.road.playerVehicle = player;
                m_nfs4Rules->Register(*simulation);
                NFS4::AIRaceDecisionParameters policy;
                policy.lane.track = trackIndex;
                policy.fieldSize = policy.racerCount = int(racers.size());
                m_nfs4Race->Register(*simulation,player ? std::nullopt :
                    std::optional{NFS4::AIControllerFromCarp(car.assetData.physicsData)},policy);
            }
            auto callbacks = m_nfs4Race->Callbacks();
            callbacks.statistics = [this](auto const &road, auto const &context) { m_nfs4Rules->RecordStatistics(road, context); };
            callbacks.finishTick = [this](auto const &context) {
                m_nfs4Rules->FinishTick(context);
                for (unsigned i = 0; i < racers.size(); ++i)
                    m_nfs4Race->Driver(i).decision.position = m_nfs4Rules->Standing(i).position;
            };
            physicsManager.SetNFS4RaceCallbacks(std::move(callbacks));
        }
    }

    RacerManager::~RacerManager() {
        m_physicsManager.SetNFS3ControlTick({});
        m_physicsManager.SetNFS4RaceCallbacks({});
    }

    void RacerManager::Simulate(bool enabled, float seconds) {
        m_simulationEnabled = enabled;
        if (!enabled) return;
        for (auto &racer : racers) {
            if (racer->Type() == AgentType::AI && racer->vehicle->GetNFS3Simulation()) continue;
            racer->Simulate(seconds);
        }
    }

    // Return a list of trackblocks on which racers directly reside
    std::vector<uint32_t> RacerManager::GetRacerResidentTrackblocks() const {
        std::unordered_set<uint32_t> activeTrackblockIDs;

        for (auto &racer : racers) {
            activeTrackblockIDs.insert(racer->m_nearestTrackblockID);
        }

        return {activeTrackblockIDs.begin(), activeTrackblockIDs.end()};
    }

    // Register the player before building the opponent roster and placing the grid.
    void RacerManager::_InitialisePlayerVehicle(std::shared_ptr<PlayerAgent> const &playerAgent, PhysicsManager &physicsManager) {
        physicsManager.RegisterVehicle(playerAgent->vehicle);
        racers.emplace_back(playerAgent);
    }

    // Construct and register opponents; grid placement needs the complete field.
    void RacerManager::_SpawnRacers(PhysicsManager &physicsManager) {
        if (Config::get().race.nRacers == 0)
            return;

        // Fallback to default racer data if loading failed
        if (m_racerData.empty()) {
            LOG(WARNING) << "No racer data loaded, using default racer";
            m_racerData.push_back({"Unknown Racer", ""});
        }

        auto const &player = racers.front()->vehicle;
        auto const catalog = LoadOpponentCatalog(player->assetData.tag);
        auto const roster = SelectOpponentRoster(catalog, player->assetData.id, Config::get().race.opponents, Config::get().race.nRacers);
        std::map<std::string, std::shared_ptr<Car>> templates;
        templates[player->assetData.id] = player;
        for (uint32_t racerIdx = 0; racerIdx < Config::get().race.nRacers; ++racerIdx) {
            uint32_t const racerDataIdx = racerIdx % m_racerData.size();
            auto &racerVehicle = templates[roster[racerIdx]];
            if (!racerVehicle) {
                try { racerVehicle = CarLoader::LoadCar(player->assetData.tag, roster[racerIdx]); }
                catch (std::exception const &error) {
                    LOG(WARNING) << "Cannot load opponent " << roster[racerIdx] << ": " << error.what()
                                 << "; substituting " << player->assetData.id;
                    racerVehicle = player;
                }
            }
            if (player->physicsModel == PhysicsModel::NFS3_PC) {
                try {
                    auto const &size = racerVehicle->assetData.metadata.nfs3ModelHalfSize;
                    auto const body = NFS3::PrepareBody(racerVehicle->assetData.physicsData.mass, {size.x, size.y, size.z});
                    (void)NFS3::ParametersFromCarp(racerVehicle->assetData.physicsData,
                        NFS3::Transmission::Automatic, body.inverseYawInertia);
                } catch (std::exception const &error) {
                    // A mod may contain CARP values outside the original model's
                    // domain. Keep the field on one model using the valid player car.
                    LOG(WARNING) << "Opponent " << roster[racerIdx] << " cannot use NFS3 physics: " << error.what()
                                 << "; substituting " << player->assetData.id;
                    racerVehicle = player;
                }
            }
            LOG(INFO) << "Opponent " << racerIdx + 1 << ": " << racerVehicle->assetData.id;
            auto racer{std::make_shared<RacerAgent>(m_racerData[racerDataIdx], racerVehicle, m_currentTrack, racerIdx + 1)};
            physicsManager.RegisterVehicle(racer->vehicle);
            racers.emplace_back(racer);
        }
    }

    void RacerManager::_PlaceStartingGrid() {
        float width = 0, length = 0;
        for (auto const &racer : racers) {
            auto const [low, high] = Utils::GenDimensions(racer->vehicle->carBodyModel.m_vertices);
            width = std::max(width, high.x - low.x);
            length = std::max(length, high.z - low.z);
        }
        auto const grid = BuildStartingGrid(m_currentTrack->Assets().virtualRoad,
                                            static_cast<unsigned>(racers.size()), width, length);
        for (size_t index = 0; index < racers.size(); ++index) {
            // Keep roster/rule indices stable: player is index zero, last on grid.
            auto const &slot = grid[index == 0 ? racers.size() - 1 : index - 1];
            racers[index]->PlaceOnRoad(slot.position, slot.orientation, slot.roadRow);
            if (auto *simulation = racers[index]->vehicle->GetNFS4Simulation()) {
                // The initial crossing starts lap one; it must not complete a lap.
                simulation->state.raceProgress.reverseCrossings = 1;
            }
        }
    }

    void RacerManager::_LoadRacerData(std::string const &jsonPath) {
        std::ifstream file(jsonPath);
        if (!file.is_open()) {
            LOG(WARNING) << "Failed to open racer data file: " << jsonPath;
            return;
        }

        try {
            json racerJson;
            file >> racerJson;

            m_racerData.clear();
            for (auto const &racerEntry : racerJson["racers"]) {
                RacerData racer;
                racer.name = racerEntry.value("name", "Unknown");
                racer.favouriteVehicle = racerEntry.value("favouriteVehicle", "");
                m_racerData.push_back(racer);
            }

            LOG(INFO) << "Loaded " << m_racerData.size() << " racer profiles from " << jsonPath;
        } catch (json::exception const &e) {
            LOG(WARNING) << "Failed to parse racer data JSON: " << e.what();
        }
    }
} // namespace OpenNFS
