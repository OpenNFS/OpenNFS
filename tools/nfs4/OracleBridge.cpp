#include "../../src/Physics/NFS4/NFS4Handling.h"
#include "../../src/Physics/NFS4/NFS4RigidBody.h"
#include "../../src/Physics/NFS4/NFS4RoadResponse.h"
#include "../../src/Physics/NFS4/NFS4RoadGeometry.h"
#include "../../src/Physics/NFS4/NFS4TireForces.h"
#include "../../src/Physics/NFS4/NFS4Powertrain.h"
#include <algorithm>
#include "../../src/Physics/NFS4/NFS4Schedule.h"
#include "../../src/Physics/NFS4/NFS4Simulation.h"
#include "../../src/Physics/NFS4/NFS4Animation.h"
#include "../../src/Physics/NFS4/NFS4Recovery.h"

#ifdef _WIN32
#define EXPORT extern "C" __declspec(dllexport)
#else
#define EXPORT extern "C"
#endif

EXPORT void takeoffRotation(float *data) {
    using namespace OpenNFS::NFS4;
    auto vector = [&](unsigned offset) { return Vector3{data[offset], data[offset+1], data[offset+2]}; };
    auto angular = vector(0), local = vector(3);
    Matrix3 basis;
    std::copy_n(data+6,9,basis.begin());
    ApplyTakeoffRotation(angular,local,basis,vector(15),vector(18),vector(21),data[24]!=0,data[25],data[26]!=0);
    data[0]=angular.x; data[1]=angular.y; data[2]=angular.z;
    data[3]=local.x; data[4]=local.y; data[5]=local.z;
}

EXPORT int rolloverRecovery(float *data) {
    using namespace OpenNFS::NFS4;
    int countdown = int(data[0]);
    RoadBodyState body;
    body.angularVelocity = {data[1],data[2],data[3]};
    body.normalInBody.y = data[4]; body.clearance = data[5];
    body.velocity.y = data[6]; body.planarSpeed = data[7];
    RolloverRecoveryConditions c;
    c.playerVehicle=data[8]!=0; c.hasRoadPolygon=data[9]!=0;
    c.polygonSurface=unsigned(data[10]); c.bodySurface=unsigned(data[11]);
    c.airborneTicks=std::uint16_t(data[12]); c.throttle=std::uint8_t(data[13]);
    c.forceNetworkReset=data[14]!=0; c.disableAutomaticReset=data[15]!=0;
    c.remoteResetSuppressed=data[16]!=0; c.shortPlayerDelay=data[17]!=0;
    bool const requested = UpdateRolloverRecovery(countdown,body,c);
    data[0]=float(countdown); data[1]=body.angularVelocity.x; data[2]=body.angularVelocity.y; data[3]=body.angularVelocity.z;
    return requested;
}

EXPORT int roadLane(float leftWidth, float rightWidth, float lateralOffset) {
    OpenNFS::NFS4::RoadRow row;
    row.leftLaneWidth=leftWidth; row.rightLaneWidth=rightWidth;
    return OpenNFS::NFS4::RoadLane(row,lateralOffset);
}

EXPORT float roadLaneOffset(float const *data) {
    OpenNFS::NFS4::RoadRow row;
    row.leftLaneWidth=data[0]; row.rightLaneWidth=data[1];
    row.leftLaneCount=int(data[2]); row.rightLaneCount=int(data[3]);
    row.leftWall=data[4]; row.rightWall=data[5];
    return OpenNFS::NFS4::RoadLaneOffset(row,int(data[6]),data[7]);
}

EXPORT int roadLaneAvailable(unsigned mask, int lane) {
    OpenNFS::NFS4::RoadRow row;
    row.laneMask=mask;
    return OpenNFS::NFS4::RoadLaneAvailable(row,lane);
}

EXPORT int sampleAnimation(int const *data,unsigned count,unsigned delay,int tick,int oneShot,float *out) {
    using namespace OpenNFS::NFS4;
    std::vector<AnimationKeyframe> frames(count);
    for(unsigned i=0;i<count;++i) {
        for(unsigned axis=0;axis<3;++axis) frames[i].position[axis]=data[i*7+axis];
        for(unsigned axis=0;axis<4;++axis) frames[i].orientation[axis]=std::int16_t(data[i*7+3+axis]);
    }
    AnimationPose pose{{out[0],out[1],out[2]}};
    std::copy_n(out+3,9,pose.basis.begin());
    bool const result=SampleAnimation(frames,delay,tick,oneShot!=0,pose);
    out[0]=pose.position.x; out[1]=pose.position.y; out[2]=pose.position.z;
    std::copy(pose.basis.begin(),pose.basis.end(),out+3);
    return result;
}

EXPORT float tireGripLoss(float tune,int weather,int enabled) {
    return OpenNFS::NFS4::TireGripLoss(tune,weather,enabled!=0);
}
EXPORT float maximumTireSlip(float tune,int enabled) {
    return OpenNFS::NFS4::MaximumTireSlip(tune,enabled!=0);
}

EXPORT void calibratePowertrain(float *d) {
    std::array<float,8> ratios,efficiency;
    OpenNFS::NFS4::TorqueCurve torque;
    std::copy_n(d+6,8,ratios.begin()); std::copy_n(d+14,8,efficiency.begin());
    std::copy_n(d+22,21,torque.begin());
    auto const result=OpenNFS::NFS4::CalibratePowertrain(int(d[0]),int(d[1]),d[2],d[3],ratios,efficiency,torque,d[4]!=0,d[5]);
    std::copy(result.speedPerRPM.begin(),result.speedPerRPM.end(),d+43);
    std::copy(result.torqueMultiplier.begin(),result.torqueMultiplier.end(),d+51);
    std::copy(result.inverseRedlineSpeed.begin(),result.inverseRedlineSpeed.end(),d+59);
    d[67]=result.dragCoefficient;
}

EXPORT unsigned scheduleTrace(int const *registrations,unsigned count,unsigned ticks,unsigned *trace) {
    OpenNFS::NFS4::PhysicsSchedule schedule;
    unsigned written=0;
    for(unsigned i=0;i<count;++i) {
        auto rate=registrations[i*3]==0 ? OpenNFS::NFS4::UpdateRate::Handling32Hz : OpenNFS::NFS4::UpdateRate::Motion64Hz;
        int const id=registrations[i*3+2];
        schedule.Add(rate,registrations[i*3+1],id<0 ? OpenNFS::NFS4::PhysicsSchedule::Callback{} :
            OpenNFS::NFS4::PhysicsSchedule::Callback{[&,id](std::uint32_t tick) { trace[written++]=(tick<<16)|unsigned(id); }});
    }
    for(unsigned tick=0;tick<ticks;++tick) schedule.RunTick(tick);
    return written;
}

EXPORT float torque(float const *samples, int rpm, float damage, int mode) {
    OpenNFS::NFS4::TorqueCurve curve;
    std::copy_n(samples, curve.size(), curve.begin());
    return OpenNFS::NFS4::TorqueAtRPM(curve, rpm, damage, mode);
}
EXPORT float slip(float x, float z) { return OpenNFS::NFS4::SlipRatio(x, z); }
EXPORT void shiftGear(float *data, int automatic) {
    using namespace OpenNFS::NFS4;
    GearState state{static_cast<std::uint8_t>(data[0]),static_cast<std::uint8_t>(data[1]),data[2]!=0,static_cast<std::uint16_t>(data[3])};
    GearParameters p;
    p.gearCount=static_cast<int>(data[4]); p.redlineRPM=static_cast<int>(data[5]); p.shiftDelay=static_cast<std::uint16_t>(data[6]);
    p.maximumSpeed=data[7]; p.speed=data[8]; p.throttle=data[9]; p.slip=data[10];
    std::copy_n(data+11,8,p.rpmPerSpeed.begin()); std::copy_n(data+19,8,p.speedPerRPM.begin());
    if (automatic) (void)ShiftAutomatically(state,p); else LimitManualGear(state,p);
    data[0]=state.gear; data[1]=state.previousGear; data[2]=state.downshift; data[3]=state.shiftTicks;
}
EXPORT float handbrakeGrip(int ticks) { return OpenNFS::NFS4::HandbrakeGripMultiplier(ticks); }
EXPORT void motionCorrection(float *data, unsigned mode) {
    using namespace OpenNFS::NFS4;
    Vector3 velocity{data[0],data[1],data[2]}, angular{data[3],data[4],data[5]}, local{data[6],data[7],data[8]};
    MotionCorrectionParameters p;
    p.gear=static_cast<unsigned>(data[10]); p.throttleInput=static_cast<unsigned>(data[11]); p.brakeInput=static_cast<unsigned>(data[12]);
    p.steering=static_cast<int>(data[13]); p.airborne=data[14]!=0; p.throttle=data[15]; p.brake=data[16];
    p.forwardVelocity=local.z; p.slip=data[17]; p.turningCircleRadius=data[18]; p.forwardGravity=data[19];
    if (mode==0) StopAtFullLock(velocity,p);
    else if (mode==1) DampCoasting(velocity,angular,p);
    else if (mode==2) DampNeutral(velocity,angular,p);
    else DampYaw(velocity,data[9],local,p);
    data[0]=velocity.x; data[1]=velocity.y; data[2]=velocity.z;
    data[3]=angular.x; data[4]=angular.y; data[5]=angular.z;
}
static void TireBuffer(float *data, int mode) {
    using namespace OpenNFS::NFS4;
    TireForce wheel;
    wheel.gripLimit=data[0]; wheel.lateralForce=data[1]; wheel.longitudinalForce=data[2]; wheel.front=data[3]!=0;
    TireParameters p;
    p.weather=static_cast<int>(data[4]); p.raceTick=static_cast<int>(data[5]);
    p.assistedGrip=data[6]!=0; p.tuningEnabled=data[7]!=0; p.gear=static_cast<unsigned>(data[8]);
    p.wheelspin=static_cast<int>(data[9]); p.rpm=static_cast<int>(data[10]); p.redlineRPM=static_cast<int>(data[11]);
    p.gripLoss=data[12]; p.gearingTune=data[13]; p.maximumSlip=data[14]; p.forwardVelocity=data[15];
    p.slipRatio=data[16]; p.surfaceGrip=data[17]; p.throttle=data[18];
    if (mode!=0) {
        wheel.downforce=data[20]; wheel.lateralVelocity=data[21]; wheel.forwardVelocity=data[22];
        wheel.longitudinalDemand=data[2];
        TireState state{data[24],data[25],static_cast<int>(data[23]),static_cast<int>(data[26])};
        if (mode==1) ResolveLockedTire(wheel,p,state);
        else {
            wheel.steeringTurns=data[27]; wheel.verticalVelocity=data[35]; wheel.verticalForce=data[36];
            p.handbrake=data[28]!=0; p.antiLockBrakes=data[29]!=0; p.steering=static_cast<int>(data[30]);
            p.lateralGripMultiplier=data[31]; p.minimumSteeringAcceleration=data[32]; p.understeerGradient=data[33]; p.planarSpeed=data[34];
            CalculateTireForce(wheel,p,state);
            data[21]=wheel.lateralVelocity; data[22]=wheel.forwardVelocity; data[36]=wheel.verticalForce;
            data[37]=wheel.longitudinalDemand; data[23]=static_cast<float>(state.handbrakeTicks);
        }
        data[24]=state.frontSlip; data[25]=state.rearSlip; data[26]=static_cast<float>(state.slipCounter);
    } else LimitTireForce(wheel,p);
    data[1]=wheel.lateralForce; data[2]=wheel.longitudinalForce; data[19]=wheel.slip;
}
EXPORT void limitTire(float *data) { TireBuffer(data,false); }
EXPORT void lockedTire(float *data) { TireBuffer(data,true); }
EXPORT void tireForce(float *data) { TireBuffer(data,2); }
EXPORT float planar(float x, float z) { return OpenNFS::NFS4::SignedPlanarSpeed(x, z); }
EXPORT float steering(int input, float forward, float slip, float acceleration, int handbrake, int airborne, float const *damage) {
    std::array<float,4> wheels;
    std::copy_n(damage,4,wheels.begin());
    return OpenNFS::NFS4::SteeringTurns(input,forward,slip,acceleration,handbrake!=0,airborne!=0,wheels);
}
EXPORT float yawResistance(float angular, float speed, float mass, float inverseInertia, unsigned gear, int airborne) {
    return OpenNFS::NFS4::YawResistance(angular,speed,mass,inverseInertia,gear,airborne!=0);
}
EXPORT void roadGrip(float *data) {
    using namespace OpenNFS::NFS4;
    RoadGripParameters p;
    for (unsigned i=0;i<4;++i) p.wheelSurfaces[i]=static_cast<int>(data[i]);
    p.bodySurface=static_cast<unsigned>(data[4]); p.airborne=data[5]!=0;
    p.blendSurfaceGrip=data[6]!=0; p.assistedGrip=data[7]!=0; p.gripCheat=data[8]!=0;
    p.adaptiveDownforce=data[9]!=0; p.weather=static_cast<int>(data[10]);
    p.roadNormalY=data[11]; p.forwardVelocity=data[12]; p.downforce=data[13];
    p.aerodynamicDamage=data[14]; p.brake=data[15]; p.aerodynamicBalance=data[16];
    auto const result=CalculateRoadGrip(p);
    std::copy(result.surface.begin(),result.surface.end(),data+17);
    std::copy(result.downforce.begin(),result.downforce.end(),data+21);
    data[16]=result.aerodynamicBalance;
}
EXPORT float longitudinalAcceleration(float force, float mass, float tune, unsigned gear, int weather, int tuning) {
    return OpenNFS::NFS4::LongitudinalAcceleration(force,mass,tune,gear,weather,tuning!=0);
}
EXPORT float lateral(float value) { return OpenNFS::NFS4::DampLateralVelocity(value); }
EXPORT float handbrake(float value, int enabled, int gear, int weather) {
    return OpenNFS::NFS4::DampHandbrakeVelocity(value, enabled != 0, gear, weather);
}
EXPORT float transfer(float value, int wheelspin, int weather) {
    return OpenNFS::NFS4::DampLoadTransfer(value, wheelspin != 0, weather);
}

// Buffer layout: position, velocity, basis[9], angular velocity, road normal,
// half extents, plane point, accumulated turns, normalization countdown.
EXPORT void body(float *data, unsigned frequency) {
    using namespace OpenNFS::NFS4;
    auto vector = [&](unsigned i) { return Vector3{data[i], data[i + 1], data[i + 2]}; };
    auto store = [&](unsigned i, Vector3 const &v) { data[i] = v.x; data[i + 1] = v.y; data[i + 2] = v.z; };
    auto position = vector(0), angular = vector(15);
    Matrix3 basis;
    std::copy_n(data + 6, 9, basis.begin());
    std::uint8_t ticks = static_cast<std::uint8_t>(data[28]);
    IntegratePosition(position, vector(3));
    IntegrateOrientation(basis, angular, data[27], ticks, frequency);
    store(0, position);
    std::copy(basis.begin(), basis.end(), data + 6);
    data[28] = ticks;
    store(29, RoadNormalInBody(basis, vector(18)));
    data[32] = BoxPlaneClearance(position, basis, vector(21), vector(24), vector(18));
    LimitAirborneRotation(angular);
    store(15, angular);
}

// velocity, angular velocity, basis[9], impulse, lever, mass, inverse mass,
// inertia, response scale, strong-impact scale, returned response.
EXPORT void impulse(float *data) {
    using namespace OpenNFS::NFS4;
    auto vector = [&](unsigned i) { return Vector3{data[i], data[i + 1], data[i + 2]}; };
    auto velocity = vector(0), angular = vector(3);
    Matrix3 basis;
    std::copy_n(data + 6, 9, basis.begin());
    data[28] = ApplyCollisionImpulse(velocity, angular, basis, vector(15), vector(18), data[21], data[22],
                                    vector(23), data[26], data[27]);
    data[0] = velocity.x; data[1] = velocity.y; data[2] = velocity.z;
    data[3] = angular.x; data[4] = angular.y; data[5] = angular.z;
}

// position, velocity, angular, basis[9], contact, plane point, normal,
// mass, inverse mass, inertia, body/surface response; impact and approaching.
EXPORT void pointContact(float *data) {
    using namespace OpenNFS::NFS4;
    auto vector = [&](unsigned i) { return Vector3{data[i], data[i + 1], data[i + 2]}; };
    auto position = vector(0), velocity = vector(3), angular = vector(6);
    Matrix3 basis;
    std::copy_n(data + 9, 9, basis.begin());
    auto const result = ResolvePointContact(position, velocity, angular, basis, vector(18), vector(21), vector(24),
        data[27], data[28], vector(29), data[32], data[33]);
    data[0] = position.x; data[1] = position.y; data[2] = position.z;
    data[3] = velocity.x; data[4] = velocity.y; data[5] = velocity.z;
    data[6] = angular.x; data[7] = angular.y; data[8] = angular.z;
    data[34] = result.impact; data[35] = result.approaching ? 1.0f : 0.0f;
    data[36] = result.impulse.x; data[37] = result.impulse.y; data[38] = result.impulse.z;
}

EXPORT void bodyPlane(float *data) {
    using namespace OpenNFS::NFS4;
    auto vector = [&](unsigned i) { return Vector3{data[i], data[i + 1], data[i + 2]}; };
    auto position = vector(0), velocity = vector(3), angular = vector(6);
    Matrix3 basis;
    std::copy_n(data + 9, 9, basis.begin());
    auto const result = ResolveBodyPlane(position,velocity,angular,basis,vector(18),static_cast<unsigned>(data[39]),
        data[40] != 0,data[41],vector(21),vector(24),data[27],data[28],vector(29),data[32],data[33],data[42]);
    data[0] = position.x; data[1] = position.y; data[2] = position.z;
    data[3] = velocity.x; data[4] = velocity.y; data[5] = velocity.z;
    data[6] = angular.x; data[7] = angular.y; data[8] = angular.z;
    data[34] = result.impact; data[35] = result.approaching ? 1.0f : 0.0f;
    data[36] = result.impulse.x; data[37] = result.impulse.y; data[38] = result.impulse.z;
}

// velocity, basis[9], position, plane point, state fields; output road height.
EXPORT void roadForces(float *data) {
    using namespace OpenNFS::NFS4;
    Vector3 velocity{data[0],data[1],data[2]};
    Matrix3 basis;
    std::copy_n(data+3,9,basis.begin());
    AerodynamicState const state{data[18]!=0,data[19]!=0,data[20]!=0,data[21]!=0,data[22],data[23],data[24],data[25]};
    ApplyAerodynamics(velocity,basis,state);
    data[0]=velocity.x; data[1]=velocity.y; data[2]=velocity.z;
    data[26]=RoadHeight({data[12],data[13],data[14]},basis,{data[15],data[16],data[17]});
}

EXPORT void blendRoadFrames(float const *a,float const *b,float fraction,float *output) {
    OpenNFS::NFS4::Matrix3 first,second;
    std::copy_n(a,9,first.begin()); std::copy_n(b,9,second.begin());
    auto const result=OpenNFS::NFS4::BlendRoadFrames(first,second,fraction);
    std::copy(result.begin(),result.end(),output);
}

EXPORT void wheelContacts(float const *data, float *output) {
    using namespace OpenNFS::NFS4;
    RoadBodyState body;
    body.position = {data[0],data[1],data[2]};
    body.half = {data[3],data[4],data[5]};
    body.normalInBody.y = data[6];
    body.clearance = data[7];
    Matrix3 frame;
    std::copy_n(data+9,9,frame.begin());
    auto const points = WheelContactPoints(body,frame,{data[18],data[19],data[20]},data[8]);
    for (unsigned i = 0; i < points.size(); ++i) {
        output[i*3] = points[i].x;
        output[i*3+1] = points[i].y;
        output[i*3+2] = points[i].z;
    }
}

EXPORT void handlingFrame(float const *basis, float const *normal, float alignment, int player, float *output) {
    OpenNFS::NFS4::Matrix3 body;
    std::copy_n(basis,9,body.begin());
    auto const frame = OpenNFS::NFS4::HandlingFrame(body,{normal[0],normal[1],normal[2]},alignment,player != 0);
    std::copy(frame.begin(),frame.end(),output);
}

// position, velocity, angular, basis, half, plane point, road normal, normal in body,
// inertia, mass, inverse mass, response, shape, airborne, road height, ceiling height;
// polygon present, outside side, polygon vertex, polygon normal; clearance result.
EXPORT void ceilingAndClearance(float *data) {
    using namespace OpenNFS::NFS4;
    auto vector = [&](unsigned i) { return Vector3{data[i],data[i+1],data[i+2]}; };
    RoadBodyState body;
    body.position=vector(0); body.velocity=vector(3); body.angularVelocity=vector(6);
    std::copy_n(data+9,9,body.basis.begin());
    body.half=vector(18); body.normalInBody=vector(27); body.inertia=vector(30);
    body.mass=data[33]; body.inverseMass=data[34]; body.bodyResponse=data[35];
    body.shape=static_cast<unsigned>(data[36]);
    (void)ResolveCeilingContact(body,data[37]!=0,data[38],data[39],vector(21),vector(24));
    RoadScene scene; scene.blocks.resize(1); scene.blocks[0].polygons.resize(1);
    scene.blocks[0].polygons[0].vertices[0]=vector(42);
    RoadContact contact; contact.polygon=data[40]!=0 ? 0 : -1;
    contact.outsideSide=static_cast<unsigned>(data[41]); contact.normal=vector(45);
    data[48]=RoadClearance(body,scene,contact,vector(21),vector(24));
    for (auto [index,v] : {std::pair{0u,body.position},std::pair{3u,body.velocity},std::pair{6u,body.angularVelocity}}) {
        data[index]=v.x; data[index+1]=v.y; data[index+2]=v.z;
    }
}

EXPORT int hasCeiling(float const *data, unsigned left, unsigned right, int polygonCeiling) {
    using namespace OpenNFS::NFS4;
    RoadRow row; row.position={data[3],data[4],data[5]};
    row.basis[0]=data[6]; row.basis[1]=data[7]; row.basis[2]=data[8];
    return HasCeiling({data[0],data[1],data[2]},row,left,right,polygonCeiling!=0);
}

static OpenNFS::NFS4::RoadScene ReadRoadScene(float const *rows,float const *bounds,float const *polygons,
                                            unsigned blocks,unsigned polygonsPerBlock) {
    using namespace OpenNFS::NFS4;
    RoadScene scene;
    for (unsigned i=0;i<blocks*8;++i) scene.rows.push_back({{rows[i*3],rows[i*3+1],rows[i*3+2]}});
    for (unsigned b=0;b<blocks;++b) {
        RoadBlock block;
        block.minimum={bounds[b*6],bounds[b*6+1],bounds[b*6+2]};
        block.maximum={bounds[b*6+3],bounds[b*6+4],bounds[b*6+5]};
        block.rowCount=8;
        for (unsigned p=0;p<polygonsPerBlock;++p) {
            float const *raw=polygons+(b*polygonsPerBlock+p)*23;
            RoadPolygon polygon;
            for (unsigned i=0;i<4;++i) polygon.vertices[i]={raw[i*3],raw[i*3+1],raw[i*3+2]};
            polygon.normal={raw[12],raw[13],raw[14]}; polygon.forward={raw[15],raw[16],raw[17]};
            polygon.minZ=static_cast<std::uint8_t>(raw[18]); polygon.maxZ=static_cast<std::uint8_t>(raw[19]);
            polygon.minX=static_cast<std::uint8_t>(raw[20]); polygon.maxX=static_cast<std::uint8_t>(raw[21]);
            polygon.flags=static_cast<std::uint8_t>(raw[22]);
            block.polygons.push_back(polygon);
        }
        scene.blocks.push_back(block);
    }
    return scene;
}

EXPORT void wheelRoads(float *d,float const *rows,float const *bounds,float const *polygons) {
    using namespace OpenNFS::NFS4;
    auto const scene=ReadRoadScene(rows,bounds,polygons,3,32);
    SimulationState state;
    auto &body=state.collision.body;
    body.position={d[0],d[1],d[2]}; body.velocity={d[3],d[4],d[5]};
    std::copy_n(d+6,9,body.basis.begin()); body.half={d[15],d[16],d[17]};
    state.preparedRoad.contact.row=unsigned(d[18]);
    UpdateWheelRoads(state,scene);
    for(unsigned i=0;i<4;++i) {
        auto const &contact=state.wheelRoads[i]; unsigned const offset=19+7*i;
        d[offset]=float(contact.row); d[offset+1]=float(contact.block); d[offset+2]=float(contact.polygon);
        d[offset+3]=contact.queryPosition.x; d[offset+4]=contact.queryPosition.y; d[offset+5]=contact.queryPosition.z;
        d[offset+6]=state.wheelClearance[i];
    }
}

// position, velocity, angular, body basis[9], road basis[9], half, inertia,
// normal in body, mass, inverse mass, response scales, clearance, speed, shape,
// contact row/block/polygon, two runtime thresholds, impact.
EXPORT void ground(float *d,float const *rows,float const *bounds,float const *polygons) {
    using namespace OpenNFS::NFS4;
    auto const scene=ReadRoadScene(rows,bounds,polygons,3,32);
    auto vector=[&](unsigned i) { return Vector3{d[i],d[i+1],d[i+2]}; };
    RoadBodyState b;
    b.position=vector(0); b.velocity=vector(3); b.angularVelocity=vector(6);
    std::copy_n(d+9,9,b.basis.begin());
    Matrix3 road; std::copy_n(d+18,9,road.begin());
    b.half=vector(27); b.inertia=vector(30); b.normalInBody=vector(33);
    b.mass=d[36]; b.inverseMass=d[37]; b.bodyResponse=d[38]; b.surfaceResponse=d[39];
    b.clearance=d[40]; b.planarSpeed=d[41]; b.shape=static_cast<unsigned>(d[42]);
    RoadContact contact;
    contact.row=static_cast<unsigned>(d[43]); contact.block=static_cast<unsigned>(d[44]); contact.polygon=static_cast<int>(d[45]);
    auto const result=ResolveGroundContact(b,scene,contact,road,d[46],d[47]);
    auto store=[&](unsigned i,Vector3 v) { d[i]=v.x; d[i+1]=v.y; d[i+2]=v.z; };
    store(0,b.position); store(3,b.velocity); store(6,b.angularVelocity);
    d[40]=b.clearance; d[48]=result.impact;
}

EXPORT void airborneContacts(float *data, float const *rows, float const *bounds, float const *polygons) {
    using namespace OpenNFS::NFS4;
    auto const scene = ReadRoadScene(rows, bounds, polygons, 3, 32);
    auto vector = [&](unsigned i) { return Vector3{data[i], data[i + 1], data[i + 2]}; };
    RoadBodyState body;
    body.position = vector(0);
    body.velocity = vector(3);
    body.angularVelocity = vector(6);
    std::copy_n(data + 9, 9, body.basis.begin());
    body.half = vector(27);
    body.inertia = vector(30);
    body.mass = data[36];
    body.inverseMass = data[37];
    body.bodyResponse = data[38];
    body.surfaceResponse = data[39];
    body.shape = static_cast<unsigned>(data[42]);
    RoadContact contact;
    contact.row = static_cast<unsigned>(data[43]);
    contact.block = static_cast<unsigned>(data[44]);
    contact.polygon = static_cast<int>(data[45]);
    auto const result = ResolveAirborneContacts(body, scene, contact);
    auto store = [&](unsigned i, Vector3 v) { data[i] = v.x; data[i + 1] = v.y; data[i + 2] = v.z; };
    store(0, body.position);
    store(3, body.velocity);
    store(6, body.angularVelocity);
    data[48] = result.impact;
    data[49] = result.approaching;
}

EXPORT int supported(float const *data) {
    using namespace OpenNFS::NFS4;
    auto vector = [&](unsigned i) { return Vector3{data[i], data[i + 1], data[i + 2]}; };
    RoadBodyState body;
    body.position = vector(0);
    std::copy_n(data + 3, 9, body.basis.begin());
    body.half = vector(12);
    body.normalInBody = vector(15);
    body.shape = static_cast<unsigned>(data[24]);
    RoadScene scene;
    scene.blocks.resize(1);
    scene.blocks[0].polygons.resize(1);
    scene.blocks[0].polygons[0].vertices[0] = vector(18);
    RoadContact contact;
    contact.polygon = data[26] != 0 ? 0 : -1;
    contact.outsideSide = static_cast<unsigned>(data[27]);
    contact.normal = vector(21);
    return IsBodySupported(body, scene, contact, data[25] != 0);
}

static void RunRoadBuffer(float *data, float const *rows, float const *bounds, float const *polygons, std::uint32_t *seed, bool step) {
    using namespace OpenNFS::NFS4;
    auto scene = ReadRoadScene(rows, bounds, polygons, 3, 32);
    auto vector = [&](unsigned i) { return Vector3{data[i], data[i + 1], data[i + 2]}; };
    auto store = [&](unsigned i, Vector3 v) { data[i] = v.x; data[i + 1] = v.y; data[i + 2] = v.z; };
    RoadBodyState body;
    body.position = vector(0); body.velocity = vector(3); body.angularVelocity = vector(6);
    std::copy_n(data + 9, 9, body.basis.begin());
    Matrix3 road;
    std::copy_n(data + 18, 9, road.begin());
    body.half = vector(27); body.inertia = vector(30); body.normalInBody = vector(33);
    body.mass = data[36]; body.inverseMass = data[37]; body.bodyResponse = data[38]; body.surfaceResponse = data[39];
    body.clearance = data[40]; body.shape = static_cast<unsigned>(data[42]);
    RoadContact contact;
    contact.row = static_cast<unsigned>(data[43]); contact.block = static_cast<unsigned>(data[44]); contact.polygon = static_cast<int>(data[45]);
    if (step && contact.polygon >= 0) {
        auto const &polygon = scene.blocks.at(contact.block).polygons.at(contact.polygon);
        contact.normal=polygon.normal; contact.forward=polygon.forward;
    }
    LandingParameters parameters;
    parameters.vehicle = data[50] != 0; parameters.hasPerformance = data[51] != 0;
    parameters.applySuspensionTuning = data[52] != 0; parameters.supportAssist = data[53] != 0;
    parameters.suspensionStiffness = data[54]; parameters.suspensionTuning = data[55];
    std::copy_n(data + 56, 4, parameters.suspensionDamage.begin());
    parameters.contactSpeedThreshold = data[47]; parameters.surface = static_cast<unsigned>(data[72]);
    LandingState state;
    state.airborneTicks = static_cast<std::uint16_t>(data[60]);
    state.frontYawResponse = data[61]; state.rearYawResponse = data[62];
    state.collision = {data[63], vector(64), vector(67), static_cast<unsigned>(data[70]), static_cast<unsigned>(data[71])};
    BodyOscillationState oscillation{data[74], static_cast<int>(data[75]), data[76], static_cast<int>(data[77])};
    OriginalRandom random{*seed};
    if (!step) {
        bool const settled = ResolveLanding(body, state, parameters, scene, contact, road);
        data[73] = settled;
        if (settled) TriggerSettledOscillation(body.normalInBody.y, state.airborneTicks, oscillation, random);
    } else {
        body.planarSpeed = data[41];
        RoadStepParameters settings;
        settings.active=data[78]!=0; settings.raceStarted=data[79]!=0;
        settings.gravityDisabled=data[80]!=0; settings.reducedGravity=data[81]!=0;
        settings.skipSceneResponse=data[82]!=0; settings.ceilingBlocked=data[83]!=0;
        settings.playerVehicle=data[84]!=0; settings.preserveAirborneHandling=data[85]!=0;
        settings.steepNormalThreshold=data[46]; settings.landing=parameters;
        settings.aerodynamics={parameters.vehicle && parameters.hasPerformance,false,data[86]!=0,data[87]!=0,
                              body.normalInBody.y,body.planarSpeed,data[88],data[89]};
        RoadStepState update;
        update.landing=state; update.oscillation=oscillation;
        std::copy_n(data+90,9,update.handlingFrame.begin());
        update.roadHeight=data[102]; update.roadOffset=data[103]; update.leftRoad=data[104]!=0;
        update.wheelspin=data[105]!=0; update.lateralVelocity=data[106]; update.forwardVelocity=data[107]; update.slip=data[108];
        for (unsigned i=0;i<4;++i) update.wheelContacts[i]=vector(109+i*3);
        auto &row=scene.rows.at(contact.row);
        row.ceilingHeight=data[121]; row.leftType=static_cast<std::uint8_t>(data[122]); row.rightType=static_cast<std::uint8_t>(data[123]);
        StepRoad(body,update,settings,scene,contact,{road,vector(99)},random);
        state=update.landing; oscillation=update.oscillation;
        std::copy(update.handlingFrame.begin(),update.handlingFrame.end(),data+90);
        data[102]=update.roadHeight; data[103]=update.roadOffset; data[104]=update.leftRoad;
        data[105]=update.wheelspin; data[106]=update.lateralVelocity; data[107]=update.forwardVelocity; data[108]=update.slip;
        for (unsigned i=0;i<4;++i) store(109+i*3,update.wheelContacts[i]);
        data[41]=body.planarSpeed;
    }
    *seed = random.state;
    data[74] = oscillation.pitchAmplitude; data[75] = static_cast<float>(oscillation.pitchTicks);
    data[76] = oscillation.rollAmplitude; data[77] = static_cast<float>(oscillation.rollTicks);
    store(0, body.position); store(3, body.velocity); store(6, body.angularVelocity);
    data[40] = body.clearance;
    data[60] = state.airborneTicks; data[61] = state.frontYawResponse; data[62] = state.rearYawResponse;
    data[63] = state.collision.impact; store(64, state.collision.point); store(67, state.collision.impulse);
    data[70] = static_cast<float>(state.collision.flags); data[71] = static_cast<float>(state.collision.otherObject);
}

EXPORT void landing(float *data, float const *rows, float const *bounds, float const *polygons, std::uint32_t *seed) {
    RunRoadBuffer(data,rows,bounds,polygons,seed,false);
}
EXPORT void roadStep(float *data, float const *rows, float const *bounds, float const *polygons, std::uint32_t *seed) {
    RunRoadBuffer(data,rows,bounds,polygons,seed,true);
}

EXPORT void driverInput(float *d) {
    using namespace OpenNFS::NFS4;
    DriverInputState s;
    s.direction={static_cast<std::uint8_t>(d[0]),static_cast<std::uint8_t>(d[1]),
        static_cast<std::uint8_t>(d[2]),static_cast<std::uint8_t>(d[3]),static_cast<std::uint8_t>(d[4]),
        static_cast<std::uint8_t>(d[5]),d[6]!=0,{d[7],d[8],d[9]}};
    s.gears={static_cast<std::uint8_t>(d[3]),static_cast<std::uint8_t>(d[18]),d[19]!=0,static_cast<std::uint16_t>(d[20])};
    s.requestedSteering=int(d[21]); s.steering=int(d[22]); s.handbrake=d[23]!=0;
    s.velocity={d[24],d[25],d[26]}; s.angularVelocity={d[27],d[28],d[29]};
    DriverInputParameters p;
    p.direction={d[10]!=0,d[11]!=0,d[12]!=0,d[13]!=0,int(d[14]),int(d[15]),int(d[16]),int(d[17])};
    p.gears.gearCount=int(d[33]); p.gears.redlineRPM=int(d[34]); p.gears.shiftDelay=static_cast<std::uint16_t>(d[35]);
    p.tuningEnabled=d[36]!=0; p.smoothBrakes=d[37]!=0; p.smoothSteering=d[38]!=0;
    p.airborne=d[39]!=0; p.suppressThrottle=d[40]!=0;
    p.throttleReleaseTune=d[41]; p.steeringRise=d[42]; p.steeringReturn=d[43];
    std::copy_n(d+44,8,p.brakeRise.begin()); std::copy_n(d+52,8,p.brakeRelease.begin());
    std::copy_n(d+60,8,p.gears.speedPerRPM.begin());
    UpdateDriverInput(s,p);
    d[0]=s.direction.throttleRequest; d[1]=s.direction.brakeRequest; d[2]=s.direction.requestedGear; d[3]=s.gears.gear;
    d[4]=s.direction.throttleInput; d[5]=s.direction.brakeInput; d[6]=s.direction.reversePedals;
    d[7]=s.direction.localVelocity.x; d[8]=s.direction.localVelocity.y; d[9]=s.direction.localVelocity.z;
    d[18]=s.gears.previousGear; d[19]=s.gears.downshift; d[20]=s.gears.shiftTicks; d[22]=float(s.steering); d[23]=s.handbrake;
    d[24]=s.velocity.x; d[25]=s.velocity.y; d[26]=s.velocity.z;
    d[27]=s.angularVelocity.x; d[28]=s.angularVelocity.y; d[29]=s.angularVelocity.z;
    d[30]=s.throttle; d[31]=s.brake; d[32]=s.steeringMagnitude;
}

EXPORT void drivingDirection(float *d) {
    using namespace OpenNFS::NFS4;
    DirectionInputState s{static_cast<std::uint8_t>(d[0]),static_cast<std::uint8_t>(d[1]),
        static_cast<std::uint8_t>(d[2]),static_cast<std::uint8_t>(d[3]),static_cast<std::uint8_t>(d[4]),
        static_cast<std::uint8_t>(d[5]),d[6]!=0,{d[7],d[8],d[9]}};
    DirectionInputParameters p{d[10]!=0,d[11]!=0,d[12]!=0,d[13]!=0,int(d[14]),int(d[15]),int(d[16]),int(d[17])};
    UpdateDrivingDirection(s,p);
    d[0]=s.throttleRequest; d[1]=s.brakeRequest; d[2]=s.requestedGear; d[3]=s.gear;
    d[4]=s.throttleInput; d[5]=s.brakeInput; d[6]=s.reversePedals;
    d[7]=s.localVelocity.x; d[8]=s.localVelocity.y; d[9]=s.localVelocity.z;
}

EXPORT float powertrain(float *d) {
    using namespace OpenNFS::NFS4;
    PowertrainState s;
    s.gears={static_cast<std::uint8_t>(d[0]),static_cast<std::uint8_t>(d[1]),d[2]!=0,static_cast<std::uint16_t>(d[3])};
    s.rpm=int(d[4]); s.wheelspin=int(d[5]); s.engineBrakingState=int(d[6]);
    s.handbrakeTicks=int(d[7]); s.handbrake=d[8]!=0; s.engineDamage=d[9];
    PowertrainParameters p;
    p.gears.gearCount=int(d[10]); p.gears.redlineRPM=int(d[11]); p.gears.shiftDelay=static_cast<std::uint16_t>(d[12]);
    p.gears.maximumSpeed=d[13]; p.gears.speed=d[14]; p.gears.throttle=d[15]; p.gears.slip=d[16];
    p.idleRPM=int(d[17]); p.spoilerFunctionType=int(d[18]); p.raceMode=int(d[19]);
    p.automatic=d[20]!=0; p.tuningEnabled=d[21]!=0; p.airborne=d[22]!=0; p.stopped=d[23]!=0;
    p.damageAllowed=d[24]!=0; p.suppressOverrunDamage=d[25]!=0;
    p.requestedGear=unsigned(d[26]); p.throttleInput=unsigned(d[27]); p.brakeInput=unsigned(d[28]);
    p.weather=int(d[29]); p.accelerationMode=int(d[30]); p.forwardVelocity=d[31];
    p.dragCoefficient=d[32]; p.aerodynamicDamage=d[33]; p.dragTune=d[34]; p.engineBraking=d[35];
    std::copy_n(d+36,8,p.gears.rpmPerSpeed.begin()); std::copy_n(d+44,8,p.gears.speedPerRPM.begin());
    std::copy_n(d+52,8,p.torqueMultiplier.begin());
    for (unsigned i=0;i<8;++i) { p.shiftRPM[i]=int(d[60+i]); p.brakingShiftRPM[i]=int(d[68+i]); }
    std::copy_n(d+76,21,p.torque.begin());
    float result=StepPowertrain(s,p);
    d[0]=s.gears.gear; d[1]=s.gears.previousGear; d[2]=s.gears.downshift; d[3]=s.gears.shiftTicks;
    d[4]=float(s.rpm); d[5]=float(s.wheelspin); d[6]=float(s.engineBrakingState);
    d[7]=float(s.handbrakeTicks); d[8]=s.handbrake; d[9]=s.engineDamage;
    return result;
}

EXPORT void queryRoad(float *data, float const *rows, float const *bounds,
                      float const *polygons, unsigned blocks, unsigned polygonsPerBlock) {
    using namespace OpenNFS::NFS4;
    auto const scene=ReadRoadScene(rows,bounds,polygons,blocks,polygonsPerBlock);
    RoadContact contact{static_cast<unsigned>(data[3]),static_cast<unsigned>(data[4]),static_cast<int>(data[5]),
        {data[6],data[7],data[8]},{data[9],data[10],data[11]},{data[12],data[13],data[14]},
        data[15]!=0,data[16]!=0,static_cast<unsigned>(data[17])};
    data[18]=QueryRoad(scene,{data[0],data[1],data[2]},contact) ? 1.0f : 0.0f;
    data[3]=static_cast<float>(contact.row); data[4]=static_cast<float>(contact.block); data[5]=static_cast<float>(contact.polygon);
    data[6]=contact.queryPosition.x; data[7]=contact.queryPosition.y; data[8]=contact.queryPosition.z;
    data[9]=contact.normal.x; data[10]=contact.normal.y; data[11]=contact.normal.z;
    data[12]=contact.forward.x; data[13]=contact.forward.y; data[14]=contact.forward.z;
    data[15]=contact.rowChanged; data[16]=contact.polygonChanged; data[17]=static_cast<float>(contact.outsideSide);
}
#include "VehicleOracleBridge.h"
EXPORT void prepareRoad(float *d,float const *rows,float const *bounds,float const *polygons) {
    using namespace OpenNFS::NFS4;
    auto scene=ReadRoadScene(rows,bounds,polygons,3,32);
    for(auto &row:scene.rows) { row.leftType=static_cast<std::uint8_t>(d[41]); row.rightType=static_cast<std::uint8_t>(d[42]); }
    RoadPreparationState s;
    s.contact={unsigned(d[3]),unsigned(d[4]),int(d[5]),{d[6],d[7],d[8]},{d[9],d[10],d[11]},{d[12],d[13],d[14]},d[15]!=0,d[16]!=0,unsigned(d[17])};
    s.lastRoadPosition={d[19],d[20],d[21]}; std::copy_n(d+22,9,s.frame.basis.begin()); s.frame.point={d[31],d[32],d[33]};
    s.heading=int(d[34]); s.weather=int(d[35]); s.surfaceFlags=unsigned(d[36]); s.surface=unsigned(d[37]);
    PrepareRoad(s,scene,{d[0],d[1],d[2]},d[38]!=0,d[39]!=0,int(d[40]));
    d[3]=float(s.contact.row); d[4]=float(s.contact.block); d[5]=float(s.contact.polygon);
    d[6]=s.contact.queryPosition.x; d[7]=s.contact.queryPosition.y; d[8]=s.contact.queryPosition.z;
    d[9]=s.contact.normal.x; d[10]=s.contact.normal.y; d[11]=s.contact.normal.z;
    d[12]=s.contact.forward.x; d[13]=s.contact.forward.y; d[14]=s.contact.forward.z;
    d[15]=s.contact.rowChanged; d[16]=s.contact.polygonChanged; d[17]=float(s.contact.outsideSide);
    d[19]=s.lastRoadPosition.x; d[20]=s.lastRoadPosition.y; d[21]=s.lastRoadPosition.z;
    std::copy(s.frame.basis.begin(),s.frame.basis.end(),d+22);
    d[31]=s.frame.point.x; d[32]=s.frame.point.y; d[33]=s.frame.point.z;
    d[34]=float(s.heading); d[35]=float(s.weather); d[36]=float(s.surfaceFlags); d[37]=float(s.surface);
}
#include "../../src/Physics/NFS4/NFS4BodyCollision.h"
static void RunBodyPair(float *d,bool separate,unsigned overlap=0) {
    using namespace OpenNFS::NFS4;
    auto read=[](float *v) {
        CollisionBody result;
        auto &b=result.body;
        b.position={v[0],v[1],v[2]}; b.velocity={v[3],v[4],v[5]}; b.angularVelocity={v[6],v[7],v[8]};
        std::copy_n(v+9,9,b.basis.begin()); b.mass=v[18]; b.inverseMass=v[19]; b.inertia={v[20],v[21],v[22]}; b.bodyResponse=v[23];
        result.disabled=v[24]!=0; result.airborne=v[25]!=0; result.id=static_cast<std::uint32_t>(v[26]);
        result.event={v[27],{v[28],v[29],v[30]},{v[31],v[32],v[33]},static_cast<std::uint32_t>(v[34]),static_cast<std::uint32_t>(v[35])};
        return result;
    };
    auto first=read(d),second=read(d+36);
    if (overlap) {
        first.body.half={d[75],d[76],d[77]}; second.body.half={d[78],d[79],d[80]};
        BodyPairContact contact{{d[81],d[82],d[83]},{d[84],d[85],d[86]},{d[87],d[88],d[89]}};
        if (overlap==5) {
            first.radius=d[91]; first.body.planarSpeed=d[94]; first.body.clearance=d[95];
            RoadsideObject object;
            object.position={static_cast<std::int32_t>(second.body.position.x*65536.0f),
                             static_cast<std::int32_t>(second.body.position.y*65536.0f),
                             static_cast<std::int32_t>(second.body.position.z*65536.0f)};
            object.radius=static_cast<std::int16_t>(d[92]*(d[93]==1 ? 512 : d[93]==2 ? 256 : 128));
            object.flags=d[93]==1 ? 1 : d[93]==2 ? 3 : 2;
            std::array<RoadsideObject,3> objects{object,object,object};
            objects[1].position[0]+=32768;
            objects[1].flags=object.flags==1 ? 3 : 1;
            objects[1].radius=static_cast<std::int16_t>(d[92]*(objects[1].flags==1 ? 512 : 256));
            objects[2].flags=0;
            bool broken=false;
            ResolveRoadsideObjects(first,objects,
                [&](CollisionBody const &body,RoadsideObject const &record) {
                    return SelectRoadsideResponse(body.body.velocity,record.flags,false,broken).response;
                });
        } else if (overlap==4) {
            first.radius=d[91];
            TrackCollisionObject object{second.body.position,second.body.half,second.body.velocity,second.body.basis,d[92]!=0,d[93]!=0};
            ResolveTrackObjects(first,std::span<TrackCollisionObject const>(&object,1),contact);
        } else if (overlap==3) {
            first.radius=d[91]; second.radius=d[92]; first.vehicle=d[93]!=0; second.vehicle=d[94]!=0;
            first.playerIndex=static_cast<std::uint32_t>(d[95]); second.playerIndex=static_cast<std::uint32_t>(d[96]);
            BodyCollisionFilter filter{d[97]!=0,d[98]!=0,static_cast<std::uint32_t>(d[99])};
            BodyCollisionPass pass;
            pass.Submit(second,filter,contact); pass.Submit(first,filter,contact);
        } else d[90]=float(overlap==1 ? SeparateBodyOverlap(first,second,contact) : ResolveBodyPair(first,second,contact));
        d[81]=contact.localPoint.x; d[82]=contact.localPoint.y; d[83]=contact.localPoint.z;
        d[84]=contact.normal.x; d[85]=contact.normal.y; d[86]=contact.normal.z;
        d[87]=contact.point.x; d[88]=contact.point.y; d[89]=contact.point.z;
    }
    else if (separate) SeparateBodyPair(first,second,{d[72],d[73],d[74]});
    else ResolveBodyPairImpulse(first,second,{d[72],d[73],d[74]});
    auto write=[](float *v,CollisionBody const &b) {
        v[0]=b.body.position.x; v[1]=b.body.position.y; v[2]=b.body.position.z;
        v[3]=b.body.velocity.x; v[4]=b.body.velocity.y; v[5]=b.body.velocity.z;
        v[6]=b.body.angularVelocity.x; v[7]=b.body.angularVelocity.y; v[8]=b.body.angularVelocity.z;
        v[27]=b.event.impact; v[28]=b.event.point.x; v[29]=b.event.point.y; v[30]=b.event.point.z;
        v[31]=b.event.impulse.x; v[32]=b.event.impulse.y; v[33]=b.event.impulse.z;
        v[34]=float(b.event.flags); v[35]=float(b.event.otherObject);
    };
    write(d,first); write(d+36,second);
}

EXPORT void bodyPairImpulse(float *d) { RunBodyPair(d,false); }
EXPORT void bodyPairSeparate(float *d) { RunBodyPair(d,true); }
EXPORT void bodyPairContact(float *d) {
    using namespace OpenNFS::NFS4;
    RoadBodyState a,b;
    auto read=[](RoadBodyState &body,float const *v) {
        body.position={v[0],v[1],v[2]}; std::copy_n(v+3,9,body.basis.begin()); body.half={v[12],v[13],v[14]};
    };
    read(a,d); read(b,d+15);
    BodyPairProjection projection;
    std::copy_n(d+30,9,projection.secondExtentInFirst.begin()); std::copy_n(d+39,9,projection.firstExtentInSecond.begin());
    projection.secondCenterInFirst={d[48],d[49],d[50]}; projection.secondCenterInSecond={d[51],d[52],d[53]};
    BodyPairContact contact{{d[54],d[55],d[56]},{d[57],d[58],d[59]},{d[60],d[61],d[62]}};
    d[63]=float(FindBodyPairContact(a,b,projection,contact));
    d[54]=contact.localPoint.x; d[55]=contact.localPoint.y; d[56]=contact.localPoint.z;
    d[57]=contact.normal.x; d[58]=contact.normal.y; d[59]=contact.normal.z;
    d[60]=contact.point.x; d[61]=contact.point.y; d[62]=contact.point.z;
}

EXPORT void bodyPairNormal(float *d) {
    using namespace OpenNFS::NFS4;
    RoadBodyState a,b;
    auto read=[](RoadBodyState &body,float const *v) {
        body.velocity={v[0],v[1],v[2]}; std::copy_n(v+3,9,body.basis.begin()); body.half={v[12],v[13],v[14]};
    };
    read(a,d); read(b,d+15);
    BodyPairContact contact; contact.localPoint={d[30],d[31],d[32]};
    RefineBodyPairNormal(a,b,d[33]!=0,contact);
    d[34]=contact.normal.x; d[35]=contact.normal.y; d[36]=contact.normal.z;
}

EXPORT void bodyPairOverlap(float *d) { RunBodyPair(d,false,1); }
EXPORT void bodyPairResolve(float *d) { RunBodyPair(d,false,2); }

EXPORT void bodyPairCollect(float *d) { RunBodyPair(d,false,3); }

EXPORT void bodyTrackObjects(float *d) { RunBodyPair(d,false,4); }

EXPORT void bodyRoadsideObjects(float *d) { RunBodyPair(d,false,5); }

EXPORT void roadsideDecision(float *d) {
    using namespace OpenNFS::NFS4;
    bool broken=d[5]!=0;
    auto const result=SelectRoadsideResponse({d[0],d[1],d[2]},static_cast<unsigned>(d[3]),d[4]!=0,broken);
    d[5]=float(broken); d[6]=result.response==RoadsideResponse::Broken ? -1.0f : float(result.response);
    d[7]=float(result.breakAnimation);
}

EXPORT void wallGeometry(float *d) {
    using namespace OpenNFS::NFS4;
    RoadPolygon polygon;
    for (unsigned i=0;i<4;++i) polygon.vertices[i]={d[3*i],d[3*i+1],d[3*i+2]};
    polygon.flags=static_cast<std::uint8_t>(d[15]);
    d[24]=float(WallBoundaryMask({d[12],d[13],d[14]},polygon,d[18]!=0,unsigned(d[16]),unsigned(d[17])));
    d[25]=float(RequiresWallContact(d[20],d[21]!=0,d[22]!=0 ? &polygon : nullptr,unsigned(d[17]),d[19]!=0));
    auto const normal=WallEdgeNormal(polygon,unsigned(d[23])); d[26]=normal.x; d[27]=normal.y; d[28]=normal.z;
}

EXPORT void placeRecovery(float const *d,float const *rows,float const *bounds,float const *polygons,float *out) {
    using namespace OpenNFS::NFS4;
    auto scene=ReadRoadScene(rows,bounds,polygons,3,32);
    for(auto &row:scene.rows) std::copy_n(d+26,9,row.basis.begin());
    auto vector=[&](unsigned i) { return Vector3{d[i],d[i+1],d[i+2]}; };
    RoadBodyState body; body.shape=unsigned(d[5]); body.half=vector(6);
    RoadPreparationState prepared;
    prepared.contact.queryPosition=vector(12); prepared.contact.normal=vector(15); prepared.contact.forward=vector(18);
    prepared.frame.point=vector(21); prepared.heading=int(d[24]); prepared.weather=int(d[25]);
    RoadStepState road;
    PlaceRecoveryBody(body,prepared,road,scene,{unsigned(d[0]),vector(9),d[1]!=0,false},d[2]!=0,d[3]!=0,int(d[4]));
    unsigned index=0;
    auto push=[&](float value) { out[index++]=value; };
    auto pushVector=[&](Vector3 v) { push(v.x); push(v.y); push(v.z); };
    pushVector(body.position); for(auto value:body.basis) push(value); pushVector(body.normalInBody);
    for(auto value:prepared.frame.basis) push(value);
    pushVector(prepared.frame.point); pushVector(prepared.lastRoadPosition);
    for(auto value:road.handlingFrame) push(value);
    push(road.roadHeight); push(road.roadOffset); push(body.clearance);
    push(float(prepared.heading)); push(float(prepared.weather)); push(float(prepared.surfaceFlags)); push(float(prepared.surface));
    auto const &contact=prepared.contact;
    push(float(contact.row)); push(float(contact.block)); push(float(contact.polygon));
    pushVector(contact.queryPosition); pushVector(contact.normal); pushVector(contact.forward);
    push(contact.rowChanged); push(contact.polygonChanged); push(float(contact.outsideSide));
}

void RecoverSimulationBridge(float const *d,float const *rows,float const *bounds,float const *polygons,float *out, bool ai) {
    using namespace OpenNFS::NFS4;
    auto scene=ReadRoadScene(rows,bounds,polygons,3,32);
    for (auto &row:scene.rows) {
        row.leftLaneWidth=row.rightLaneWidth=2;
        row.leftLaneCount=row.rightLaneCount=1;
        row.laneMask=d[22]!=0 ? 65535 : 0;
        row.forwardRecoveryOffset=row.reverseRecoveryOffset=d[20];
    }
    SimulationVehicle vehicle;
    auto &s=vehicle.state;
    auto &b=s.collision.body;
    b.position={2,3,d[0]*10}; b.half={d[10],d[11],d[12]}; b.shape=unsigned(d[23]);
    b.normalInBody.y=d[3]; b.angularVelocity={d[4],d[5],d[6]};
    b.velocity={d[13],d[14],d[15]}; b.clearance=d[9];
    s.preparedRoad.contact.row=unsigned(d[0]); s.preparedRoad.contact.block=unsigned(d[0])/8;
    s.preparedRoad.surface=unsigned(d[7]); s.road.landing.airborneTicks=std::uint16_t(d[8]);
    s.preparedRoad.frame.basis=kIdentityBasis;
    s.collisionStep.active=d[2]!=0;
    s.recoveryRequests=unsigned(d[16]);
    s.raceProgress={int(d[17]),int(d[18]),int(d[19]),0};
    vehicle.parameters.oppositeRecoveryDirection=d[21]!=0 && (!ai || d[27]==2);
    SimulationContext context; context.reversedRace=d[1]!=0;
    if (ai) { context.raceRunning=d[24]!=0; s.tireDisableTicks=int(d[25]); }
    bool const placed=ai ? RecoverAISimulation(vehicle,scene,context,{d[26]!=0,d[27]==3,d[28]!=0,d[29]!=0},{}) :
        RecoverSimulation(vehicle,scene,context,{});
    unsigned index=0;
    auto vector=[&](Vector3 const &v) { out[index++]=v.x; out[index++]=v.y; out[index++]=v.z; };
    vector(b.position); vector(b.velocity); vector(b.angularVelocity);
    for (float value:b.basis) out[index++]=value;
    vector(b.normalInBody);
    for (float value:{b.clearance,float(s.collisionStep.cooldown),float(s.recoveryEffectCooldown),
         float(s.handling.input.gears.gear),float(s.recoveryRequests),float(s.preparedRoad.contact.row),
         float(s.lane),float(s.raceProgress.previousRow),float(s.raceProgress.completedLaps),
         float(s.raceProgress.reverseCrossings),float(s.raceProgress.totalRowsTravelled),
         float(s.road.landing.airborneTicks),float(placed)}) out[index++]=value;
    if (ai) out[index++]=float(s.tireDisableTicks);
}
EXPORT void recoverSimulation(float const *d,float const *rows,float const *bounds,float const *polygons,float *out) {
    RecoverSimulationBridge(d,rows,bounds,polygons,out,false);
}
EXPORT void recoverAISimulation(float const *d,float const *rows,float const *bounds,float const *polygons,float *out) {
    RecoverSimulationBridge(d,rows,bounds,polygons,out,true);
}

EXPORT void resetSearch(float *d,float const *rows,float const *bounds,float const *polygons,float const *lanes) {
    using namespace OpenNFS::NFS4;
    auto scene=ReadRoadScene(rows,bounds,polygons,3,32);
    for (unsigned i=0;i<scene.rows.size();++i) {
        auto &row=scene.rows[i];
        row.leftLaneWidth=lanes[i*5]; row.rightLaneWidth=lanes[i*5+1];
        row.leftLaneCount=int(lanes[i*5+2]); row.rightLaneCount=int(lanes[i*5+3]); row.laneMask=unsigned(lanes[i*5+4]);
    }
    std::array<RecoveryOccupant,3> occupants;
    for (unsigned i=0;i<3;++i) occupants[i]={unsigned(d[8+i*4]),int(d[9+i*4]),d[10+i*4]!=0,d[11+i*4]!=0};
    RecoverySearchParameters p{d[1]!=0,d[2]!=0,{d[3],d[4],d[5]},d[6]};
    auto const result=FindRecoveryPosition(scene,unsigned(d[0]),p,occupants);
    d[0]=float(result.row); d[2]=result.reversed; d[3]=result.offset.x; d[4]=result.offset.y; d[5]=result.offset.z; d[7]=result.fallback;
}

EXPORT int recoveryPosition(float const *d,float const *rows,float const *bounds,float const *polygons) {
    using namespace OpenNFS::NFS4;
    auto scene=ReadRoadScene(rows,bounds,polygons,3,32);
    for (auto &row:scene.rows) { row.leftLaneWidth=d[3]; row.rightLaneWidth=d[4]; row.laneMask=unsigned(d[5]); }
    std::array<RecoveryOccupant,3> occupants;
    for (unsigned i=0;i<3;++i) occupants[i]={unsigned(d[6+i*4]),int(d[7+i*4]),d[8+i*4]!=0,d[9+i*4]!=0};
    return RecoveryPositionClear(scene,unsigned(d[0]),d[1],d[2],occupants);
}

EXPORT void walls(float *d,float const *rows,float const *bounds,float const *polygons) {
    using namespace OpenNFS::NFS4;
    auto scene=ReadRoadScene(rows,bounds,polygons,3,32);
    auto vector=[&](unsigned i) { return Vector3{d[i],d[i+1],d[i+2]}; };
    RoadBodyState b;
    b.position=vector(0); b.velocity=vector(3); b.angularVelocity=vector(6);
    std::copy_n(d+9,9,b.basis.begin());
    Matrix3 road; std::copy_n(d+18,9,road.begin());
    b.half=vector(27); b.inertia=vector(30); b.normalInBody=vector(33);
    b.mass=d[36]; b.inverseMass=d[37]; b.bodyResponse=d[38]; b.surfaceResponse=d[39];
    b.clearance=d[40]; b.planarSpeed=d[41]; b.shape=static_cast<unsigned>(d[42]);
    RoadContact contact;
    contact.row=static_cast<unsigned>(d[43]); contact.block=static_cast<unsigned>(d[44]); contact.polygon=static_cast<int>(d[45]);
    for (auto &block:scene.blocks) { block.neighbors={0,1,2,0xffffffffu,0xffffffffu,0xffffffffu,0xffffffffu,0xffffffffu};
        for (auto &polygon:block.polygons) for (unsigned i=0;i<4;++i) polygon.wallEdges[i]=(unsigned(d[46])>>i)&1; }
    for (auto &row:scene.rows) { row.leftType=unsigned(d[47]); row.rightType=(unsigned(d[47])+3)%12; }
    (void)QueryRoad(scene,b.position,contact);
    CollisionBody collision; collision.body=b; collision.airborne=d[49]!=0;
    (void)ResolveWalls(collision,scene,contact);
    b=collision.body;
    auto const &event=collision.event;
    d[48]=event.impact; d[50]=float(event.flags); d[51]=float(event.otherObject);
    d[52]=event.point.x; d[53]=event.point.y; d[54]=event.point.z;
    d[55]=event.impulse.x; d[56]=event.impulse.y; d[57]=event.impulse.z;
    auto store=[&](unsigned i,Vector3 v) { d[i]=v.x; d[i+1]=v.y; d[i+2]=v.z; };
    store(0,b.position); store(3,b.velocity); store(6,b.angularVelocity);
    d[40]=b.clearance;
}

EXPORT void recoverOffRoad(float *d,float const *rows,float const *bounds,float const *polygons) {
    using namespace OpenNFS::NFS4;
    auto scene=ReadRoadScene(rows,bounds,polygons,3,32);
    auto vector=[&](unsigned i) { return Vector3{d[i],d[i+1],d[i+2]}; };
    RoadBodyState b;
    b.position=vector(0); b.velocity=vector(3); b.angularVelocity=vector(6);
    std::copy_n(d+9,9,b.basis.begin());
    Matrix3 road; std::copy_n(d+18,9,road.begin());
    b.half=vector(27); b.inertia=vector(30); b.normalInBody=vector(33);
    b.mass=d[36]; b.inverseMass=d[37]; b.bodyResponse=d[38]; b.surfaceResponse=d[39];
    b.clearance=d[40]; b.planarSpeed=d[41]; b.shape=static_cast<unsigned>(d[42]);
    RoadContact contact;
    contact.row=static_cast<unsigned>(d[43]); contact.block=static_cast<unsigned>(d[44]); contact.polygon=static_cast<int>(d[45]);
    CollisionBody collision; collision.body=b;
    collision.event={d[48],{d[52],d[53],d[54]},{d[55],d[56],d[57]},unsigned(d[50]),unsigned(d[51])};
    (void)RecoverOffRoad(collision,scene,contact,{d[18],d[19],d[20]},d[46]!=0);
    b=collision.body;
    auto const &event=collision.event;
    d[48]=event.impact; d[50]=float(event.flags); d[51]=float(event.otherObject);
    d[52]=event.point.x; d[53]=event.point.y; d[54]=event.point.z;
    d[55]=event.impulse.x; d[56]=event.impulse.y; d[57]=event.impulse.z;
    auto store=[&](unsigned i,Vector3 v) { d[i]=v.x; d[i+1]=v.y; d[i+2]=v.z; };
    store(0,b.position); store(3,b.velocity); store(6,b.angularVelocity);
    d[40]=b.clearance;
}

EXPORT void collisionStep(float *d,float const *rows,float const *bounds,float const *polygons) {
    using namespace OpenNFS::NFS4;
    auto scene=ReadRoadScene(rows,bounds,polygons,3,32);
    auto vector=[&](unsigned i) { return Vector3{d[i],d[i+1],d[i+2]}; };
    RoadBodyState b;
    b.position=vector(0); b.velocity=vector(3); b.angularVelocity=vector(6);
    std::copy_n(d+9,9,b.basis.begin());
    Matrix3 road; std::copy_n(d+18,9,road.begin());
    b.half=vector(27); b.inertia=vector(30); b.normalInBody=vector(33);
    b.mass=d[36]; b.inverseMass=d[37]; b.bodyResponse=d[38]; b.surfaceResponse=d[39];
    b.clearance=d[40]; b.planarSpeed=d[41]; b.shape=static_cast<unsigned>(d[42]);
    RoadContact contact;
    contact.row=static_cast<unsigned>(d[43]); contact.block=static_cast<unsigned>(d[44]); contact.polygon=static_cast<int>(d[45]);
    CollisionBody collision; collision.body=b; collision.airborne=d[49]!=0;
    collision.event={d[48],{d[52],d[53],d[54]},{d[55],d[56],d[57]},unsigned(d[50]),unsigned(d[51])};
    for (auto &block:scene.blocks) { block.neighbors={0,1,2,0xffffffffu,0xffffffffu,0xffffffffu,0xffffffffu,0xffffffffu};
        for (auto &polygon:block.polygons) polygon.wallEdges={1,1,1,1}; }
    for (auto &row:scene.rows) row.leftType=row.rightType=4;
    (void)QueryRoad(scene,b.position,contact);
    RoadPreparationState roadState; roadState.contact=contact; roadState.lastRoadPosition={d[18],d[19],d[20]}; roadState.surfaceFlags=unsigned(d[64]);
    CollisionStepState state{int(d[59]),unsigned(d[61]),d[58]!=0,d[46]!=0};
    collision.vehicle=d[65]!=0; collision.playerIndex=unsigned(d[67]);
    BodyCollisionFilter filter{d[60]!=0,d[62]!=0,unsigned(d[66])};
    BodyCollisionPass pass; BodyPairContact pairContact;
    (void)StepCollisions(collision,state,roadState,{scene,{},{}},pass,pairContact,filter,{});
    d[59]=float(state.cooldown);
    b=collision.body;
    auto const &event=collision.event;
    d[48]=event.impact; d[50]=float(event.flags); d[51]=float(event.otherObject);
    d[52]=event.point.x; d[53]=event.point.y; d[54]=event.point.z;
    d[55]=event.impulse.x; d[56]=event.impulse.y; d[57]=event.impulse.z;
    auto store=[&](unsigned i,Vector3 v) { d[i]=v.x; d[i+1]=v.y; d[i+2]=v.z; };
    store(0,b.position); store(3,b.velocity); store(6,b.angularVelocity);
    d[40]=b.clearance;
}

EXPORT void prepareCollisionBody(float *d) {
    auto const body=OpenNFS::NFS4::PrepareCollisionBody(d[0],{d[1],d[2],d[3]},unsigned(d[4]),d[5]);
    d[6]=body.body.mass; d[7]=body.body.inverseMass;
    d[8]=body.body.inertia.x; d[9]=body.body.inertia.y; d[10]=body.body.inertia.z; d[11]=body.radius;
}
#include "SimulationOracleBridge.h"
