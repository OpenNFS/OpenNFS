#include "../../src/Physics/VehiclePlacement.h"
#include <BulletCollision/BroadphaseCollision/btDbvtBroadphase.h>
#include <BulletCollision/CollisionDispatch/btDefaultCollisionConfiguration.h>
#include <BulletCollision/CollisionDispatch/btCollisionDispatcher.h>
#include <BulletCollision/CollisionShapes/btBoxShape.h>
#include <cmath>
#include <iostream>
#include <stdexcept>

int main() {
    try {
        btDefaultCollisionConfiguration configuration;
        btCollisionDispatcher dispatcher(&configuration);
        btDbvtBroadphase broadphase;
        btCollisionWorld world(&dispatcher, &broadphase, &configuration);
        btBoxShape roadShape({20, .1f, 20}), carShape({1, 1, 2});
        btCollisionObject road, car;
        road.setCollisionShape(&roadShape);
        car.setCollisionShape(&carShape);
        world.addCollisionObject(&road, COL_TRACK, COL_RAY);
        world.addCollisionObject(&car, COL_CAR, COL_RAY);
        for (float angle : {0.f, .15f, -.3f}) {
            btQuaternion rotation({0, 0, 1}, angle);
            btVector3 const up = quatRotate(rotation, {0, 1, 0});
            road.setWorldTransform(btTransform(rotation, -up * .1f));
            // A car at the marker must not intercept the track-only query.
            car.setWorldTransform(btTransform(rotation, up * .3f));
            world.updateAabbs();
            for (float clearance : {.25f, .6f, 1.2f}) {
                auto position = OpenNFS::GroundedVehiclePosition(world, up * .1f, up, clearance);
                if (!position || (*position - up * clearance).length() > .001f)
                    throw std::runtime_error("Vehicle was not placed above the road plane");
            }
        }
        if (OpenNFS::GroundedVehiclePosition(world, {0, 10, 0}, {0, 1, 0}, .6f))
            throw std::runtime_error("Placement searched beyond the local road level");
        world.removeCollisionObject(&car);
        world.removeCollisionObject(&road);
        if (OpenNFS::GroundedVehiclePosition(world, {0, 0, 0}, {0, 1, 0}, .6f))
            throw std::runtime_error("Missing road must preserve the caller's fallback");
        std::cout << "Flat and banked spawn placement, vehicle exclusion and missing-road checks passed\n";
    } catch (std::exception const &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
