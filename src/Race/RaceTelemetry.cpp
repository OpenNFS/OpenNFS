#include "RaceTelemetry.h"
#include "../Physics/Car.h"
#include "../Physics/BulletVehicle.h"
#include "../Physics/NFS3/NFS3Simulation.h"
#include <cmath>
#include <algorithm>

namespace OpenNFS {
    RaceTelemetry ReadRaceTelemetry(Car const &car) { return car.Telemetry(); }

    RaceTelemetry Car::Telemetry() const {
        auto const &car = *this;
        RaceTelemetry result;
        result.speedMetresPerSecond = std::abs(car.GetSpeedKmHour()) / 3.6f;
        result.throttle = std::clamp(car.vehicleState.throttlePedal, 0.f, 1.f);
        result.redlineRpm = car.assetData.physicsData.engineRedlineInRpm;
        if (auto const *simulation = car.GetNFS4Simulation()) {
            auto const &handling = simulation->state.handling;
            // The original HUD reads longitudinal speed, rather than planar speed.
            result.speedMetresPerSecond = std::min(std::abs(handling.localVelocity.z),
                                                  car.assetData.physicsData.maximumVelocityOfCar);
            result.rpm = handling.powertrain.rpm;
            result.gear = int(handling.input.gears.gear) - 1;
            result.hasPowertrain = true;
        } else if (auto const *simulation = car.GetNFS3Simulation()) {
            result.rpm = simulation->State().powertrain.rpm;
            result.throttle = simulation->State().inputs.throttle / 255.f;
            result.airborneTicks = simulation->CollisionState().airborne;
            result.gear = int(simulation->State().powertrain.gear) - 1;
            result.hasPowertrain = true;
        } else if (auto const *vehicle = dynamic_cast<BulletVehicle const *>(car.GetVehicle());
                   vehicle && vehicle->drivetrain.HasPerformanceData()) {
            result.rpm = static_cast<int>(vehicle->output.rpm);
            result.gear = vehicle->output.gear - 1;
            result.hasPowertrain = true;
        }
        return result;
    }
}
