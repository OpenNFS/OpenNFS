#include "../../src/Physics/NFS4/NFS4Vehicle.h"
#include <cstring>
#include "../../src/Race/NFS4/RaceProgress.h"
#include "../../src/Physics/NFS4/NFS4Damage.h"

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
