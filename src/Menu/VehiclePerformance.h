#pragma once

#include <Entities/Car.h>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace OpenNFS {
    struct VehiclePerformance {
        std::vector<std::string> lines;
        std::vector<float> torque;
        std::string torqueAxis;
    };

    inline VehiclePerformance DescribePerformance(LibOpenNFS::Car const &car, bool metric) {
        VehiclePerformance result;
        auto const &data = car.physicsData;
        if ((car.tag != NFSVersion::NFS_3 && car.tag != NFSVersion::NFS_4) || data.torqueCurve.empty()) {
            result.lines = {"Performance data unavailable"};
            return result;
        }
        auto number = [](float value, int precision = 0) {
            if (!std::isfinite(value))
                return std::string("Unavailable");
            std::ostringstream text;
            text << std::fixed << std::setprecision(precision) << value;
            return text.str();
        };
        constexpr float metresPerSecondToKmh = 3.6f;
        constexpr float metresPerSecondToMph = 2.2369363f;
        constexpr float standardGravity = 9.80665f;
        float const speedFactor = metric ? metresPerSecondToKmh : metresPerSecondToMph;
        std::string const speedUnit = metric ? " km/h" : " mph";
        result.lines = {"Mass  " + number(data.mass) + " kg",
                        "Configured top speed  " + number(data.maximumVelocityOfCar * speedFactor) + speedUnit,
                        "Redline  " + std::to_string(data.engineRedlineInRpm) + " rpm",
                        "Braking limit  " + number(data.maximumBrakingDeceleration / standardGravity, 2) + " g",
                        "Lateral grip multiplier  " + number(data.lateralAccelerationGripMultiplier, 2),
                        "Front drive share  " + number(data.frontDriveRatio * 100.f) + "%"};
        auto const &curve = data.torqueCurve;
        bool const valid = std::all_of(curve.begin(), curve.end(), [](float value) { return std::isfinite(value) && value >= 0.f; });
        if (valid && curve.size() >= 2) {
            float const peak = *std::max_element(curve.begin(), curve.end());
            if (peak > 0.f) {
                result.torque = curve;
                for (auto &sample : result.torque)
                    sample /= peak;
                unsigned const sampleSpacingRpm = car.tag == NFSVersion::NFS_3 ? 256 : 500;
                result.lines.push_back("Peak torque  " + number(peak, 1) + " (game units)");
                result.torqueAxis = "0 - " + std::to_string((curve.size() - 1) * sampleSpacingRpm) + " rpm";
            }
        }
        if (result.torque.empty())
            result.lines.push_back("Torque curve unavailable");
        return result;
    }
} // namespace OpenNFS
