#include <Shared/CARP/PhysicsData.h>
#include "NFS3CarpAdapter.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

int main() {
    auto const path = std::filesystem::current_path() / "nfs3-synthetic-carp.txt";
    try {
        {
            std::ofstream file(path, std::ios::binary);
            file << "Serial Number(0)\r\n16\r\nMass(2)\r\n1625\r\nGears(3)\r\n7\r\n"
                    "Torque(10)\r\n";
            for (int i = 0; i < 41; ++i) file << (i ? "," : "") << 100 + i;
            file << "\r\nRPM ratios(7)\r\n-224,0,244,160,118,93,72,0\r\n"
                    "Efficiency(9)\r\n0.8,0,0.98,0.94,0.8,0.9,1.1,0\r\n"
                    "Automatic ratios(76)\r\n-225,0,245,161,119,94,73,0\r\n"
                    "Automatic gears(75)\r\n7\r\nAutomatic efficiency(78)\r\n0.7,0,0.9,0.9,0.8,0.8,1,0\r\n"
                    "Shift blips(5)\r\n0,0,250,250,200,150,100,100\r\nBrake blips(6)\r\n0,0,270,250,200,150,100,100\r\n"
                    "Minimum RPM(12)\r\n1000\r\nRedline RPM(13)\r\n7300\r\nMaximum velocity(14)\r\n93\r\n"
                    "Brake curve(22)\r\n64,32,16,8,4,2,1,1\r\n"
                    "Brake release(23)\r\n32,32,32,32,32,32,32,32\r\nLateral grip(30)\r\n3.5\r\n"
                    "Front grip(25)\r\n0.47\r\nTurn in(28)\r\n18\r\n"
                    "Top speed(15)\r\n93\r\nSuspension(64)\r\n1.2\r\n";
        }
        LibOpenNFS::Shared::CarpFile carp;
        if (!LibOpenNFS::Shared::CarpFile::Load(path.string(), carp)) throw std::runtime_error("CARP load failed");
        auto const physics = LibOpenNFS::Shared::ToPhysicsData(carp);
        auto const manual = OpenNFS::NFS3::ParametersFromCarp(physics, OpenNFS::NFS3::Transmission::Manual, 0.0005f);
        auto const automatic = OpenNFS::NFS3::ParametersFromCarp(physics, OpenNFS::NFS3::Transmission::Automatic, 0.0005f);
        if (manual.automatic || !automatic.automatic || manual.powertrain.torque[40] != 140 || manual.powertrain.velocityToRPM[2] != 244 ||
            automatic.powertrain.velocityToRPM[2] != 245 || automatic.powertrain.efficiency[2] != 0.9f ||
            manual.powertrain.maximumVelocity != 93 || manual.inputs.brakeDecrease[7] != 32) {
            throw std::runtime_error("NFS3 parameter adapter changed original data");
        }
        auto incomplete = physics;
        incomplete.torqueCurve.resize(21);
        bool rejected = false;
        try { (void)OpenNFS::NFS3::ParametersFromCarp(incomplete, OpenNFS::NFS3::Transmission::Manual, 0.0005f); }
        catch (std::invalid_argument const &) { rejected = true; }
        if (!rejected) throw std::runtime_error("Truncated torque curve was accepted");
        if (physics.torqueCurve.size() != 41 || physics.torqueCurve.back() != 140 ||
            physics.velocityToRpmRatioManual.at(2) != 244 || physics.velocityToRpmRatioAutomatic.at(2) != 245 ||
            physics.gearEfficiencyManual.at(6) != 1.1f || physics.brakeIncreasingCurve.at(2) != 16 ||
            physics.frontGripBias != 0.47f || physics.turnInRamp != 18 || physics.mass != 1625 ||
            physics.serialNumber != 16 || physics.numberOfGearsManual != 7 ||
            physics.maxSpeed != 93 * 3.6f || physics.suspensionStiffness != 1.2f * 750) {
            throw std::runtime_error("CARP handling data was lost or changed during conversion");
        }
        std::filesystem::remove(path);
        std::cout << "NFS3 CARP data preservation passed\n";
    } catch (std::exception const &error) {
        std::filesystem::remove(path);
        std::cerr << error.what() << '\n';
        return 1;
    }
}
