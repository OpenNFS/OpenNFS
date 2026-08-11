#include "../../src/Physics/BulletVehicle.h"
#include <btBulletDynamicsCommon.h>
#include <NFS2/PerformanceData.h>
#include <iostream>
#include <stdexcept>

using namespace OpenNFS;
void Require(bool value, char const *message) { if (!value) throw std::runtime_error(message); }
void Near(float value, float expected, float tolerance = .01f) {
    Require(std::abs(value - expected) <= tolerance, "Unexpected drivetrain output");
}

float Drive(LibOpenNFS::Car::PhysicsData const &data, float step, bool brake) {
    btDefaultCollisionConfiguration configuration;
    btCollisionDispatcher dispatcher(&configuration);
    btDbvtBroadphase broadphase;
    btSequentialImpulseConstraintSolver solver;
    btDiscreteDynamicsWorld world(&dispatcher, &broadphase, &solver, &configuration);
    world.setGravity({0, -9.81f, 0});
    btStaticPlaneShape plane({0, 1, 0}, 0);
    btRigidBody ground(0, nullptr, &plane);
    world.addRigidBody(&ground);
    btBoxShape shape({.8f, .3f, 1.7f});
    btVector3 inertia;
    shape.calculateLocalInertia(data.mass, inertia);
    btRigidBody body(data.mass, nullptr, &shape, inertia);
    body.setActivationState(DISABLE_DEACTIVATION);
    btTransform transform;
    transform.setIdentity(); transform.setOrigin({0, 1, 0}); body.setWorldTransform(transform);
    world.addRigidBody(&body);
    btDefaultVehicleRaycaster raycaster(&world);
    btRaycastVehicle::btVehicleTuning tuning;
    BulletVehicle vehicle(tuning, &body, &raycaster, data, true);
    vehicle.setCoordinateSystem(0, 1, 2);
    for (int wheel = 0; wheel < 4; ++wheel) {
        auto &info = vehicle.addWheel({wheel % 2 ? -.8f : .8f, -.3f, wheel < 2 ? 1.1f : -1.1f},
                                     {0, -1, 0}, {-1, 0, 0}, .3f, .4f, tuning, wheel < 2);
        info.m_frictionSlip = 4;
        info.m_rollInfluence = .04f;
    }
    world.addVehicle(&vehicle);
    for (int i = 0; i < int(2 / step); ++i) world.stepSimulation(step, 0);
    vehicle.requestedGear = 2;
    vehicle.throttle = brake ? 0.f : 1.f;
    vehicle.brake = brake ? 1.f : 0.f;
    if (brake) body.setLinearVelocity({0, 0, 20});
    for (int i = 0; i < int(1 / step); ++i) world.stepSimulation(step, 0);
    float const speed = body.getLinearVelocity().z();
    Require(std::isfinite(speed), "Nonfinite Bullet speed");
    world.removeVehicle(&vehicle); world.removeRigidBody(&body); world.removeRigidBody(&ground);
    return speed;
}

int main(int argc, char **argv) {
    try {
        LibOpenNFS::Car::PhysicsData data;
        data.mass = 1000; data.engineRedlineInRpm = 8000;
        data.numberOfGearsManual = data.numberOfGearsAutomatic = 4;
        data.velocityToRpmRatioManual = data.velocityToRpmRatioAutomatic = {-100, 0, 100, 50};
        data.gearEfficiencyManual = data.gearEfficiencyAutomatic = {1, 0, 1, 1};
        data.torqueCurve.assign(41, 100);
        data.torqueCurveRpmStep = 256;
        data.frontDriveRatio = .25f;
        BulletDrivetrain manual(data, false);
        auto result = manual.Step(20, 1, 0, false, 2, 1.f / 60);
        Near(result.rpm, 2000);
        Near(result.engineForce[0], 130.8997f);
        Near(result.engineForce[2], 392.6991f);
        Near(manual.Step(0, 1, 0, false, 1, .01f).engineForce[0], 0);
        Require(manual.Step(0, 1, 0, false, 0, .01f).engineForce[0] < 0, "Reverse did not reverse torque");
        Near(manual.Step(80, 1, 0, false, 2, .01f).engineForce[0], 0);
        result = manual.Step(20, 1, 1, false, 2, 1.f / 60);
        Near(result.brakeImpulse[0], 50); Near(result.brakeImpulse[2], 100.f / 3);
        Near(result.engineForce[0], 0);
        auto halfStep = manual.Step(20, 0, 1, false, 2, 1.f / 120);
        Near(halfStep.brakeImpulse[0] * 2, result.brakeImpulse[0]);
        result = manual.Step(20, 0, 0, true, 2, .01f);
        Near(result.brakeImpulse[0], 0); Near(result.brakeImpulse[2], 50);
        BulletDrivetrain automatic(data, true);
        Require(automatic.Step(75, 1, 0, false, 2, .01f).gear == 3, "Automatic failed to upshift");
        Require(automatic.Step(10, 1, 0, false, 2, .01f).gear == 2, "Automatic failed to downshift");
        data.torqueCurve[7] = 200; data.torqueCurve[8] = 400;
        result = manual.Step(19.2f, 1, 0, false, 2, .01f);
        Near(result.engineForce[0], 392.6991f);
        data.torqueCurve.assign(41, 100);
        float const driven = Drive(data, 1.f / 60, false);
        float const stopped60 = Drive(data, 1.f / 60, true), stopped120 = Drive(data, 1.f / 120, true);
        Require(driven > .5f, "Drivetrain did not move the Bullet vehicle");
        Require(stopped60 < 15 && stopped120 < 15, "Brakes did not decelerate the Bullet vehicle");
        Near(stopped60, stopped120, .5f);
        std::cout << "Bullet acceleration: " << driven << " m/s; braking 60/120 Hz: " << stopped60 << "/" << stopped120 << " m/s\n";
        if (argc == 2) {
            auto real = LibOpenNFS::NFS2::LoadPerformanceData(argv[1]);
            Require(bool(real), "Failed to load installed performance data");
            float const speed = Drive(*real, 1.f / 60, false);
            Require(speed > .5f, "Installed performance data did not drive the vehicle");
            std::cout << "Installed car acceleration: " << speed << " m/s after one second\n";
        }
    } catch (std::exception const &error) { std::cerr << error.what() << '\n'; return 1; }
}
