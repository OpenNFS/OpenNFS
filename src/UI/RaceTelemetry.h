#pragma once

namespace OpenNFS {
    class Car;
    // Presentation units and gear numbering are independent of the physics backend.
    struct RaceTelemetry {
        float speedMetresPerSecond{};
        int rpm{}, redlineRpm{}, gear{}; // Reverse=-1, neutral=0, first=1.
        bool hasPowertrain{};
    };
    RaceTelemetry ReadRaceTelemetry(Car const &car);
}
