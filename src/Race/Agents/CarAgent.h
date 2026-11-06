#pragma once

#include "../../Scene/Track.h"

namespace OpenNFS {
    class Car;

    enum AgentType : uint8_t {
        TRAINING = 0,
        AI,
        PLAYER,
    };

    class CarAgent {
      public:
        CarAgent(AgentType agentType, std::shared_ptr<Car> const &car, std::shared_ptr<Track> const &track);
        virtual ~CarAgent() = default;
        AgentType Type() const {
            return m_agentType;
        }
        void ResetToIndexInTrackblock(int trackBlockIndex, int posIndex, float offset);
        void ResetToVroad(int vroadIndex, float offset);
        void PlaceOnRoad(glm::vec3 position, glm::quat orientation, unsigned roadRow);
        virtual void Simulate(float seconds = 1.f/32) = 0;
        [[nodiscard]] unsigned RoadRow() const { return m_nearestVroadID; }

        std::string name;
        std::shared_ptr<Car> vehicle;
        uint32_t m_nearestTrackblockID = 0;

      protected:
        void _UpdateRoadLocation();
        void _UpdateTrackblockFromRoad();

        std::shared_ptr<Track> m_track;
        AgentType m_agentType;
        uint32_t m_nearestVroadID = 0;
        bool m_hasRoadLocation = false;
    };
} // namespace OpenNFS
