#include "../../src/Physics/NFS3/NFS3Handling.h"
#include "../../src/Physics/NFS3/NFS3Powertrain.h"
#include "../../src/Physics/NFS3/NFS3TireModel.h"
#include "../../src/Physics/NFS3/NFS3Dynamics.h"
#include "../../src/Physics/NFS3/NFS3VehicleStep.h"
#include "../../src/Physics/NFS3/NFS3RigidBody.h"
#include "../../src/Physics/NFS3/NFS3RoadResponse.h"
#include "../../src/Physics/NFS3/NFS3RoadGeometry.h"
#include "../../src/Physics/NFS3/NFS3VehicleCollision.h"
#include "../../src/Physics/NFS3/NFS3Simulation.h"
#include <algorithm>

using namespace OpenNFS::NFS3;
#ifdef _WIN32
#define EXPORT extern "C" __declspec(dllexport)
#else
#define EXPORT extern "C"
#endif
EXPORT float torque(float const *values, int rpm) {
    TorqueCurve curve;
    std::copy_n(values, curve.size(), curve.begin());
    return TorqueAtRPM(curve, rpm);
}
EXPORT void vehicleCollision(CollisionVehicle *first, CollisionVehicle *second) { ResolveVehicleCollision(*first, *second); }
EXPORT Simulation *simulationCreate(VehicleParameters const *parameters, Vector3 const *half, Vector3 const *position,
                                    Matrix3 const *basis, FixedVector3 const *centers, RoadPolygon const *polygons,
                                    unsigned rowCount, unsigned perRow, float ceilingHeight, Vector3 const *obstacle, bool includeCountdown) {
    auto rows = std::make_shared<std::vector<RoadRow>>(rowCount);
    auto objects = std::make_shared<std::vector<TrackObstacle>>();
    if (obstacle) objects->push_back({*obstacle, 1, 0, std::make_shared<bool>(false)});
    for (unsigned i = 0; i < rowCount; ++i) {
        (*rows)[i].center = centers[i];
        (*rows)[i].frame = {127.0f / 128.0f, 0, 0, 0, 127.0f / 128.0f, 0, 0, 0, 127.0f / 128.0f};
        (*rows)[i].leftLimit = (*rows)[i].rightLimit = 1000;
        (*rows)[i].obstacles = objects;
        if (ceilingHeight > 0) {
            (*rows)[i].ceilingHeight = ceilingHeight;
            (*rows)[i].wallFlags = 0x22;
        }
        (*rows)[i].polygons.assign(polygons + i * perRow, polygons + (i + 1) * perRow);
    }
    auto *simulation = new Simulation(*parameters, PrepareBody(parameters->powertrain.mass, *half), rows, includeCountdown);
    simulation->Reset(*position, *basis);
    return simulation;
}
EXPORT void simulationDestroy(Simulation *simulation) { delete simulation; }
EXPORT void simulationTick(Simulation *simulation, DriverInput const *input, int gear, int handbrake,
                           VehicleState *state, Vector3 *position, Matrix3 *basis, int *airborne) {
    simulation->Tick(*input,gear,handbrake != 0);
    *state=simulation->State(); *position=simulation->Position(); *basis=simulation->Basis(); *airborne=simulation->Airborne();
}
EXPORT float trackObject(CollisionVehicle *body, Vector3 const *point, float radius, unsigned type, float clearance, float speed) {
    TrackObstacle const object{*point,radius,static_cast<std::uint8_t>(type),std::make_shared<bool>(false)};
    return ResolveTrackObjects(body->position,body->motion,body->basis,body->halfExtents,body->mass,body->inverseMass,
                               body->rotationInertia,body->airborne != 0,clearance,speed,{&object,1});
}
EXPORT void queryRoad(Vector3 const *position, FixedVector3 const *centers, RoadPolygon const *polygons,
                       unsigned rowCount, unsigned perRow, unsigned previousRow, int previousPolygon,
                       unsigned *resultRow, int *resultPolygon) {
    std::vector<RoadRow> rows(rowCount);
    for (unsigned i = 0; i < rowCount; ++i) {
        rows[i].center = centers[i];
        rows[i].polygons.assign(polygons + i * perRow, polygons + (i + 1) * perRow);
    }
    RoadContact previous;
    previous.row = previousRow;
    previous.polygon = previousPolygon;
    auto result = QueryRoad(*position, rows, previous);
    *resultRow = static_cast<unsigned>(result.row);
    *resultPolygon = result.polygon;
}
EXPORT float slip(float x, float z) { return SlipRatio(x, z); }
EXPORT void surfaceProbes(Vector3 const *position, Vector3 const *velocity, Matrix3 const *basis, Vector3 const *half,
                          FixedVector3 const *centers, RoadPolygon const *polygons, unsigned rowCount, unsigned perRow,
                          unsigned row, int *resultRows, int *resultPolygons) {
    std::vector<RoadRow> rows(rowCount);
    for (unsigned i = 0; i < rowCount; ++i) {
        rows[i].center = centers[i];
        rows[i].polygons.assign(polygons + i * perRow, polygons + (i + 1) * perRow);
    }
    auto const points = TireSurfaceProbePoints(*position, *velocity, *basis, *half);
    for (unsigned i = 0; i < 4; ++i) {
        RoadContact seed;
        seed.row = row;
        auto const hit = QueryRoad(points[i], rows, seed);
        resultRows[i] = static_cast<int>(hit.row);
        resultPolygons[i] = hit.polygon;
    }
}
EXPORT int roadCeiling(Vector3 const *position, FixedVector3 const *center, Vector3 const *right, unsigned flags) {
    RoadRow row;
    row.center = *center;
    row.frame[0] = right->x; row.frame[1] = right->y; row.frame[2] = right->z;
    row.wallFlags = static_cast<std::uint8_t>(flags);
    return HasRoadCeiling(*position, row);
}
EXPORT void roadBounds(Vector3 *position, Matrix3 const *basis, Vector3 const *half, FixedVector3 const *center,
                       Vector3 const *right, unsigned flags, float leftLimit, float rightLimit) {
    RoadRow row;
    row.center = *center;
    row.frame[0] = right->x; row.frame[1] = right->y; row.frame[2] = right->z;
    row.wallFlags = static_cast<std::uint8_t>(flags);
    row.leftLimit = leftLimit; row.rightLimit = rightLimit;
    ConstrainRoadBounds(*position, *basis, *half, row);
}
EXPORT float roadWalls(Vector3 *position, MotionState *motion, Matrix3 const *basis, Vector3 const *half,
    FixedVector3 const *centers, RoadPolygon const *polygons, unsigned rowCount, unsigned perRow,
    unsigned row, int polygon, int airborne, float mass, float inverseMass, float inertia) {
    std::vector<RoadRow> rows(rowCount);
    for (unsigned i = 0; i < rowCount; ++i) {
        rows[i].center = centers[i];
        rows[i].polygons.assign(polygons + i * perRow, polygons + (i + 1) * perRow);
    }
    RoadContact source;
    source.row = row;
    source.polygon = polygon;
    source.onPolygon = true;
    return ResolveRoadWalls(*position, *motion, *basis, *half, source, rows, airborne != 0, mass, inverseMass, inertia);
}
EXPORT float planar(float x, float z) { return SignedPlanarSpeed(x, z); }
EXPORT float steering(int input, float z, float slip, float acceleration, int handbrake, int airborne) {
    return SteeringTurns(input, z, slip, acceleration, handbrake != 0, airborne != 0);
}
EXPORT float tire(float factor, int weather, int special) { return TireGripLoss(factor, static_cast<Weather>(weather), special != 0); }
EXPORT float lateral(float v) { return DampLateralVelocity(v); }
EXPORT float handbrake(float v, int enabled, int gear, int weather) {
    return DampHandbrakeVelocity(v, enabled != 0, gear, static_cast<Weather>(weather));
}
EXPORT float transfer(float value, int wheelspin, int weather) {
    return DampLoadTransfer(value, wheelspin != 0, static_cast<Weather>(weather));
}
EXPORT void inputs(InputState *state, InputParameters const *parameters, int throttle, int brake, int steering) {
    StepInputs(*state, *parameters, static_cast<std::uint8_t>(throttle), static_cast<std::uint8_t>(brake), steering);
}
EXPORT void inputsRaceState(InputState *state, InputParameters const *parameters, int throttle, int brake, int steering, bool running) {
    StepInputs(*state, *parameters, static_cast<std::uint8_t>(throttle), static_cast<std::uint8_t>(brake), steering, running);
}
EXPORT void gearRequestRaceState(PowertrainParameters const *p, PowertrainDerived const *d, PowertrainState *s,
                                float speed, bool automatic, int tick, bool running) {
    ApplyGearRequest(*p, *d, *s, speed, automatic, tick, running);
}
EXPORT void prepare(PowertrainParameters const *parameters, PowertrainDerived *derived) {
    *derived = PreparePowertrain(*parameters);
}
EXPORT void automatic(PowertrainParameters const *p, PowertrainDerived const *d, PowertrainState *s,
                      float speed, float slip, float throttle) {
    (void)SelectAutomaticGear(*p, *d, *s, speed, slip, throttle);
}
EXPORT float powertrain(PowertrainParameters const *parameters, PowertrainDerived const *derived,
                        PowertrainState *state, PowertrainEnvironment const *environment) {
    return StepPowertrain(*parameters, *derived, *state, *environment);
}
EXPORT float powertrainAutomatic(PowertrainParameters const *parameters, PowertrainDerived const *derived,
                                 PowertrainState *state, PowertrainEnvironment const *environment) {
    return StepPowertrain(*parameters, *derived, *state, *environment, true);
}
EXPORT void gearRequest(PowertrainParameters const *parameters, PowertrainDerived const *derived,
                        PowertrainState *state, float speed, bool automatic, int tick) {
    ApplyGearRequest(*parameters, *derived, *state, speed, automatic, tick);
}
EXPORT void wheel(WheelForces *wheel, TireState *state, TireEnvironment const *environment) {
    ModelWheel(*wheel, *state, *environment);
}
EXPORT float handbrakeScale(int ticks) { return HandbrakeLateralScale(ticks); }
EXPORT float collisionImpulse(MotionState *s, Vector3 *impulse, Vector3 *lever, float mass, float inverseMass, float inertia, float scale) {
    return ApplyCollisionImpulse(*s, *impulse, *lever, mass, inverseMass, inertia, scale);
}
EXPORT void integratePosition(Vector3 *p, Vector3 const *v) { IntegratePosition(*p, *v); }
EXPORT void wheelContactPoints(Vector3 const *p, Matrix3 const *b, Vector3 const *n, Vector3 const *half,
                               float alignment, float clearance, float height, std::array<Vector3, 4> *out) {
    *out = WheelContactPoints(*p, *b, *n, *half, alignment, clearance, height);
}
EXPORT void normalizeFixed(FixedVector3 *v) { NormalizeFixed(*v); }
EXPORT void blendRoadFrames(Matrix3 const *a, Matrix3 const *b, float fraction, Matrix3 *out) { *out = BlendRoadFrames(*a, *b, fraction); }
EXPORT void overturned(MotionState *s, Matrix3 const *b, Vector3 const *n, float alignment, float clearance, int airborne) {
    DampOverturnedBody(*s, *b, *n, alignment, clearance, airborne != 0);
}
EXPORT void aerodynamics(MotionState *motion, Matrix3 const *body, float alignment, float speed, float downforce,
                          int airborne, int player, int traffic) {
    ApplyBodyAerodynamics(*motion, *body, alignment, speed, downforce, airborne != 0, player != 0, traffic != 0);
}
EXPORT float boxClearance(Vector3 const *p, Matrix3 const *b, Vector3 const *half, Vector3 const *point, Vector3 const *normal) {
    return BoxPlaneClearance(*p, *b, *half, *point, *normal);
}
EXPORT float roadHeight(Vector3 const *p, Matrix3 const *b, Vector3 const *point) { return RoadHeight(*p, *b, *point); }
EXPORT void rotationIncrement(Vector3 const *turns, float *accumulator, Matrix3 *result) { *result = RotationIncrement(*turns, *accumulator); }
EXPORT void orthonormalize(Matrix3 *basis) { Orthonormalize(*basis); }
EXPORT void orientation(Matrix3 *basis, Vector3 const *angular, float *accumulator, std::uint8_t *ticks) {
    IntegrateOrientation(*basis, *angular, *accumulator, *ticks);
}
EXPORT void roadBasis(Matrix3 const *body, Vector3 const *normal, float alignment, int player, Matrix3 *result) {
    *result = BuildRoadBasis(*body, *normal, alignment, player != 0);
}
EXPORT float pointContact(Vector3 *position, MotionState *motion, Matrix3 const *basis, Vector3 const *contact,
                           Vector3 const *point, Vector3 const *normal, float mass, float inverseMass, float inertia) {
    return ResolvePointContact(*position, *motion, *basis, *contact, *point, *normal, mass, inverseMass, inertia);
}
EXPORT float bodyPlane(Vector3 *position, MotionState *motion, Matrix3 const *basis, Vector3 const *half,
                        Vector3 const *point, Vector3 const *normal, float mass, float inverseMass, float inertia,
                        int airborne, float threshold) {
    return ResolveBodyPlane(*position, *motion, *basis, *half, *point, *normal, mass, inverseMass, inertia, airborne != 0, threshold);
}
EXPORT void vehicleStep(VehicleParameters const *p, PowertrainDerived const *d, VehicleState *s,
                        VehicleEnvironment const *e, DriverInput const *i, std::array<WheelForces, 4> *w) {
    StepHandling(*p, *d, *s, *e, *i, w);
}
EXPORT void motion(int stage, MotionState *s, MotionEnvironment const *e) {
    switch (stage) {
    case 0: DampNearStop(*s, *e); break;
    case 1: StopBurnoutTranslation(*s, *e); break;
    case 2: DampNeutralMotion(*s, *e); break;
    case 3: DampTurningCircle(*s, *e); break;
    }
}
EXPORT float yawDemand(float mass, float inverseInertia, float yaw, float speed, int gear, int airborne) {
    return YawDemand(mass, inverseInertia, yaw, speed, gear, airborne != 0);
}
EXPORT void roadGrip(unsigned surface, float normal, float velocity, float downforce, int weather,
                     int assisted, int cheat, RoadGrip *result) {
    *result = CalculateRoadGrip({surface, surface, surface, surface}, normal, velocity, downforce,
                               static_cast<Weather>(weather), assisted != 0, cheat != 0);
}
