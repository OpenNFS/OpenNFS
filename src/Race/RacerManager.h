#pragma once

#include "../Physics/PhysicsManager.h"
#include "../Race/Agents/PlayerAgent.h"
#include "../Race/Agents/RacerAgent.h"
#include "../Scene/Track.h"
#include "NFS4/AIRaceSimulation.h"
#include "NFS4/RaceRules.h"

#include <unordered_set>
#include <vector>

namespace OpenNFS {
    class RacerManager {
      public:
        explicit RacerManager(std::shared_ptr<PlayerAgent> const &playerAgent, PhysicsManager &physicsManager,
                              std::shared_ptr<Track> const &track);
        ~RacerManager();
        RacerManager(RacerManager const &) = delete;
        RacerManager &operator=(RacerManager const &) = delete;
        void Simulate(bool enabled = true, float seconds = 1.f/32);
        void SetHighStakesDecisionPolicy(NFS4::AIRaceSimulation::DecisionPolicy policy) {
            if (!m_nfs4Race || !policy) throw std::invalid_argument("High Stakes decision policy requires an active HS race");
            m_nfs4Race->decide = std::move(policy);
        }
        [[nodiscard]] std::vector<uint32_t> GetRacerResidentTrackblocks() const;
        [[nodiscard]] std::optional<RaceStanding> PlayerStanding() const {
            return m_nfs4Rules ? std::optional{m_nfs4Rules->Standing(0)} : std::nullopt;
        }
        [[nodiscard]] std::optional<RaceStanding> Standing(unsigned index) const {
            return m_nfs4Rules ? std::optional{m_nfs4Rules->Standing(index)} : std::nullopt;
        }
        [[nodiscard]] std::vector<int> LapTicks(unsigned index) const {
            return m_nfs4Rules ? m_nfs4Rules->LapTicks(index) : std::vector<int>{};
        }

        std::vector<std::shared_ptr<CarAgent>> racers;

      private:
        void _InitialisePlayerVehicle(std::shared_ptr<PlayerAgent> const &playerAgent, PhysicsManager &physicsManager);
        void _SpawnRacers(PhysicsManager &physicsManager);
        void _PlaceStartingGrid();
        void _LoadRacerData(std::string const &jsonPath);

        PhysicsManager &m_physicsManager; // Outlives this manager and its callbacks.
        bool m_simulationEnabled{true};
        std::shared_ptr<Track> m_currentTrack;
        std::vector<RacerData> m_racerData;
        std::unique_ptr<NFS4::AIRaceSimulation> m_nfs4Race;
        std::unique_ptr<NFS4::RaceRules> m_nfs4Rules;
    };
} // namespace OpenNFS
