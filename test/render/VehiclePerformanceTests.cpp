#include "../../src/Menu/VehiclePerformance.h"
#include <iostream>
#include <limits>
int main() {
    try {
        LibOpenNFS::Car car(LibOpenNFS::Car::MetaData(), NFSVersion::NFS_3, "fixture");
        auto require = [](bool valid) {
            if (!valid)
                throw std::runtime_error("Performance summary mismatch");
        };
        require(OpenNFS::DescribePerformance(car, true).torque.empty());
        car.physicsData.torqueCurveRpmStep = 256;
        car.physicsData.torqueCurve = {0, 100, 200, 100};
        car.physicsData.maximumVelocityOfCar = 100;
        car.physicsData.maximumBrakingDeceleration = 9.80665f;
        auto metric = OpenNFS::DescribePerformance(car, true);
        require(metric.lines[1] == "Configured top speed  360 km/h");
        require(metric.lines[3] == "Braking limit  1.00 g");
        require(metric.torque == std::vector<float>({0, .5f, 1, .5f}));
        require(metric.torqueAxis == "0 - 768 rpm");
        car.tag = NFSVersion::NFS_4;
        car.physicsData.torqueCurveRpmStep = 500;
        require(OpenNFS::DescribePerformance(car, true).torqueAxis == "0 - 1500 rpm");
        require(OpenNFS::DescribePerformance(car, false).lines[1] == "Configured top speed  224 mph");
        car.physicsData.torqueCurve[1] = std::numeric_limits<float>::quiet_NaN();
        require(OpenNFS::DescribePerformance(car, true).torque.empty());
        car.tag = NFSVersion::NFS_2;
        car.physicsData.torqueCurve = {0, 100, 200, 100};
        car.physicsData.torqueCurveRpmStep = 256;
        require(OpenNFS::DescribePerformance(car, true).torqueAxis == "0 - 768 rpm");
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
