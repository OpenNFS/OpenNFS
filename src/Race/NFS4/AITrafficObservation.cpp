#include "AITrafficObservation.h"
#include "../../Physics/Shared/OriginalFloat.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace OpenNFS::NFS4 {
    AITrafficObservation ObserveAITraffic(std::span<AIObservedVehicle const> vehicles,
        std::size_t self, unsigned rowCount, float roadSpeed, bool oppositeDirection, bool reversedRace) {
        if (self >= vehicles.size() || rowCount == 0 || rowCount > unsigned(std::numeric_limits<int>::max()))
            throw std::invalid_argument("NFS4 AI traffic observation requires a valid vehicle and track");
        constexpr float kObservationSeconds = 2;
        constexpr double kRowsPerDistance = 13.0/60;
        constexpr int kMinimumSearchRows = 10;
        float const distance = ClassicPhysics::MultiplyOriginalConstant(roadSpeed*kObservationSeconds,kRowsPerDistance);
        if (!std::isfinite(distance) || distance >= float(std::numeric_limits<int>::max()) || distance < 0)
            throw std::invalid_argument("NFS4 AI road speed is outside the observation range");
        AITrafficObservation result;
        result.searchRows = std::max(kMinimumSearchRows,int(distance)); // Original truncation, not nearest-even.
        for (auto &neighbor : result.ahead) neighbor.rowDistance=result.searchRows;
        for (auto &neighbor : result.behind) neighbor.rowDistance=-result.searchRows;
        auto const &observer=vehicles[self];
        if (observer.row >= rowCount) throw std::out_of_range("NFS4 AI observer row is outside the track");
        for (std::size_t index=0;index<vehicles.size();++index) {
            auto const &vehicle=vehicles[index];
            if (index==self || !vehicle.active) continue;
            if (vehicle.row >= rowCount) throw std::out_of_range("NFS4 AI observed row is outside the track");
            // 0x0041c9c0 keeps the sign at exactly half a track in either direction.
            int rowDistance=int(vehicle.row)-int(observer.row);
            int const halfTrack=int(rowCount/2);
            if (rowDistance > halfTrack) rowDistance-=int(rowCount);
            else if (rowDistance < -halfTrack) rowDistance+=int(rowCount);
            if (oppositeDirection != reversedRace) rowDistance=-rowDistance;
            if (std::abs(rowDistance) > result.searchRows) continue;
            int const center=vehicle.lanes.center-observer.lanes.center+1;
            int const first=vehicle.lanes.left==vehicle.lanes.right ? center : vehicle.lanes.left-observer.lanes.center+1;
            int const last=vehicle.lanes.left==vehicle.lanes.right ? center : vehicle.lanes.right-observer.lanes.center+1;
            for (int lane=std::max(0,first);lane<=std::min(2,last);++lane) {
                auto &neighbor=rowDistance < 0 ? result.behind[lane] : result.ahead[lane];
                bool const nearer=rowDistance < 0 ? rowDistance > neighbor.rowDistance : rowDistance < neighbor.rowDistance;
                if (!nearer) continue; // Equal distances retain the first observed vehicle.
                neighbor={index,rowDistance,lane==center};
                // This is latched, even if a later non-priority car replaces it.
                if (rowDistance < 0 && vehicle.priority) result.priorityBehind=true;
            }
        }
        return result;
    }
}
