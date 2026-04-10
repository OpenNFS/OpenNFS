#pragma once

#include "AIDriverCaches.h"
#include "AIRaceDecision.h"
#include "RaceVehicleOrder.h"

namespace OpenNFS::NFS4 {
    struct AIRaceProfile {
        std::vector<float> offsets;
        std::vector<std::uint8_t> lanes, speeds;
        bool disabled{};
        [[nodiscard]] AIRoadProfile Road() const { return {offsets,lanes,disabled}; }
    };

    struct AIRaceDriver {
        SimulationVehicle *vehicle{}; // Borrowed; registration order and lifetime must remain stable.
        std::optional<AIControllerParameters> handling; // Empty selects normal player handling.
        AIControllerState controller;
        // Race rules supply field counts, finishing position, driver traits,
        // catch-up and pursuit state. The adapter refreshes physical inputs.
        AIRaceDecisionParameters decision;
        AIDriverCaches caches;
        AIRecoveryConditions recovery;
        bool priority{}, typeTwo{};
    };

    // Race ownership and scheduling adapter for the recovered ordinary-race
    // pipeline. Pursuit/state-machine policy is supplied separately. Enhanced
    // drivers can replace decisions without changing original physical handling.
    class AIRaceSimulation {
      public:
        using DecisionPolicy = std::function<decltype(DecideAIRace)>;
        AIRaceSimulation(AIRaceProfile forward, AIRaceProfile reverse, AILaunchRandom launchRandom);
        std::size_t Register(SimulationVehicle &vehicle, std::optional<AIControllerParameters> handling = {},
                             AIRaceDecisionParameters decision = {});
        AIRaceDriver &Driver(std::size_t index) { return m_drivers.at(index); }
        [[nodiscard]] SimulationCallbacks Callbacks(); // Captures this; must not outlive this object.
        DecisionPolicy decide = DecideAIRace;
        std::vector<AIPlacedHazard> placedHazards;
        std::vector<AIMovingHazard> movingHazards;
        std::vector<AIPhysicalObstacle> physicalObstacles;

      private:
        void Prepare(std::span<SimulationVehicle *const> vehicles, RoadScene const &road, SimulationContext const &context);
        DriverCommand Drive(SimulationVehicle const &vehicle, SimulationContext const &context);
        bool Handle(SimulationVehicle &vehicle, RoadScene const &road, SimulationContext const &context,
                    VehicleHandlingState &handling);
        std::size_t Index(SimulationVehicle const &vehicle) const;
        AIRaceProfile const &Profile(bool reversed) const { return reversed ? m_reverse : m_forward; }
        AIRaceProfile m_forward, m_reverse;
        AILaunchRandom m_launchRandom;
        std::vector<AIRaceDriver> m_drivers;
        std::vector<AIRaceVehicleSnapshot> m_snapshot;
        std::vector<RaceOrderVehicle> m_orderVehicles;
        std::vector<unsigned> m_roadOrder, m_progressOrder;
        RoadScene const *m_road{};
    };
}
