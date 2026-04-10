#include "../../src/Physics/NFS4/NFS4CarpAdapter.h"
#include <Shared/CARP/PhysicsData.h>
#include <iostream>
#include <limits>

namespace {
    void Require(bool condition, char const *message) {
        if (!condition) throw std::runtime_error(message);
    }
}

int main(int argc, char **argv) {
    try {
        using namespace OpenNFS::NFS4;
        LibOpenNFS::Shared::CarpFile carp;
        if (argc > 1) {
            if (!LibOpenNFS::Shared::CarpFile::Load(argv[1], carp)) throw std::runtime_error("Cannot load CARP");
        } else {
            carp.mass = 1500;
            carp.torqueCurve.assign(21, 300);
            carp.numberOfGearsManual = carp.numberOfGearsAutomatic = 7;
            carp.velocityToRpmRatioManual = {-150, 0, 150, 110, 80, 60, 45, 0};
            carp.velocityToRpmRatioAutomatic = {-150, 0, 160, 120, 90, 65, 50, 0};
            carp.gearEfficiencyManual.assign(8, .9f);
            carp.gearEfficiencyAutomatic.assign(8, .8f);
            carp.shiftBlipInRpm.assign(8, 250);
            carp.brakeBlipInRpm.assign(8, 150);
            carp.brakeIncreasingCurve.assign(8, 24.5f);
            carp.brakeDecreasingCurve.assign(8, 32.5f);
            carp.maximumVelocityOfCar = 90;
            carp.lateralAccelerationGripMultiplier = 3.5f;
            carp.understeerGradient = 1.2f;
            carp.turningCircleRadius = 11;
            carp.wheelBase = 2.5f;
            carp.suspensionStiffness = 1.1f;
            std::array const sections{&carp.aiAcc0AccelerationTable,&carp.aiAcc1AccelerationTable,
                &carp.aiAcc2AccelerationTable,&carp.aiAcc3AccelerationTable,&carp.aiAcc4AccelerationTable,
                &carp.aiAcc5AccelerationTable,&carp.aiAcc6AccelerationTable,&carp.aiAcc7AccelerationTable};
            for (unsigned section=0;section<sections.size();++section)
                for (unsigned sample=0;sample<14;++sample) sections[section]->push_back(float(section*14+sample));
        }
        auto const data = LibOpenNFS::Shared::ToPhysicsData(carp);
        auto const manual = ParametersFromCarp(data);
        auto const automatic = ParametersFromCarp(data, {Transmission::Automatic});
        auto const ai=AIParametersFromCarp(data);
        auto const aiController=AIControllerFromCarp(data);
        Require(aiController.forces.driving.acceleration.accelerationBySpeed==ai.acceleration.accelerationBySpeed &&
                aiController.gears.rpmPerSpeed==ai.gears.rpmPerSpeed &&
                aiController.forces.driving.understeerGradient==data.understeerGradient &&
                aiController.driving.turningCircleRadius==data.turningCircleRadius,
                "AI controller combines CARP acceleration, transmission and cornering parameters");
        auto const automaticAI=AIParametersFromCarp(data,Transmission::Automatic);
        std::array const sections{&carp.aiAcc0AccelerationTable,&carp.aiAcc1AccelerationTable,
            &carp.aiAcc2AccelerationTable,&carp.aiAcc3AccelerationTable,&carp.aiAcc4AccelerationTable,
            &carp.aiAcc5AccelerationTable,&carp.aiAcc6AccelerationTable,&carp.aiAcc7AccelerationTable};
        for (unsigned section=0;section<sections.size();++section)
            for (unsigned sample=0;sample<14;++sample)
                Require(ai.acceleration.accelerationBySpeed[section*14+sample]==sections[section]->at(sample),
                        "AI curve must concatenate all eight CARP sections without resampling");
        Require(ai.gears.rpmPerSpeed[2]==carp.velocityToRpmRatioManual[2] &&
                automaticAI.gears.rpmPerSpeed[2]==carp.velocityToRpmRatioAutomatic[2],
                "AI transmission retains original manual and automatic ratios");
        Require(ai.acceleration.maximumSpeed==carp.maximumVelocityOfCar &&
                ai.brakeStrength==carp.maximumBrakingDeceleration,
                "AI retains the stock speed and brake strength");
        auto const &p = manual.handling.vehicle;
        Require(p.tires.lateralGripMultiplier == carp.lateralAccelerationGripMultiplier &&
                    p.tires.understeerGradient == carp.understeerGradient && p.bodyMass == carp.mass,
                "body mass, lateral grip and understeer must remain separate CARP fields");
        Require(p.turningCircleRadius == carp.turningCircleRadius &&
                    manual.road.landing.suspensionStiffness == carp.suspensionStiffness,
                "original turning radius and suspension must not use Bullet tuning");
        Require(p.powertrain.spoilerFunctionType == int(carp.spoilerFunctionType) &&
                    p.input.brakeRise[0] == carp.brakeIncreasingCurve[0],
                "spoiler behavior and fractional brake curves must survive adaptation");
        Require(p.input.gears.rpmPerSpeed[2] == carp.velocityToRpmRatioManual[2] &&
                    automatic.handling.vehicle.input.gears.rpmPerSpeed[2] == carp.velocityToRpmRatioAutomatic[2],
                "transmission must select its own original ratio table");
        Require(std::isfinite(p.powertrain.dragCoefficient) && p.powertrain.dragCoefficient > 0,
                "real car must yield finite positive derived drag");
        auto broken = data;
        broken.aiAcc7AccelerationTable.pop_back();
        bool rejectedAI=false;
        try { (void)AIParametersFromCarp(broken); } catch (std::invalid_argument const &) { rejectedAI=true; }
        Require(rejectedAI,"truncated AI curves must not silently become zero acceleration");
        broken=data;
        broken.aiAcc3AccelerationTable[4]=std::numeric_limits<float>::infinity();
        rejectedAI=false;
        try { (void)AIParametersFromCarp(broken); } catch (std::invalid_argument const &) { rejectedAI=true; }
        Require(rejectedAI,"nonfinite AI curve samples must be rejected");
        broken=data;
        broken.brakeIncreasingCurve.pop_back();
        bool rejected = false;
        try { (void)ParametersFromCarp(broken); } catch (std::invalid_argument const &) { rejected = true; }
        Require(rejected, "incomplete CARP tables must be rejected");
        broken = data;
        broken.frontBiasBrakeRatio = 1;
        Require(ParametersFromCarp(broken).handling.vehicle.brakeFrontFraction == .75f,
                "original initialization clamps front brake bias");
        std::cout << "NFS4 CARP adapter passed; mass=" << p.bodyMass << " lateralGrip=" << p.tires.lateralGripMultiplier
                  << " understeer=" << p.tires.understeerGradient << " drag=" << p.powertrain.dragCoefficient << '\n';
        return 0;
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
