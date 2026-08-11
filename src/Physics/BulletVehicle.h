#pragma once
#include "BulletDrivetrain.h"
#include <BulletDynamics/Vehicle/btRaycastVehicle.h>

namespace OpenNFS {
    class BulletVehicle : public btRaycastVehicle {
      public:
        BulletVehicle(btVehicleTuning const &tuning, btRigidBody *body, btVehicleRaycaster *raycaster,
                      LibOpenNFS::Car::PhysicsData const &data, bool automatic)
            : btRaycastVehicle(tuning, body, raycaster), drivetrain(data, automatic) {}

        void updateVehicle(btScalar seconds) override {
            if (drivetrain.HasPerformanceData()) {
                float const speed = getRigidBody()->getLinearVelocity().dot(getRigidBody()->getWorldTransform().getBasis().getColumn(2));
                output = drivetrain.Step(speed, throttle, brake, handbrake, requestedGear, seconds);
                for (int wheel = 0; wheel < getNumWheels() && wheel < 4; ++wheel) {
                    applyEngineForce(output.engineForce[wheel], wheel);
                    setBrake(output.brakeImpulse[wheel], wheel);
                }
            }
            btRaycastVehicle::updateVehicle(seconds);
        }

        BulletDrivetrain drivetrain;
        BulletDrivetrain::Output output;
        float throttle{}, brake{};
        bool handbrake{};
        int requestedGear{1};
    };
}
