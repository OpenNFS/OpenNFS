#include "../../src/Physics/NFS4/NFS4Vehicle.h"
#include <cstring>
#include "../../src/Race/NFS4/RaceProgress.h"
#include "../../src/Race/NFS4/RaceVehicleOrder.h"
#include "../../src/Physics/NFS4/NFS4Damage.h"
#include "../../src/Physics/NFS4/NFS4AIControl.h"
#include "../../src/Physics/NFS4/NFS4AIDriving.h"
#include "../../src/Physics/NFS4/NFS4AIForces.h"
#include "../../src/Race/NFS4/RoadRules.h"
#include "../../src/Race/NFS4/AIRoadTargets.h"
#include "../../src/Race/NFS4/AITargetPolicy.h"
#include "../../src/Race/NFS4/AIHandlingController.h"

// Oracle-only adapter for original byte layouts. Production code uses named types.
namespace {
    struct OriginalBuffer {
        unsigned char *bytes;
        template<class T> T get(unsigned offset) const { T v; std::memcpy(&v,bytes+offset,sizeof(v)); return v; }
        float f(unsigned o) const { return get<float>(o); }
        int i(unsigned o) const { return get<int>(o); }
        std::uint8_t b(unsigned o) const { return get<std::uint8_t>(o); }
        std::uint16_t h(unsigned o) const { return get<std::uint16_t>(o); }
        template<class T> void put(unsigned o,T v) { std::memcpy(bytes+o,&v,sizeof(v)); }
        OpenNFS::ClassicPhysics::Vector3 vector(unsigned o) const { return {f(o),f(o+4),f(o+8)}; }
        void vector(unsigned o,OpenNFS::ClassicPhysics::Vector3 const &v) { put(o,v.x); put(o+4,v.y); put(o+8,v.z); }
    };
}
EXPORT void raceVehicleOrder(int *values,unsigned *road,unsigned *progress,unsigned count,int reversed) {
    using namespace OpenNFS::NFS4;
    std::vector<RaceOrderVehicle> vehicles(count);
    for(unsigned i=0;i<count;++i) vehicles[i]={values[i*3],values[i*3+1],values[i*3+2]};
    UpdateRaceVehicleOrder(vehicles,{road,count},{progress,count},reversed!=0);
    for(unsigned i=0;i<count;++i) values[i*3+2]=vehicles[i].roadOrderIndex;
}
EXPORT void aiHeading(unsigned char *car,unsigned char *target,float *headings) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car},t{target};
    auto direction=AIPursuitDirection(c.vector(8),t.vector(8),t.vector(0x14),(c.b(0x5a9)&0x40)==0);
    c.vector(0x80c,direction); c.put(0x828,t.f(0x818));
    auto result=CalculateAIHeading(c.i(0x208),direction);
    headings[0]=result.targetTurns; headings[1]=result.errorTurns; headings[2]=result.vehicleTurns;
}
EXPORT void aiReverse(unsigned char *car,int command,int duration,int tick) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car};
    AIReverseState state{c.i(0x834)==1,(c.b(0x5a8)&0x40)!=0,c.i(0x830)};
    float offset=c.f(0x828);
    if(command<0) UpdateAIReverse(state,offset,tick);
    else SetAIReverse(state,command==0 ? AIReverseCommand::Begin : command==1 ? AIReverseCommand::End : AIReverseCommand::Toggle,duration,tick);
    c.put(0x834,int(state.reversing)); c.put(0x830,state.endTick);
    c.put(0x5a8,std::uint8_t((c.b(0x5a8)&~0x40)|(state.timed ? 0x40 : 0)));
    c.put(0x828,offset);
}

EXPORT unsigned aiRoadTarget(unsigned char *car,float const *rows,unsigned count,int reversed,int track,int routine,float *output) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car};
    RoadScene scene; scene.rows.resize(count);
    for(unsigned i=0;i<count;++i) {
        scene.rows[i].position={rows[i*6],rows[i*6+1],rows[i*6+2]};
        for(unsigned axis=0;axis<3;++axis) scene.rows[i].basis[6+axis]=rows[i*6+3+axis];
    }
    AIRoadTargetParameters p{c.get<unsigned>(0xf8),c.f(0x824),c.f(0x828),(c.b(0x5a9)&2)!=0,
        reversed!=0,c.i(0x834)==1,track,c.vector(8),c.vector(0xa4)};
    if(routine==0) return SpeedBasedAIRoadTarget(p,count,1.7f,4,20);
    if(routine==1) return SelectAIRoadTarget(scene,p);
    auto result=routine==2 ? NormalAIRoadTarget(scene,p) : OffsetAIRoadTarget(scene,p,c.get<unsigned>(0x5ec));
    output[0]=result.x; output[1]=result.y; output[2]=result.z;
    return 0;
}

EXPORT void aiProfileRoadTarget(unsigned char *car,float const *rows,unsigned count,int reversed,int track,
    float const *offsets,unsigned char const *lanes,int disabled,float *output) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car};
    RoadScene scene; scene.rows.resize(count);
    for(unsigned i=0;i<count;++i) {
        scene.rows[i].position={rows[i*6],rows[i*6+1],rows[i*6+2]};
        for(unsigned axis=0;axis<3;++axis) scene.rows[i].basis[6+axis]=rows[i*6+3+axis];
    }
    AIRoadTargetParameters p{c.get<unsigned>(0xf8),c.f(0x824),c.f(0x828),(c.b(0x5a9)&2)!=0,
        reversed!=0,c.i(0x834)==1,track,c.vector(8),c.vector(0xa4)};
    auto result=ProfileAIRoadTarget(scene,p,c.f(0x818),{{offsets,count},{lanes,count},disabled!=0});
    output[0]=result.x; output[1]=result.y; output[2]=result.z;
}

EXPORT void aiChooseTarget(unsigned char *car,float const *rows,unsigned count,int reversed,int track,
    float const *offsets,unsigned char const *lanes,int disabled,int leftLanes,int rightLanes,float *output) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car};
    RoadScene scene; scene.rows.resize(count);
    for(unsigned i=0;i<count;++i) {
        scene.rows[i].position={rows[i*6],rows[i*6+1],rows[i*6+2]};
        for(unsigned axis=0;axis<3;++axis) scene.rows[i].basis[6+axis]=rows[i*6+3+axis];
    }
    AIRoadTargetParameters p{c.get<unsigned>(0xf8),c.f(0x824),c.f(0x828),(c.b(0x5a9)&2)!=0,
        reversed!=0,c.i(0x834)==1,track,c.vector(8),c.vector(0xa4)};
    scene.rows[p.row].leftLaneCount=leftLanes; scene.rows[p.row].rightLaneCount=rightLanes;
    AITargetState state{c.i(0x838),c.i(0x5e4),c.f(0x828)};
    AITargetOptions options;
    auto flags=c.b(0x5a9);
    options.centreRoad=(flags&0x10)!=0; options.alternateCentreRoad=(flags&8)!=0; options.followProfile=(flags&0x80)!=0;
    options.remote=(c.b(0x1f9)&2)!=0; options.preventRecovery=(c.b(0x5a8)&1)!=0;
    options.lane=c.i(0x5c4); options.specifiedRow=c.get<unsigned>(0x5ec);
    options.forwardSpeed=c.f(0x43c); options.currentOffset=c.f(0x818);
    auto result=ChooseAITarget(scene,p,state,options,{{offsets,count},{lanes,count},disabled!=0});
    auto direction=result.direction.value_or(Vector3{});
    output[0]=direction.x; output[1]=direction.y; output[2]=direction.z;
    output[3]=result.direction.has_value() ? 1.0f : 0.0f; output[4]=result.requestRecovery ? 1.0f : 0.0f;
    c.put(0x838,state.offRoadTicks); c.put(0x5e4,state.recoveryAttempts); c.put(0x828,state.appliedOffset);
}

EXPORT float aiRoadSpeedLimit(int track,int row) {
    return OpenNFS::NFS4::OriginalRoadSpeedLimit(track,row);
}

EXPORT float aiLookahead(float const *velocity,float const *rightVectors,unsigned count,unsigned row,int opposite,int reversed) {
    using namespace OpenNFS::NFS4;
    RoadScene scene; scene.rows.resize(count);
    for (unsigned i=0;i<count;++i)
        for (unsigned axis=0;axis<3;++axis) scene.rows[i].basis[axis]=rightVectors[i*3+axis];
    return AILookaheadLateralSpeed({velocity[0],velocity[1],velocity[2]},scene,row,opposite!=0,reversed!=0);
}

EXPORT float aiSurfaceGrip(unsigned surface,unsigned weather,int blend) {
    return OpenNFS::NFS4::AISurfaceGrip(surface,weather,blend!=0);
}

EXPORT float aiBraking(unsigned char *car,unsigned char *performance,float error) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car},f{performance};
    auto brake=c.b(0x451);
    float const force=AIBrakingForce(brake,{c.f(0x804),error,c.f(0x824),c.f(0x43c),f.f(0x18c),
                                           (c.b(0x1f8)&0x20)!=0,(c.b(0x1f9)&2)!=0});
    c.put(0x451,brake);
    return force;
}

static OpenNFS::NFS4::AIAccelerationParameters ReadAIAcceleration(unsigned char *car,unsigned char *performance,int const *globals) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car},f{performance};
    AIAccelerationParameters p;
    for (unsigned i=0;i<112;++i) p.accelerationBySpeed[i]=f.f(0x2a4+4*i);
    p.roadSpeed=c.f(0x824); p.maximumSpeed=f.f(0x180); p.overriddenMaximumSpeed=c.f(0x6e4);
    p.speedMultiplier=c.f(0x81c); p.surfaceGrip=AISurfaceGrip(c.i(0x1d8),c.i(0xe0),c.i(0x4dc)!=0);
    p.aerodynamicDamage=c.f(0x578); p.engineDamage=c.f(0x57c);
    p.rearSuspensionDamage={c.f(0x560),c.f(0x564)};
    p.bodyForwardY=c.f(0x50); p.driveFrontFraction=f.f(0x184); p.loadTransferScale=f.f(0x20c);
    p.raceMode=globals[0]; p.difficulty=globals[1]; p.multiplayer=globals[2]==2; p.classScaling=globals[3];
    p.totalRowsTravelled=c.i(0xf4); p.overrideMaximumSpeed=(c.b(0x1f8)&0x20)!=0;
    p.scripted=(c.b(0x1f8)&1)!=0; p.boostActive=c.i(0x690)>0;
    p.capLaunchAcceleration=(c.b(0x1f8)&0x10)!=0; p.applyClassScaling=(c.b(0x1f8)&8)!=0;
    p.remote=(c.b(0x1f9)&2)!=0; p.remoteCatchup=c.i(0x800)==1; p.remotePriority=(c.b(0x1f8)&0x80)!=0;
    p.remoteRowDifference=c.i(0xf8)-globals[4]; p.remoteResponseBand=c.get<std::int16_t>(0x7fc);
    return p;
}

EXPORT float aiAcceleration(unsigned char *car,unsigned char *performance,int const *globals) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car};
    auto brake=c.b(0x451);
    float const force=AIAccelerationForce(brake,ReadAIAcceleration(car,performance,globals));
    c.put(0x451,brake);
    return force;
}

static OpenNFS::NFS4::AIDrivingParameters ReadAIDriving(unsigned char *car,unsigned char *performance,int const *globals,
    float heading,float lookahead,int reversed) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car},f{performance};
    AIDrivingParameters p;
    p.acceleration=ReadAIAcceleration(car,performance,globals);
    p.headingError=heading; p.lookaheadLateralSpeed=lookahead;
    p.lateralOffset=c.f(0x818); p.targetOffset=c.f(0x828); p.planarSpeed=c.f(0x19c);
    p.signedRoadSpeed=c.f(0x820); p.desiredSpeed=c.f(0x804);
    p.localForwardSpeed=c.f(0x43c); p.localYawVelocity=c.f(0x444);
    p.brakeStrength=f.f(0x18c); p.lateralGripMultiplier=f.f(0x1fc); p.understeerGradient=f.f(0x200);
    p.frontSuspensionDamage={c.f(0x558),c.f(0x55c)}; p.frontWheelDamage={c.f(0x568),c.f(0x56c)};
    p.oppositeDirection=(c.b(0x5a9)&2)!=0; p.reversedRace=reversed!=0; p.doubleBraking=(c.b(0x1f8)&0x20)!=0;
    return p;
}

EXPORT void aiNormalDriving(unsigned char *car,unsigned char *performance,int const *globals,
    float heading,float lookahead,int reversed,float *roadAcceleration) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car};
    auto p=ReadAIDriving(car,performance,globals,heading,lookahead,reversed);
    auto brake=c.b(0x451);
    auto result=NormalAIDrivingForces(brake,p);
    c.put(0x451,brake); c.put(0x510,result.frontSlip); c.put(0x514,result.rearSlip);
    c.vector(0x428,{}); c.vector(0x2dc,{0,result.yawAcceleration,0});
    roadAcceleration[0]=result.roadAcceleration.x; roadAcceleration[1]=result.roadAcceleration.y;
    roadAcceleration[2]=result.roadAcceleration.z; roadAcceleration[3]=0;
}

EXPORT void aiSlowDriving(unsigned char *car,unsigned char *performance,int const *globals,float heading,float *roadAcceleration) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car},f{performance};
    auto p=ReadAIDriving(car,performance,globals,heading,0,0);
    auto brake=c.b(0x451);
    auto result=SlowAIDrivingForces(brake,p,c.f(0x434),c.i(0x834)!=0);
    c.put(0x451,brake); c.vector(0x428,result.bodyAcceleration); c.vector(0x2dc,{0,result.yawAcceleration,0});
    for (unsigned i=0;i<4;++i) roadAcceleration[i]=0;
    if (c.b(0x1f8)&8) {
        Matrix3 basis;
        for(unsigned i=0;i<9;++i) basis[i]=c.f(0x34+4*i);
        auto angular=c.vector(0x58);
        LimitAISlowYaw(angular,c.vector(0x434),basis,f.f(0x210));
        c.vector(0x58,angular);
    }
}

EXPORT void aiRecoveryDriving(unsigned char *car,unsigned char *performance,int const *globals,
    float heading,unsigned *randomState,unsigned variationFlags,float *roadAcceleration) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car};
    AIRecoveryParameters p{ReadAIDriving(car,performance,globals,heading,0,0),c.f(0x434),c.get<unsigned>(0x1e8),variationFlags};
    AILaunchRandom random{randomState[0],randomState[1]};
    auto brake=c.b(0x451);
    auto result=RecoverAIDrivingForces(brake,p,random);
    c.put(0x451,brake); c.vector(0x428,result.bodyAcceleration); c.vector(0x2dc,{0,result.yawAcceleration,0});
    c.put(0x510,result.frontSlip); c.put(0x514,result.rearSlip);
    randomState[0]=random.state;
    for(unsigned i=0;i<3;++i) roadAcceleration[i]=0;
    roadAcceleration[3]=1;
}

EXPORT void aiSlidingDriving(unsigned char *car,unsigned char *performance,int const *globals,
    float heading,unsigned *randomState,unsigned variationFlags,float *roadAcceleration) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car};
    AIRecoveryParameters p{ReadAIDriving(car,performance,globals,heading,0,0),c.f(0x434),c.get<unsigned>(0x1e8),variationFlags};
    p.rearWheelDamage={c.f(0x570),c.f(0x574)};
    AILaunchRandom random{randomState[0],randomState[1]};
    auto brake=c.b(0x451);
    auto result=SlidingAIDrivingForces(brake,p,random);
    c.put(0x451,brake); c.vector(0x428,result.bodyAcceleration); c.vector(0x2dc,{0,result.yawAcceleration,0});
    c.put(0x510,result.frontSlip); c.put(0x514,result.rearSlip);
    randomState[0]=random.state;
    for(unsigned i=0;i<3;++i) roadAcceleration[i]=0;
    roadAcceleration[3]=1;
}

EXPORT void aiGears(unsigned char *car,unsigned char *performance,float speedLimit,int elapsedTicks) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car},f{performance};
    AIGearState state{c.b(0x453),c.b(0x44e),c.i(0x4e0),c.i(0x5d8)};
    AIGearParameters p;
    p.gearCount=f.i(0xc); p.idleRPM=f.i(0x174); p.redlineRPM=f.i(0x178); p.shiftDelay=f.i(0x14);
    for (unsigned i=0;i<8;++i) p.rpmPerSpeed[i]=f.f(0x98+4*i);
    p.desiredSpeed=c.f(0x804); p.roadSpeed=c.f(0x824); p.speedLimit=speedLimit;
    p.reversing=c.i(0x834)==1; p.elapsedTicks=elapsedTicks;
    UpdateAIGears(state,p);
    c.put(0x453,state.gear); c.put(0x44e,state.requestedGear);
    c.put(0x4e0,state.rpm); c.put(0x5d8,state.shiftTicks);
}

EXPORT void aiLateralTarget(unsigned char *car,float maximumChange,float profileOffset) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car};
    AILateralTarget target{c.f(0x808),c.f(0x828)};
    UpdateAILateralTarget(target,maximumChange,(c.b(0x5a9)&0x80)!=0,profileOffset);
    c.put(0x808,target.requested); c.put(0x828,target.applied);
}

EXPORT void aiMotion(unsigned char *car,float const *globals) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car};
    VehicleHandlingState s;
    s.acceleration=c.vector(0x428); s.angularAcceleration=c.vector(0x2dc);
    s.input.velocity=c.vector(0x14); s.input.angularVelocity=c.vector(0x58); s.input.steering=c.i(0x464);
    Matrix3 body,road;
    for (unsigned i=0;i<9;++i) { body[i]=c.f(0x34+4*i); road[i]=c.f(0xa4+4*i); }
    AIMotionParameters p{{globals[0],globals[1],globals[2]},globals[3],int(globals[4]),globals[5],globals[6],(c.b(0x1f9)&2)!=0};
    IntegrateAIMotion(s,body,road,p);
    c.vector(0x2d0,s.worldAcceleration); c.vector(0x2dc,s.angularAcceleration);
    c.vector(0x14,s.input.velocity); c.vector(0x58,s.input.angularVelocity); c.put(0x464,s.input.steering);
}

EXPORT void collisionDamage(unsigned char *car,int damageMode,int rearEngine) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car};
    VehicleDamage damage;
    for (unsigned i=0;i<4;++i) { damage.suspension[i]=c.f(0x558+4*i); damage.wheels[i]=c.f(0x568+4*i); }
    damage.aerodynamics=c.f(0x578); damage.engine=c.f(0x57c);
    RoadBodyState body; body.position=c.vector(8);
    for (unsigned i=0;i<9;++i) body.basis[i]=c.f(0x34+4*i);
    RoadCollisionEvent event{c.f(0x1ac),c.vector(0x1bc),c.vector(0x1b0),c.get<std::uint32_t>(0x1c8),c.get<std::uint32_t>(0x1a8)};
    ApplyCollisionDamage(damage,body,event,{c.i(0x1cc),damageMode,(c.b(0x1f8)&1)!=0,rearEngine!=0,c.i(0x2ac)});
    for (unsigned i=0;i<4;++i) { c.put(0x558+4*i,damage.suspension[i]); c.put(0x568+4*i,damage.wheels[i]); }
    c.put(0x578,damage.aerodynamics); c.put(0x57c,damage.engine);
}

EXPORT void raceProgress(int *data) {
    using namespace OpenNFS::NFS4;
    RaceProgress progress{data[0],data[1],data[2],data[3]};
    UpdateLapCrossing(progress,data[4],data[5],data[6]!=0);
    UpdateRaceProgress(progress,data[4],data[5],data[6]!=0);
    data[0]=progress.previousRow; data[1]=progress.completedLaps;
    data[2]=progress.reverseCrossings; data[3]=progress.totalRowsTravelled;
}

EXPORT void resetVehicleHandling(unsigned char *car) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car};
    VehicleHandlingState s;
    s.input.direction.requestedGear=c.b(0x44e);
    s.input.direction.gear=c.b(0x453);
    s.input.direction.reversePedals=c.b(0x44f)!=0;
    s.worldAcceleration=c.vector(0x2d0); s.angularAcceleration=c.vector(0x2dc);
    s.localVelocity=c.vector(0x434); s.localAngularVelocity=c.vector(0x440);
    s.powertrain.wheelspin=c.i(0x4e4); s.slipRatio=c.f(0x500);
    s.tires.frontSlip=c.f(0x510); s.tires.rearSlip=c.f(0x514); s.motionState=c.i(0x2cc);
    ResetVehicleHandling(s);
    c.put(0x44e,s.input.direction.requestedGear); c.put(0x453,s.input.direction.gear);
    c.put(0x44f,std::uint8_t(s.input.direction.reversePedals));
    c.vector(0x2d0,s.worldAcceleration); c.vector(0x2dc,s.angularAcceleration);
    c.vector(0x434,s.localVelocity); c.vector(0x440,s.localAngularVelocity);
    c.put(0x4e4,s.powertrain.wheelspin); c.put(0x500,s.slipRatio);
    c.put(0x510,s.tires.frontSlip); c.put(0x514,s.tires.rearSlip); c.put(0x2cc,s.motionState);
}

EXPORT void resetRecoveryMotion(unsigned char *car, float leftWidth, float rightWidth, int rowCount, int reverse) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car};
    SimulationState s;
    RoadScene scene;
    scene.rows.resize(rowCount);
    s.preparedRoad.contact.row=c.i(0xf8);
    auto &row=scene.rows.at(s.preparedRoad.contact.row);
    row.leftLaneWidth=leftWidth; row.rightLaneWidth=rightWidth;
    s.road.roadOffset=c.f(0x1a0);
    s.collision.body.angularVelocity=c.vector(0x58);
    s.handling.acceleration=c.vector(0x428);
    s.tireDisableTicks=c.i(0x470); s.lane=c.i(0x5c4);
    s.collision.event={c.f(0x1ac),c.vector(0x1bc),c.vector(0x1b0),c.get<std::uint32_t>(0x1c8),c.get<std::uint32_t>(0x1a8)};
    s.collisionStep.cooldown=c.i(0x1cc);
    s.road.landing.airborneTicks=c.h(0x1a4); s.road.leftRoad=c.b(0x1a6)!=0;
    s.road.oscillation={c.f(0x91c),c.i(0x920),c.f(0x924),c.i(0x928)};
    s.handling.aerodynamicBalance=c.f(0x970);
    s.raceProgress={c.i(0xf0),c.i(0x1fc),c.i(0x200),c.i(0xf4)};
    ResetRecoveryMotion(s,scene,reverse!=0);
    c.vector(0x58,s.collision.body.angularVelocity); c.vector(0x428,s.handling.acceleration);
    c.put(0x470,s.tireDisableTicks); c.put(0x5c4,s.lane);
    c.put(0x1ac,s.collision.event.impact); c.vector(0x1bc,s.collision.event.point);
    c.vector(0x1b0,s.collision.event.impulse); c.put(0x1c8,s.collision.event.flags);
    c.put(0x1a8,s.collision.event.otherObject); c.put(0x1cc,s.collisionStep.cooldown);
    c.put(0x1a4,s.road.landing.airborneTicks); c.put(0x1a6,std::uint8_t(s.road.leftRoad));
    c.put(0x91c,s.road.oscillation.pitchAmplitude); c.put(0x920,s.road.oscillation.pitchTicks);
    c.put(0x924,s.road.oscillation.rollAmplitude); c.put(0x928,s.road.oscillation.rollTicks);
    c.put(0x970,s.handling.aerodynamicBalance);
    c.put(0xf0,s.raceProgress.previousRow); c.put(0x1fc,s.raceProgress.completedLaps);
    c.put(0x200,s.raceProgress.reverseCrossings); c.put(0xf4,s.raceProgress.totalRowsTravelled);
    // The handling subroutine is also tested separately over the full car buffer.
    resetVehicleHandling(car);
}

static void ReadVehicleHandling(unsigned char *car,unsigned char *performance,unsigned char *tuning,float const *g,
    OpenNFS::NFS4::VehicleHandlingState &s,OpenNFS::NFS4::VehicleHandlingParameters &p) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car},f{performance},t{tuning};
    auto &d=s.input.direction;
    d={c.b(0x44c),c.b(0x44d),c.b(0x44e),c.b(0x453),c.b(0x450),c.b(0x451),c.b(0x44f)!=0,c.vector(0x434)};
    s.input.gears={c.b(0x453),c.b(0x452),c.b(0x454)!=0,c.h(0x458)};
    s.input.requestedSteering=c.i(0x460); s.input.steering=c.i(0x464); s.input.handbrake=c.b(0x455)!=0;
    s.input.velocity=c.vector(0x14); s.input.angularVelocity=c.vector(0x58);
    s.input.throttle=c.f(0x550); s.input.brake=c.f(0x54c); s.input.steeringMagnitude=c.f(0x548);
    s.acceleration=c.vector(0x428); s.surfaceGrip=c.f(0x204);
    s.powertrain.rpm=c.i(0x4e0); s.powertrain.wheelspin=c.i(0x4e4); s.powertrain.engineBrakingState=c.i(0x4e8); s.powertrain.engineDamage=c.f(0x57c);
    s.tires={c.f(0x510),c.f(0x514),c.i(0x45c),c.i(0x4ec)};
    s.localVelocity=c.vector(0x434); s.localAngularVelocity=c.vector(0x440);
    s.worldAcceleration=c.vector(0x2d0); s.angularAcceleration=c.vector(0x2dc);
    s.slipRatio=c.f(0x500); s.planarSpeed=c.f(0x4f4); s.loadTransfer=c.f(0x50c);
    s.aerodynamicBalance=c.f(0x970); s.motionState=c.i(0x2cc);
    for (unsigned i=0;i<4;++i) { s.grip.surface[i]=c.f(0x528+4*i); s.grip.downforce[i]=c.f(0x518+4*i); }
    bool tuningEnabled=g[0]!=0,automatic=g[1]!=0,airborne=c.h(0x1a4)!=0;
    p.input.direction={t.i(0x38)!=0,automatic,c.b(0x46f)!=0,g[2]!=0,int(g[3]),int(g[4]),s.powertrain.rpm,f.i(0x174)};
    p.input.gears.gearCount=f.i(0xc); p.input.gears.redlineRPM=f.i(0x178); p.input.gears.shiftDelay=f.h(0x14);
    p.input.gears.maximumSpeed=f.f(0x17c);
    for(unsigned i=0;i<8;++i) {
        p.input.gears.rpmPerSpeed[i]=f.f(0x98+4*i); p.input.gears.speedPerRPM[i]=c.f(0x498+4*i);
        p.input.brakeRise[i]=f.f(0x1a4+4*i); p.input.brakeRelease[i]=f.f(0x1c4+4*i);
        p.powertrain.torqueMultiplier[i]=c.f(0x4b8+4*i); p.powertrain.shiftRPM[i]=f.i(0x18+4*i); p.powertrain.brakingShiftRPM[i]=f.i(0x38+4*i);
    }
    p.input.tuningEnabled=tuningEnabled; p.input.smoothBrakes=t.i(0x34)!=0; p.input.smoothSteering=t.i(0x2c)!=0;
    p.input.airborne=airborne; p.input.throttleReleaseTune=t.f(0x44); p.input.steeringRise=f.f(0x1f4); p.input.steeringReturn=f.f(0x1f8);
    p.powertrain.gears=p.input.gears;
    for(unsigned i=0;i<21;++i) p.powertrain.torque[i]=f.f(0x118+4*i);
    p.powertrain.idleRPM=f.i(0x174); p.powertrain.spoilerFunctionType=f.i(0x254); p.powertrain.raceMode=int(g[5]);
    p.powertrain.automatic=automatic; p.powertrain.tuningEnabled=tuningEnabled; p.powertrain.airborne=airborne; p.powertrain.stopped=p.input.direction.stopped;
    p.powertrain.damageAllowed=!(c.i(0x1f8)&0x20) && g[4]<g[3] && !((c.i(0x1f8)&1) && (c.i(0x2ac)==3 || c.i(0x2ac)==4));
    p.powertrain.suppressOverrunDamage=t.i(0x20)==1; p.powertrain.weather=c.i(0xe0); p.powertrain.accelerationMode=t.i(0x10);
    p.powertrain.dragCoefficient=c.f(0x4d8); p.powertrain.aerodynamicDamage=c.f(0x578); p.powertrain.dragTune=t.f(0x50); p.powertrain.engineBraking=f.f(0x208);
    for(unsigned i=0;i<4;++i) { p.grip.wheelSurfaces[i]=int(g[10+i]); p.suspensionDamage[i]=c.f(0x558+4*i); p.wheelDamage[i]=c.f(0x568+4*i); }
    p.grip.bodySurface=c.i(0x1d8); p.grip.airborne=airborne; p.grip.blendSurfaceGrip=c.i(0x4dc)!=0;
    p.grip.assistedGrip=g[6]!=0; p.grip.gripCheat=g[7]!=0; p.grip.adaptiveDownforce=f.i(0x254)==1;
    p.grip.weather=c.i(0xe0); p.grip.roadNormalY=c.f(0xb4); p.grip.downforce=f.f(0x204); p.grip.aerodynamicDamage=c.f(0x578);
    p.tires.weather=c.i(0xe0); p.tires.raceTick=int(g[3]); p.tires.assistedGrip=g[6]!=0; p.tires.tuningEnabled=tuningEnabled;
    p.tires.redlineRPM=f.i(0x178); p.tires.gripLoss=c.f(0x538+4*c.i(0xe0)); p.tires.gearingTune=t.f(0x54); p.tires.maximumSlip=c.f(0x544);
    p.tires.surfaceGrip=c.f(0x204); p.tires.antiLockBrakes=f.b(0x188)!=0; p.tires.lateralGripMultiplier=f.f(0x1fc);
    p.tires.minimumSteeringAcceleration=f.f(0x1f0); p.tires.understeerGradient=f.f(0x200); p.tires.planarSpeed=c.f(0x19c);
    for(unsigned i=0;i<9;++i) p.handlingFrame[i]=c.f(0x148+4*i);
    p.localGravity={g[14],g[15],g[16]}; p.bodyMass=c.f(0x20); p.inverseYawInertia=c.f(0x74); p.turningCircleRadius=f.f(0x210);
    p.driveFrontFraction=f.f(0x184); p.brakeStrength=f.f(0x18c); p.brakeFrontFraction=f.f(0x190); p.gripFrontFraction=f.f(0x1e8);
    p.brakingDrag=f.f(0x204); p.loadTransferScale=f.f(0x20c); p.disableTires=c.i(0x470)!=0; p.enhancedBrakes=g[8]!=0;
}

static void WriteVehicleHandling(unsigned char *car,OpenNFS::NFS4::VehicleHandlingState const &s) {
    OriginalBuffer c{car};
    auto const &d=s.input.direction;
    c.put(0x44c,d.throttleRequest); c.put(0x44d,d.brakeRequest); c.put(0x44e,d.requestedGear); c.put(0x44f,std::uint8_t(d.reversePedals));
    c.put(0x450,d.throttleInput); c.put(0x451,d.brakeInput); c.put(0x452,s.input.gears.previousGear); c.put(0x453,s.input.gears.gear);
    c.put(0x454,std::uint8_t(s.input.gears.downshift)); c.put(0x455,std::uint8_t(s.input.handbrake)); c.put(0x458,s.input.gears.shiftTicks);
    c.put(0x45c,s.tires.handbrakeTicks); c.put(0x464,s.input.steering);
    c.put(0x4e0,s.powertrain.rpm); c.put(0x4e4,s.powertrain.wheelspin); c.put(0x4e8,s.powertrain.engineBrakingState); c.put(0x57c,s.powertrain.engineDamage);
    c.put(0x510,s.tires.frontSlip); c.put(0x514,s.tires.rearSlip); c.put(0x4ec,s.tires.slipCounter);
    c.put(0x548,s.input.steeringMagnitude); c.put(0x54c,s.input.brake); c.put(0x550,s.input.throttle);
    c.vector(0x14,s.input.velocity); c.vector(0x58,s.input.angularVelocity); c.vector(0x434,s.localVelocity); c.vector(0x440,s.localAngularVelocity);
    c.vector(0x428,s.acceleration); c.vector(0x2d0,s.worldAcceleration); c.vector(0x2dc,s.angularAcceleration);
    c.put(0x50c,s.loadTransfer); c.put(0x970,s.aerodynamicBalance); c.put(0x2cc,s.motionState);
    for(unsigned i=0;i<4;++i) { c.put(0x528+4*i,s.grip.surface[i]); c.put(0x518+4*i,s.grip.downforce[i]); }
}

EXPORT void aiStopped(unsigned char *car) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car};
    VehicleHandlingState s;
    s.tires={c.f(0x510),c.f(0x514),c.i(0x45c),c.i(0x4ec)};
    s.powertrain.wheelspin=c.i(0x4e4); s.slipRatio=c.f(0x500);
    s.input.steering=c.i(0x464); s.input.direction.throttleInput=c.b(0x450);
    s.input.direction.brakeInput=c.b(0x451); s.input.gears.downshift=c.b(0x454)!=0;
    s.input.handbrake=c.b(0x455)!=0;
    s.localVelocity=c.vector(0x434); s.localAngularVelocity=c.vector(0x440);
    s.input.velocity=c.vector(0x14); s.input.angularVelocity=c.vector(0x58);
    Matrix3 basis;
    for(unsigned i=0;i<9;++i) basis[i]=c.f(0x34+4*i);
    HoldStoppedAI(s,basis,c.h(0x1a4)!=0,c.f(0x80),c.f(0x19c));
    c.put(0x510,s.tires.frontSlip); c.put(0x514,s.tires.rearSlip); c.put(0x4ec,s.tires.slipCounter);
    c.put(0x4e4,s.powertrain.wheelspin); c.put(0x500,s.slipRatio);
    c.put(0x464,s.input.steering); c.put(0x450,s.input.direction.throttleInput); c.put(0x451,s.input.direction.brakeInput);
    c.put(0x454,std::uint8_t(s.input.gears.downshift)); c.put(0x455,std::uint8_t(s.input.handbrake));
    c.vector(0x434,s.localVelocity); c.vector(0x440,s.localAngularVelocity);
    c.vector(0x14,s.input.velocity); c.vector(0x58,s.input.angularVelocity);
}

EXPORT void vehicleHandling(unsigned char *car,unsigned char *performance,unsigned char *tuning,float const *g) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car};
    VehicleHandlingState s;
    VehicleHandlingParameters p;
    ReadVehicleHandling(car,performance,tuning,g,s,p);
    if (g[9]!=0) {
        PlayerHandlingParameters player;
        player.vehicle=p; player.roadAlignment=c.f(0x80); player.clearance=c.f(0xdc); player.friction=c.f(0x2c);
        player.disabled=c.b(5)!=0;
        for(unsigned i=0;i<9;++i) player.roadFrame[i]=c.f(0xa4+4*i);
        StepPlayerHandling(s,player);
        c.put(0x204,s.surfaceGrip); c.put(0x500,s.slipRatio); c.put(0x4f4,s.planarSpeed);
    } else StepVehicleHandling(s,p);
    WriteVehicleHandling(car,s);
}

EXPORT int aiDrivingStep(unsigned char *car,unsigned char *performance,int const *globals,
    unsigned char *roadRows,unsigned count,int reversed,int tick,unsigned *randomState,int remoteController) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car},f{performance},r{roadRows};
    unsigned const row=c.get<unsigned>(0xf8);
    aiLateralTarget(car,.2f,0);
    aiGears(car,performance,OriginalRoadSpeedLimit(0,int(row)),1);
    aiReverse(car,-1,0,tick);
    auto centre=r.vector(row*0x54),position=c.vector(8);
    Vector3 direction{centre.x-position.x,centre.y-position.y,centre.z-position.z};
    c.vector(0x80c,direction);
    auto heading=CalculateAIHeading(c.i(0x208),direction);
    RoadScene scene; scene.rows.resize(count);
    for(unsigned i=0;i<count;++i) {
        for(unsigned axis=0;axis<3;++axis) scene.rows[i].basis[axis]=r.f(i*0x54+0x24+4*axis);
        scene.rows[i].leftLaneWidth=r.f(i*0x54+0x38); scene.rows[i].rightLaneWidth=r.f(i*0x54+0x3c);
        scene.rows[i].leftLaneCount=r.i(i*0x54+0x44); scene.rows[i].rightLaneCount=r.i(i*0x54+0x48);
    }
    auto lookahead=AILookaheadLateralSpeed(c.vector(0x14),scene,row,(c.b(0x5a9)&2)!=0,reversed!=0);
    AIRecoveryParameters p{ReadAIDriving(car,performance,globals,heading.errorTurns,lookahead,reversed),
        c.f(0x434),c.get<unsigned>(0x1e8),unsigned(tick),{c.f(0x570),c.f(0x574)}};
    VehicleHandlingState state;
    state.localVelocity=c.vector(0x434); state.localAngularVelocity=c.vector(0x440);
    state.input.velocity=c.vector(0x14); state.input.angularVelocity=c.vector(0x58);
    state.input.steering=c.i(0x464); state.input.direction.brakeInput=c.b(0x451);
    state.tires.frontSlip=c.f(0x510); state.tires.rearSlip=c.f(0x514);
    Matrix3 body,road;
    for(unsigned i=0;i<9;++i) { body[i]=c.f(0x34+i*4); road[i]=c.f(0xa4+i*4); }
    AILaunchRandom random{randomState[0],randomState[1]};
    auto mode=StepAIDriving(state,p,{c.i(0x834)==1,tick,c.i(0x5e8),f.f(0x210),1.0f/32,1,remoteController!=0},scene.rows[row],body,road,random);
    randomState[0]=random.state;
    c.put(0x451,state.input.direction.brakeInput); c.put(0x464,state.input.steering);
    c.put(0x510,state.tires.frontSlip); c.put(0x514,state.tires.rearSlip);
    c.vector(0x428,state.acceleration); c.vector(0x2dc,state.angularAcceleration); c.vector(0x2d0,state.worldAcceleration);
    c.vector(0x14,state.input.velocity); c.vector(0x58,state.input.angularVelocity);
    return int(mode);
}

EXPORT int aiPrepare(unsigned char *car,int idleRPM,int raceRunning) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car};
    VehicleHandlingState s;
    s.input.velocity=c.vector(0x14); s.input.angularVelocity=c.vector(0x58);
    s.localVelocity=c.vector(0x434); s.localAngularVelocity=c.vector(0x440);
    s.powertrain.rpm=c.i(0x4e0); s.powertrain.wheelspin=c.i(0x4e4);
    s.slipRatio=c.f(0x500); s.tires={c.f(0x510),c.f(0x514),0,c.i(0x4ec)}; s.motionState=c.i(0x2cc);
    Matrix3 body,road;
    for(unsigned i=0;i<9;++i) { body[i]=c.f(0x34+i*4); road[i]=c.f(0xa4+i*4); }
    auto dispatch=PrepareAIHandling(s,{(c.b(0x5a8)&4)!=0,c.b(5)!=0,raceRunning!=0,c.h(0x1a4)!=0,
        (c.b(0x1f9)&2)!=0,(c.b(0x5a8)&0x80)!=0,c.f(0x80),c.f(0xdc),c.f(0x2c),idleRPM,c.i(0x800)},body,road);
    c.vector(0x14,s.input.velocity); c.vector(0x58,s.input.angularVelocity);
    c.vector(0x434,s.localVelocity); c.vector(0x440,s.localAngularVelocity);
    c.put(0x4e0,s.powertrain.rpm); c.put(0x4e4,s.powertrain.wheelspin); c.put(0x500,s.slipRatio);
    c.put(0x510,s.tires.frontSlip); c.put(0x514,s.tires.rearSlip); c.put(0x4ec,s.tires.slipCounter); c.put(0x2cc,s.motionState);
    return int(dispatch);
}

EXPORT int aiController(unsigned char *car,unsigned char *performance,int const *globals,
    unsigned char *roadRows,unsigned count,int reversed,int tick,int running,unsigned *randomState) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car},f{performance},r{roadRows};
    RoadScene scene; scene.rows.resize(count);
    for(unsigned i=0;i<count;++i) {
        auto &row=scene.rows[i]; row.position=r.vector(i*0x54);
        for(unsigned axis=0;axis<3;++axis) row.basis[axis]=r.f(i*0x54+0x24+4*axis);
        row.leftLaneWidth=r.f(i*0x54+0x38); row.rightLaneWidth=r.f(i*0x54+0x3c);
        row.leftLaneCount=r.i(i*0x54+0x44); row.rightLaneCount=r.i(i*0x54+0x48);
    }
    VehicleHandlingState handling; VehicleHandlingParameters unused;
    unsigned char tuning[0x100]{}; float g[17]{};
    ReadVehicleHandling(car,performance,tuning,g,handling,unused);
    AIControllerState state;
    state.gearShiftTicks=c.i(0x5d8); state.lateral={c.f(0x808),c.f(0x828)};
    state.reverse={c.i(0x834)==1,(c.b(0x5a8)&0x40)!=0,c.i(0x830)};
    state.targeting={c.i(0x838),c.i(0x5e4),c.f(0x828)}; state.targetDirection=c.vector(0x80c);
    AIControllerParameters p;
    p.preparation={(c.b(0x5a8)&4)!=0,c.b(5)!=0,running!=0,c.h(0x1a4)!=0,
        (c.b(0x1f9)&2)!=0,(c.b(0x5a8)&0x80)!=0,c.f(0x80),c.f(0xdc),c.f(0x2c),f.i(0x174),c.i(0x800)};
    p.forces={ReadAIDriving(car,performance,globals,0,0,reversed),c.f(0x434),c.get<unsigned>(0x1e8),unsigned(tick),{c.f(0x570),c.f(0x574)}};
    p.driving.raceTick=tick; p.driving.recoveryUntilTick=c.i(0x5e8); p.driving.turningCircleRadius=f.f(0x210);
    p.gears.gearCount=f.i(0xc); p.gears.idleRPM=f.i(0x174); p.gears.redlineRPM=f.i(0x178); p.gears.shiftDelay=f.i(0x14);
    p.gears.speedLimit=OriginalRoadSpeedLimit(0,c.i(0xf8));
    for(unsigned i=0;i<8;++i) p.gears.rpmPerSpeed[i]=f.f(0x98+4*i);
    p.road.row=c.get<unsigned>(0xf8); p.road.position=c.vector(8); p.road.roadRight=c.vector(0xa4);
    p.targets.centreRoad=(c.b(0x5a9)&16)!=0; p.targets.lane=c.i(0x5c4);
    p.vehicleHeading=c.i(0x208); p.stopped=c.b(0x46f)!=0;
    Matrix3 body,road;
    for(unsigned i=0;i<9;++i) { body[i]=c.f(0x34+i*4); road[i]=c.f(0xa4+i*4); }
    AILaunchRandom random{randomState[0],randomState[1]};
    int recoveryCalls=0;
    AIRecoveryHandler recover;
    // This fixture exercises the real original rejection gate: tires disabled.
    // No native placement is needed, but handling must continue after rejection.
    if (c.i(0x470)!=0) recover=[&](AIControllerParameters &) { ++recoveryCalls; };
    auto action=StepAIController(state,handling,scene,p,{},body,road,random,recover);
    WriteVehicleHandling(car,handling); c.put(0x500,handling.slipRatio);
    c.put(0x5d8,state.gearShiftTicks); c.put(0x808,state.lateral.requested); c.put(0x828,state.lateral.applied);
    c.put(0x834,int(state.reverse.reversing)); c.put(0x830,state.reverse.endTick);
    c.put(0x5a8,std::uint8_t((c.b(0x5a8)&~0x40)|(state.reverse.timed ? 0x40 : 0)));
    c.put(0x838,state.targeting.offRoadTicks); c.put(0x5e4,state.targeting.recoveryAttempts); c.vector(0x80c,state.targetDirection);
    randomState[0]=random.state;
    return int(action)+10*recoveryCalls;
}

#include "../../src/Race/NFS4/AILanePolicy.h"
EXPORT float aiLanePolicy(float const *road, float offset, float radius, float halfWidth,
    int opposite,int reversed,int trafficSide,int disabled,int avoidance,int *scores,int *lanes) {
    using namespace OpenNFS::NFS4;
    RoadRow row;
    row.leftLaneWidth=road[0]; row.rightLaneWidth=road[1];
    row.leftLaneCount=int(road[2]); row.rightLaneCount=int(road[3]);
    row.leftWall=road[4]; row.rightWall=road[5];
    auto footprint=CalculateAILaneFootprint(row,offset,radius);
    lanes[0]=footprint.center; lanes[1]=footprint.left; lanes[2]=footprint.right;
    AILaneScores policy;
    for(unsigned i=0;i<45;++i) policy[i/3][i%3]=scores[i];
    ScoreAITrafficSide(policy,footprint.center,opposite!=0,reversed!=0,trafficSide,disabled!=0);
    lanes[3]=SelectAILane(policy,footprint.center);
    for(unsigned i=0;i<45;++i) scores[i]=policy[i/3][i%3];
    return AILaneTargetOffset(row,lanes[3],halfWidth,avoidance,opposite!=0);
}

#include "../../src/Race/NFS4/AITrafficObservation.h"
EXPORT void aiTrafficObservation(int const *data,unsigned count,unsigned self,unsigned rows,float speed,
    int opposite,int reversed,int *output) {
    using namespace OpenNFS::NFS4;
    std::vector<AIObservedVehicle> vehicles;
    for(unsigned i=0;i<count;++i) {
        auto const *v=data+i*6;
        vehicles.push_back({unsigned(v[0]),{v[1],v[2],v[3]},v[4]!=0,v[5]!=0});
    }
    auto const result=ObserveAITraffic(vehicles,self,rows,speed,opposite!=0,reversed!=0);
    unsigned offset=0;
    for(auto const *neighbors : {&result.ahead,&result.behind})
        for(auto const &neighbor : *neighbors) {
            output[offset++]=neighbor.vehicle ? int(*neighbor.vehicle) : -1;
            output[offset++]=neighbor.rowDistance;
            output[offset++]=neighbor.centered;
        }
    output[offset++]=result.searchRows;
    output[offset]=result.priorityBehind;
}

#include "../../src/Race/NFS4/AITrafficScoring.h"
EXPORT void aiTrafficScores(float ownSpeed,float desired,float const *speeds,int const *neighbors,int *scores) {
    using namespace OpenNFS::NFS4;
    AITrafficObservation traffic;
    AILaneScores policy;
    for(unsigned i=0;i<3;++i) {
        if(neighbors[i*3]) traffic.ahead[i].vehicle=i;
        traffic.ahead[i].rowDistance=neighbors[i*3+1];
        traffic.ahead[i].centered=neighbors[i*3+2]!=0;
    }
    for(unsigned i=0;i<45;++i) policy[i/3][i%3]=scores[i];
    ScoreAIClosingTraffic(policy,traffic,{speeds,3},ownSpeed,desired);
    ScoreAIAdjacentTraffic(policy,traffic);
    for(unsigned i=0;i<45;++i) scores[i]=policy[i/3][i%3];
}

#include "../../src/Race/NFS4/AIRoadScoring.h"
EXPORT int aiRoadScores(float const *rows,unsigned count,int const *context,float halfWidth,int avoidance,int *scores) {
    using namespace OpenNFS::NFS4;
    RoadScene scene; scene.rows.resize(count);
    for(unsigned i=0;i<count;++i) {
        auto &row=scene.rows[i]; auto const *p=rows+7*i;
        row.leftLaneWidth=p[0]; row.rightLaneWidth=p[1]; row.leftLaneCount=int(p[2]); row.rightLaneCount=int(p[3]);
        row.leftWall=p[4]; row.rightWall=p[5]; row.laneMask=unsigned(p[6]);
    }
    AILaneScores policy;
    for(unsigned i=0;i<45;++i) policy[i/3][i%3]=scores[i];
    AIRoadLaneContext parameters{unsigned(context[0]),unsigned(context[1]),context[2],context[3],halfWidth,
        context[4]!=0,context[5]!=0,context[6]!=0};
    ScoreAIRoadLanes(policy,avoidance,scene,parameters);
    for(unsigned i=0;i<45;++i) scores[i]=policy[i/3][i%3];
    return avoidance;
}

#include "../../src/Race/NFS4/AIDriverCaches.h"
EXPORT void aiDriverCaches(unsigned char *car,float const *road) {
    using namespace OpenNFS::NFS4;
    OriginalBuffer c{car};
    SimulationVehicle vehicle; auto &s=vehicle.state; auto &body=s.collision.body;
    body.position=c.vector(8); body.velocity=c.vector(0x14); body.half=c.vector(0x90);
    for(unsigned i=0;i<9;++i) { body.basis[i]=c.f(0x34+4*i); s.preparedRoad.frame.basis[i]=c.f(0xa4+4*i); s.road.handlingFrame[i]=c.f(0x148+4*i); }
    RoadScene scene; scene.rows.resize(1); auto &row=scene.rows[0];
    row.position={road[0],road[1],road[2]}; row.basis[6]=road[3]; row.basis[7]=road[4]; row.basis[8]=road[5];
    row.leftLaneWidth=road[6]; row.rightLaneWidth=road[7];
    AIDriverCaches cache; UpdateAIDriverCaches(cache,vehicle,scene,road[8]!=0);
    c.put(0x214,cache.laneRadius); c.put(0x818,cache.physical.lateralOffset); c.put(0x5c4,cache.lane);
    c.put(0x208,cache.physical.vehicleHeading); c.put(0x820,cache.physical.signedRoadSpeed); c.put(0x824,cache.physical.roadSpeed);
    c.put(0x554,int(cache.facingAgainstRace));
}

#include "../../src/Race/NFS4/AIDriverTargets.h"
#include "../../src/Race/NFS4/AIManeuverGates.h"
EXPORT void aiDriverTargets(float const *p,int const *g,int const *neighbors,float const *cars,int *scores,int *output) {
    using namespace OpenNFS::NFS4;
    AILaneScores policy;
    for(unsigned i=0;i<45;++i) policy[i/3][i%3]=scores[i];
    ResolveAIShoulderScores(policy,g[0]!=0);
    bool const start=IsAIStartRestricted(g[1],g[2]!=0,g[3],g[4]);
    AITrafficObservation traffic;
    std::array<AISlowVehicle,3> vehicles;
    for(unsigned i=0;i<3;++i) {
        vehicles[i]={unsigned(cars[2*i]),cars[2*i+1]};
        if(neighbors[2*i]) traffic.ahead[i].vehicle=i;
        traffic.ahead[i].rowDistance=neighbors[2*i+1];
    }
    output[0]=int(SelectAISlowTrafficRow(p[0],start,traffic,vehicles));
    RoadRow road; road.leftLaneWidth=p[1]; road.rightLaneWidth=p[2];
    output[1]=ShouldFollowAIRoadProfile(policy,road,g[5],g[6],p[3],p[4],g[7],start,g[8]!=0);
    for(unsigned i=0;i<45;++i) scores[i]=policy[i/3][i%3];
}

#include "../../src/Race/NFS4/AIManeuverScoring.h"
EXPORT void aiManeuverScores(float const *roads,unsigned count,float const *p,int const *g,
    float const *cars,int const *neighbors,int *scores) {
    using namespace OpenNFS::NFS4;
    RoadScene scene; scene.rows.resize(count);
    for(unsigned i=0;i<count;++i) {
        auto &r=scene.rows[i]; auto const *v=roads+8*i;
        r.basis[6]=v[0]; r.basis[7]=v[1]; r.basis[8]=v[2];
        r.leftLaneWidth=v[3]; r.rightLaneWidth=v[4]; r.leftLaneCount=int(v[5]); r.rightLaneCount=int(v[6]); r.laneMask=unsigned(v[7]);
    }
    AIManeuverParameters parameters;
    auto &target=parameters.road; target.row=unsigned(g[0]); target.roadSpeed=p[0];
    target.track=g[1]; target.oppositeDirection=g[2]!=0; target.reversedRace=g[3]!=0; target.reversing=g[4]!=0;
    parameters.fieldSize=g[5]; parameters.progress=g[6]; parameters.roadOrderIndex=g[7]; parameters.speedClass=g[8];
    parameters.blockingMode=g[9]; parameters.racerCount=g[10]; parameters.position=g[11];
    parameters.signedSpeed=p[1]; parameters.halfWidth=p[2]; parameters.desiredSpeed=p[3]; parameters.halfLength=p[4];
    AITrafficObservation traffic;
    std::array<AIManeuverVehicle,6> vehicles;
    for(unsigned i=0;i<6;++i) {
        vehicles[i]={cars[3*i],cars[3*i+1],cars[3*i+2]!=0};
        auto &neighbor=i<3 ? traffic.ahead[i] : traffic.behind[i-3];
        if(neighbors[3*i]) neighbor.vehicle=i;
        neighbor.rowDistance=neighbors[3*i+1]; neighbor.centered=neighbors[3*i+2]!=0;
    }
    AILaneScores policy;
    for(unsigned i=0;i<45;++i) policy[i/3][i%3]=scores[i];
    ScoreAIManeuvers(policy,scene,parameters,traffic,vehicles);
    for(unsigned i=0;i<45;++i) scores[i]=policy[i/3][i%3];
}

#include "../../src/Race/NFS4/AIManeuverGates.h"
EXPORT void aiManeuverGates(float const *roads,unsigned count,float const *p,int const *g,int *output) {
    using namespace OpenNFS::NFS4;
    RoadScene scene; scene.rows.resize(count);
    for(unsigned i=0;i<count;++i) {
        auto &r=scene.rows[i]; auto const *v=roads+8*i;
        r.basis[6]=v[0]; r.basis[7]=v[1]; r.basis[8]=v[2];
        r.leftLaneWidth=v[3]; r.rightLaneWidth=v[4]; r.leftLaneCount=int(v[5]); r.rightLaneCount=int(v[6]); r.laneMask=unsigned(v[7]);
    }
    AIRoadTargetParameters target; target.row=unsigned(g[0]); target.roadSpeed=p[0];
    target.track=g[1]; target.oppositeDirection=g[2]!=0; target.reversedRace=g[3]!=0; target.reversing=g[4]!=0;
    output[0]=RestrictAIManeuvers(scene,target,p[1],p[2]);
    output[1]=IsAIStartRestricted(g[5],g[3]!=0,g[6],g[7],g[8]);
}

#include "../../src/Race/NFS4/AIPreferredLane.h"
EXPORT void aiPreferredLane(int const *p,int const *widths,unsigned char const *lanes,int *scores) {
    using namespace OpenNFS::NFS4;
    RoadScene scene; scene.rows.resize(64);
    for(unsigned i=0;i<64;++i) {
        scene.rows[i].leftLaneCount=widths[i*2]; scene.rows[i].rightLaneCount=widths[i*2+1];
    }
    AIRoadProfile profile{{},{lanes,64},p[10]!=0};
    AIPreferredLaneParameters parameters{unsigned(p[0]),p[1],p[2],{p[3],p[4],p[5],false,p[6]},
        p[7]!=0,p[8]!=0,(p[9]&4)!=0,(p[9]&512)!=0};
    AILaneScores policy;
    for(unsigned i=0;i<45;++i) policy[i/3][i%3]=scores[i];
    ScoreAIPreferredLane(policy,scene,profile,parameters);
    for(unsigned i=0;i<45;++i) scores[i]=policy[i/3][i%3];
}

#include "../../src/Race/NFS4/AIFollowingPolicy.h"
EXPORT void aiFollowingPolicy(float *p,int const *context,float const *cars,int const *neighbors,int *scores,int *requested) {
    using namespace OpenNFS::NFS4;
    std::array<AIFollowingVehicle,6> vehicles;
    for(unsigned i=0;i<6;++i) {
        auto const *v=cars+5*i;
        vehicles[i]={v[0],v[1],v[2],v[3]!=0,v[4]!=0};
    }
    AITrafficObservation traffic;
    for(unsigned i=0;i<6;++i) {
        auto &neighbor=i<3 ? traffic.ahead[i] : traffic.behind[i-3];
        if(neighbors[i*3]) neighbor.vehicle=i;
        neighbor.rowDistance=neighbors[i*3+1]; neighbor.centered=neighbors[i*3+2]!=0;
    }
    AIFollowingParameters parameters{{p[0],p[1],p[2]},p[3],context[0],context[1],context[2]};
    if(context[3]>=0) parameters.followTarget=std::size_t(context[3]);
    p[3]=AdjustAIFollowingSpeed(parameters,traffic,vehicles);
    *requested=RequestAICloseFollowing(*requested!=0,parameters,traffic,context[4]!=0,context[5]!=0);
    AILaneScores policy;
    for(unsigned i=0;i<45;++i) policy[i/3][i%3]=scores[i];
    ScoreAIClearance(policy,p[2],traffic,vehicles);
    for(unsigned i=0;i<45;++i) scores[i]=policy[i/3][i%3];
}

#include "../../src/Race/NFS4/AISpeedPolicy.h"
EXPORT void aiSpeedPolicy(float const *f, int const *i, float *output) {
    using namespace OpenNFS::NFS4;
    AISpeedParameters p;
    p.profileSpeed=f[0]; p.oppositeSpeed=f[1]; p.performanceSpeed=f[2]; p.raceSpeedFactor=f[3]; p.speedBoost=f[4];
    p.driver={i[0],i[1],i[2],i[3]!=0,i[4]};
    p.catchUp={i[5]!=0,i[6]!=0,i[7],i[8],i[9],i[10],i[11],i[12],f[5],f[6],f[7],f[8]};
    p.raceTick=unsigned(i[13]); p.track=i[14]; p.gameMode=i[15]; p.surface=unsigned(i[16]); p.weather=unsigned(i[17]);
    p.reversedRace=i[18]!=0; p.oppositeDirection=i[19]!=0; p.blendSurfaceGrip=i[20]!=0; p.disableSpeedScaling=i[21]!=0;
    auto const result=CalculateAISpeed(p);
    output[0]=result.desiredSpeed; output[1]=result.multiplier;
}

#include "../../src/Race/NFS4/AILanePlanner.h"
EXPORT void aiLanePlan(float const *rows, float const *p, int const *cars, float const *speeds,
    int const *placed, float const *moving, float const *physical, int *output, float *motion) {
    using namespace OpenNFS::NFS4;
    RoadScene scene; scene.rows.resize(64);
    for (unsigned i=0;i<64;++i) {
        auto &row=scene.rows[i]; auto const *v=rows+13*i;
        row.position={v[0],v[1],v[2]}; row.basis[0]=v[3]; row.basis[1]=v[4]; row.basis[2]=v[5];
        row.leftLaneWidth=v[6]; row.rightLaneWidth=v[7];
        row.leftLaneCount=int(v[8]); row.rightLaneCount=int(v[9]);
        row.leftWall=v[10]; row.rightWall=v[11]; row.laneMask=unsigned(v[12]);
    }
    std::array<AIObservedVehicle,8> vehicles;
    std::array<AIPlacedHazard,8> fixed;
    std::array<AIMovingHazard,8> mobile;
    std::array<AIPhysicalObstacle,8> objects;
    for (unsigned i=0;i<8;++i) {
        auto const *v=cars+6*i; vehicles[i]={unsigned(v[0]),{v[1],v[2],v[3]},v[4]!=0,v[5]!=0};
        fixed[i]={unsigned(placed[3*i]),placed[3*i+1],placed[3*i+2]!=0};
        auto const *m=moving+5*i; mobile[i]={unsigned(m[0]),{m[1],m[2],m[3]},m[4]!=0};
        auto const *o=physical+3*i; objects[i]={unsigned(o[0]),o[1],o[2]};
    }
    AILanePlanningParameters parameters{std::size_t(p[0]),p[1],p[2],p[3],p[4],p[5],p[6],p[7],
        int(p[8]),int(p[9]),p[10]!=0,p[11]!=0,p[12]!=0,p[13]!=0,p[14]!=0,p[15]!=0,p[16]!=0};
    auto const plan=PlanAILanes(scene,parameters,vehicles,{speeds,8},fixed,mobile,objects);
    unsigned index=0;
    output[index++]=plan.footprint.center; output[index++]=plan.footprint.left; output[index++]=plan.footprint.right;
    output[index++]=plan.selectedLane; output[index++]=plan.avoidanceDirection;
    for (auto const &group:plan.scores) for (int score:group) output[index++]=score;
    for (auto const *neighbors:{&plan.traffic.ahead,&plan.traffic.behind})
        for (auto const &neighbor:*neighbors) {
            output[index++]=neighbor.vehicle ? int(*neighbor.vehicle) : -1;
            output[index++]=neighbor.rowDistance; output[index++]=neighbor.centered;
        }
    output[index]=plan.traffic.priorityBehind;
    motion[0]=plan.desiredSpeed; motion[1]=plan.lateralTarget;
}

#include "../../src/Race/NFS4/AIRaceDecision.h"
EXPORT void aiRaceDecision(float const *rows, float const *p, int const *cars, float const *speeds,
    int const *placed, float const *moving, float const *physical, float const *e, int *output, float *motion) {
    using namespace OpenNFS::NFS4;
    RoadScene scene; scene.rows.resize(64);
    for (unsigned i=0;i<64;++i) {
        auto &row=scene.rows[i]; auto const *v=rows+13*i;
        row.position={v[0],v[1],v[2]}; row.basis[0]=v[3]; row.basis[1]=v[4]; row.basis[2]=v[5];
        row.leftLaneWidth=v[6]; row.rightLaneWidth=v[7];
        row.leftLaneCount=int(v[8]); row.rightLaneCount=int(v[9]);
        row.leftWall=v[10]; row.rightWall=v[11]; row.laneMask=unsigned(v[12]);
    }
    std::array<AIObservedVehicle,8> vehicles;
    std::array<AIPlacedHazard,8> fixed;
    std::array<AIMovingHazard,8> mobile;
    std::array<AIPhysicalObstacle,8> objects;
    for (unsigned i=0;i<8;++i) {
        auto const *v=cars+6*i; vehicles[i]={unsigned(v[0]),{v[1],v[2],v[3]},v[4]!=0,v[5]!=0};
        fixed[i]={unsigned(placed[3*i]),placed[3*i+1],placed[3*i+2]!=0};
        auto const *m=moving+5*i; mobile[i]={unsigned(m[0]),{m[1],m[2],m[3]},m[4]!=0};
        auto const *o=physical+3*i; objects[i]={unsigned(o[0]),o[1],o[2]};
    }
    AILanePlanningParameters parameters{std::size_t(p[0]),p[1],p[2],p[3],p[4],p[5],p[6],p[7],
        int(p[8]),int(p[9]),p[10]!=0,p[11]!=0,p[12]!=0,p[13]!=0,p[14]!=0,p[15]!=0,p[16]!=0};
    AIRaceDecisionParameters context; context.lane=parameters;
    context.speed.profileSpeed=e[1]; context.speed.oppositeSpeed=e[2]; context.speed.performanceSpeed=e[3];
    context.speed.raceSpeedFactor=e[4]; context.speed.speedBoost=e[5];
    context.speed.driver={int(e[6]),int(e[7]),int(e[8]),e[9]!=0,int(e[10])};
    context.drivingStyle=int(e[9]); context.speed.gameMode=int(e[11]); context.speed.surface=unsigned(e[12]);
    context.speed.weather=unsigned(e[13]); context.speed.blendSurfaceGrip=e[14]!=0;
    context.speed.disableSpeedScaling=e[15]!=0; context.speed.raceTick=unsigned(e[16]);
    context.fieldSize=int(e[17]); context.progress=int(e[18]); context.roadOrderIndex=int(e[19]);
    context.blockingMode=int(e[20]); context.racerCount=int(e[21]); context.position=int(e[22]);
    context.followState=int(e[23]); if(e[24]>=0) context.followTarget=std::size_t(e[24]);
    context.stopRequested=e[25]!=0; context.profileFollowing=e[26]!=0; context.nearbyPursuit=e[27]!=0;
    context.closeFollowingDisabled=e[28]!=0; context.remoteVehicle=e[29]!=0; context.previousSpeedMultiplier=e[30];
    std::array<float,64> offsets; offsets.fill(e[0]);
    std::array<std::uint8_t,64> profileLanes; profileLanes.fill(7<<4);
    AIRoadProfile profile{offsets,profileLanes,e[31]!=0};
    std::array<AIRaceVehicleSnapshot,8> snapshots;
    for(unsigned i=0;i<8;++i) snapshots[i]={vehicles[i],speeds[i],std::abs(speeds[i]),2,false,false};
    snapshots[parameters.self].absoluteSpeed=parameters.roadSpeed;
    snapshots[parameters.self].playerVehicle=parameters.playerVehicle;
    auto const decision=DecideAIRace(scene,profile,context,snapshots,fixed,mobile,objects);
    auto const &plan=decision.lane;
    unsigned index=0;
    output[index++]=plan.footprint.center; output[index++]=plan.footprint.left; output[index++]=plan.footprint.right;
    output[index++]=plan.selectedLane; output[index++]=plan.avoidanceDirection;
    for (auto const &group:plan.scores) for (int score:group) output[index++]=score;
    for (auto const *neighbors:{&plan.traffic.ahead,&plan.traffic.behind})
        for (auto const &neighbor:*neighbors) {
            output[index++]=neighbor.vehicle ? int(*neighbor.vehicle) : -1;
            output[index++]=neighbor.rowDistance; output[index++]=neighbor.centered;
        }
    output[index++]=plan.traffic.priorityBehind;
    output[index++]=int(decision.specifiedRow); output[index++]=decision.closeFollowing; output[index]=decision.profileFollowing;
    motion[0]=plan.desiredSpeed; motion[1]=plan.lateralTarget; motion[2]=decision.speedMultiplier;
}

#include "../../src/Race/NFS4/AIHazardScoring.h"
EXPORT void aiHazardScores(float const *rows,unsigned count,float *p,int const *placed,float const *moving,
    float const *physical,int *scores) {
    using namespace OpenNFS::NFS4;
    RoadScene scene; scene.rows.resize(count);
    for(unsigned i=0;i<count;++i) {
        auto &row=scene.rows[i]; auto const *v=rows+8*i;
        row.position={v[0],v[1],v[2]}; row.basis[0]=v[3]; row.basis[1]=v[4]; row.basis[2]=v[5];
        row.leftLaneWidth=v[6]; row.rightLaneWidth=v[7];
    }
    AIHazardContext context{unsigned(p[0]),int(p[1]),p[2]!=0,p[3]!=0,p[4],p[5],p[6]!=0};
    std::array<AIPlacedHazard,8> fixed;
    std::array<AIMovingHazard,8> mobile;
    std::array<AIPhysicalObstacle,8> objects;
    for(unsigned i=0;i<8;++i) {
        fixed[i]={unsigned(placed[3*i]),placed[3*i+1],placed[3*i+2]!=0};
        auto const *m=moving+5*i; mobile[i]={unsigned(m[0]),{m[1],m[2],m[3]},m[4]!=0};
        auto const *o=physical+3*i; objects[i]={unsigned(o[0]),o[1],o[2]};
    }
    AILaneScores policy;
    for(unsigned i=0;i<45;++i) policy[i/3][i%3]=scores[i];
    ScoreAIPlacedHazards(policy,p[7],count,context,fixed);
    ScoreAIMovingHazards(policy,scene,context,mobile);
    ScoreAIPhysicalObstacles(policy,p[7],scene,context,objects);
    for(unsigned i=0;i<45;++i) scores[i]=policy[i/3][i%3];
}
