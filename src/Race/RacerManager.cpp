#include "RacerManager.h"

#include <fstream>
#include <json/json.hpp>

#include "../Loaders/CarLoader.h"
#include "Agents/RacerAgent.h"
#include "NFS4/AIRaceAssets.h"
#include "OpponentRoster.h"
#include <map>
#include "../Physics/NFS4/NFS4CarpAdapter.h"
#include "../Physics/NFS4/NFS4TrackAdapter.h"

using json = nlohmann::json;

namespace OpenNFS {
    RacerManager::RacerManager(std::shared_ptr<PlayerAgent> const &playerAgent, PhysicsManager &physicsManager,
                               std::shared_ptr<Track> const &track)
        : m_currentTrack(track) {
        this->_LoadRacerData(RACER_NAME_PATH);
        this->_InitialisePlayerVehicle(playerAgent, physicsManager);
        this->_SpawnRacers(physicsManager);
        if (playerAgent->vehicle->GetNFS4Simulation()) {
            m_nfs4Rules = std::make_unique<NFS4::RaceRules>(2);
            auto const &collision = *track->nfs4Collision;
            auto const roads = NFS4::RoadsFromTrack(collision);
            // Reproducible startup state from the original image's separate AI
            // generator (0x005b2c44/48); race seed selection remains external.
            constexpr NFS4::AILaunchRandom initialLaunchRandom{0xf874af01u,1};
            m_nfs4Race = std::make_unique<NFS4::AIRaceSimulation>(
                NFS4::RaceProfileFromTrack(collision.forwardSpeed,roads,false),
                NFS4::RaceProfileFromTrack(collision.reverseSpeed,roads,true),initialLaunchRandom);
            int const trackIndex = NFS4::OriginalTrackIndex(track->name);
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

    void RacerManager::Simulate() const {
        for (auto &racer : racers) {
            racer->Simulate();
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

    // Reset player character to start and add the player vehicle into the list of racers
    void RacerManager::_InitialisePlayerVehicle(std::shared_ptr<PlayerAgent> const &playerAgent, PhysicsManager &physicsManager) {
        physicsManager.RegisterVehicle(playerAgent->vehicle);
        playerAgent->ResetToIndexInTrackblock(0, 0, 0.f);
        racers.emplace_back(playerAgent);
    }

    // Spawn racers onto the track along Vroad positions at alternating offsets
    void RacerManager::_SpawnRacers(PhysicsManager &physicsManager) {
        if (Config::get().nRacers == 0)
            return;

        // Fallback to default racer data if loading failed
        if (m_racerData.empty()) {
            LOG(WARNING) << "No racer data loaded, using default racer";
            m_racerData.push_back({"Unknown Racer", ""});
        }

        auto const &player = racers.front()->vehicle;
        auto const catalog = LoadOpponentCatalog(player->assetData.tag);
        auto const roster = SelectOpponentRoster(catalog, player->assetData.id, Config::get().opponents, Config::get().nRacers);
        std::map<std::string, std::shared_ptr<Car>> templates;
        templates[player->assetData.id] = player;
        float racerSpawnOffset{-0.25f};
        for (uint32_t racerIdx = 0; racerIdx < Config::get().nRacers; ++racerIdx) {
            uint32_t const racerDataIdx = racerIdx % m_racerData.size();
            auto &racerVehicle = templates[roster[racerIdx]];
            if (!racerVehicle) racerVehicle = CarLoader::LoadCar(player->assetData.tag, roster[racerIdx]);
            LOG(INFO) << "Opponent " << racerIdx + 1 << ": " << roster[racerIdx];
            auto racer{std::make_shared<RacerAgent>(m_racerData[racerDataIdx], racerVehicle, m_currentTrack)};
            physicsManager.RegisterVehicle(racer->vehicle);
            racer->ResetToIndexInTrackblock(0, static_cast<int>(racerIdx + 1), racerSpawnOffset);
            racerSpawnOffset = -racerSpawnOffset;
            racers.emplace_back(racer);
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
