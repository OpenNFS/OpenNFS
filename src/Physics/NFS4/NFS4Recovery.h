#pragma once

#include "NFS4RoadResponse.h"
#include <span>

namespace OpenNFS::NFS4 {
    // 0x0041cce0 / 0x0041cc00. Lane numbering is centered between 6 and 7;
    // the available-lane mask uses reversed bit order and one padding bit.
    [[nodiscard]] int RoadLane(RoadRow const &row, float lateralOffset);
    [[nodiscard]] bool RoadLaneAvailable(RoadRow const &row, int lane);
    // 0x0041e0d0. Convert a lane to lateral distance, honoring the edge margin.
    [[nodiscard]] float RoadLaneOffset(RoadRow const &row, int lane, float edgeMargin);

    struct RecoveryOccupant {
        unsigned row{};
        int lane{};
        bool active{true}, self{};
    };
    // 0x00448870. Racing cars and traffic share the same row/lane exclusion.
    // Vertical offset is intentionally absent: this eligibility query uses only
    // the candidate's lateral and longitudinal displacement along the road.
    [[nodiscard]] bool RecoveryPositionClear(RoadScene const &scene, unsigned row,
        float lateralOffset, float longitudinalOffset, std::span<RecoveryOccupant const> occupants);

    struct RecoverySearchParameters {
        bool reverseSearch{}, reversePlacement{};
        Vector3 firstRowOffset{};
        float fallbackLateralOffset{};
    };
    struct RecoveryPosition {
        unsigned row{};
        Vector3 offset{};
        bool reversed{}, fallback{};
    };
    // 0x00448c20, stopping before body placement. Search direction follows the
    // race; special vehicle modes can independently reverse the placed body.
    [[nodiscard]] RecoveryPosition FindRecoveryPosition(RoadScene const &scene, unsigned initialRow,
        RecoverySearchParameters const &parameters, std::span<RecoveryOccupant const> occupants);

    // 0x004f4590. Places the body and refreshes road state; it intentionally
    // leaves velocity, damage and other vehicle caches to the reset callback.
    void PlaceRecoveryBody(RoadBodyState &body, RoadPreparationState &prepared, RoadStepState &road,
        RoadScene const &scene, RecoveryPosition const &placement, bool active, bool weatherEnabled, int trackWeather);

    struct RolloverRecoveryConditions {
        bool playerVehicle{}, hasRoadPolygon{};
        unsigned polygonSurface{1}, bodySurface{1};
        std::uint16_t airborneTicks{};
        std::uint8_t throttle{};
        bool forceNetworkReset{}, disableAutomaticReset{}, remoteResetSuppressed{}, shortPlayerDelay{};
    };

    // 0x00449160, through the decision to call 0x00448e60. Updates angular
    // damping and countdown, returning true when the reset search is requested.
    // The caller must perform that search; this does not teleport the vehicle.
    [[nodiscard]] bool UpdateRolloverRecovery(int &countdown, RoadBodyState &body,
                                              RolloverRecoveryConditions const &conditions);
}
