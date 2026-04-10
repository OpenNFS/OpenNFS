// Persistent oracle fixture. Only initialization crosses from the original byte
// layout into production state; subsequent ticks evolve independently.
namespace {
    using namespace OpenNFS::NFS4;
    SimulationVehicle traceVehicle;
    RoadScene traceRoad;
    OriginalRandom traceRandom;

    void WriteTraceContact(OriginalBuffer c, unsigned offset, RoadContact const &contact) {
        c.put(offset,contact.row); c.put(offset+4,contact.block);
        c.vector(offset+8,contact.queryPosition); c.vector(offset+0x24,contact.normal);
        c.vector(offset+0x30,contact.forward);
        unsigned const index=contact.block*32+unsigned(contact.polygon);
        c.put(offset+0x40,contact.polygon<0 ? 0u : 0x10006000u+index*13);
        c.put(offset+0x44,contact.polygon<0 ? 0u : 0x10007000u+index*24);
        for (unsigned i=0;i<4;++i)
            c.put(offset+0x14+4*i,contact.polygon<0 ? 0u : 0x10004000u+index*48+i*12);
        c.put(offset+0x48,std::uint16_t(contact.rowChanged));
        c.put(offset+0x4a,std::uint16_t(contact.polygonChanged)); c.put(offset+0x4c,contact.outsideSide);
    }

    void WriteSimulationTrace(unsigned char *car) {
        OriginalBuffer c{car};
        auto const &s=traceVehicle.state;
        auto const &b=s.collision.body;
        WriteVehicleHandling(car,s.handling);
        c.vector(8,b.position); c.vector(0x14,b.velocity); c.vector(0x58,b.angularVelocity);
        c.put(0x20,b.mass); c.put(0x24,b.inverseMass); c.put(0x28,b.bodyResponse);
        c.vector(0x64,b.inertia); c.vector(0x70,{1/b.inertia.x,1/b.inertia.y,1/b.inertia.z});
        c.vector(0x7c,b.normalInBody); c.put(0x88,s.normalizationTicks); c.put(0x8c,s.accumulatedTurns);
        c.vector(0x90,b.half); c.put(0x9c,s.collision.radius); c.put(0xa0,b.shape);
        for (unsigned i=0;i<9;++i) {
            c.put(0x34+4*i,b.basis[i]); c.put(0xa4+4*i,s.preparedRoad.frame.basis[i]);
            c.put(0x148+4*i,s.road.handlingFrame[i]);
        }
        c.vector(0xc8,s.preparedRoad.frame.point); c.put(0xd4,s.preparedRoad.heading);
        c.put(0xd8,s.road.roadHeight); c.put(0xdc,b.clearance); c.put(0xe0,s.preparedRoad.weather);
        c.vector(0xe4,s.preparedRoad.lastRoadPosition);
        WriteTraceContact(c,0xf8,s.preparedRoad.contact);
        for (unsigned i=0;i<4;++i) {
            c.vector(0x16c+12*i,s.road.wheelContacts[i]);
            WriteTraceContact(c,0x2e8+0x50*i,s.wheelRoads[i]);
            c.put(0x558+4*i,s.damage.suspension[i]); c.put(0x568+4*i,s.damage.wheels[i]);
        }
        c.put(0x19c,b.planarSpeed); c.put(0x1a0,s.road.roadOffset);
        c.put(0x1a4,s.road.landing.airborneTicks); c.put(0x1a6,std::uint8_t(s.road.leftRoad));
        c.put(0x1a8,s.collision.event.otherObject); c.put(0x1ac,s.collision.event.impact);
        c.vector(0x1b0,s.collision.event.impulse); c.vector(0x1bc,s.collision.event.point);
        c.put(0x1c8,s.collision.event.flags); c.put(0x1cc,s.collisionStep.cooldown);
        c.put(0x1d4,s.preparedRoad.surfaceFlags); c.put(0x1d8,s.preparedRoad.surface);
        c.put(0x204,s.handling.surfaceGrip); c.put(0x500,s.handling.slipRatio); c.put(0x4f4,s.handling.planarSpeed);
        c.put(0x578,s.damage.aerodynamics); c.put(0x57c,s.damage.engine);
        c.put(0x900,s.recoveryCountdown);
        c.put(0x91c,s.road.oscillation.pitchAmplitude); c.put(0x920,s.road.oscillation.pitchTicks);
        c.put(0x924,s.road.oscillation.rollAmplitude); c.put(0x928,s.road.oscillation.rollTicks);
    }
}

EXPORT void initializeSimulationTrace(unsigned char *car,unsigned char *performance,unsigned char *tuning,
    float const *globals,float const *rows,float const *bounds,float const *polygons) {
    OriginalBuffer c{car},p{performance};
    traceVehicle={}; traceRandom={};
    traceRoad=ReadRoadScene(rows,bounds,polygons,3,32);
    for (auto &row:traceRoad.rows) { row.leftLaneWidth=row.rightLaneWidth=4; row.leftLaneCount=row.rightLaneCount=1; row.laneMask=0xffff; }
    ReadVehicleHandling(car,performance,tuning,globals,traceVehicle.state.handling,traceVehicle.parameters.handling.vehicle);
    auto &parameters=traceVehicle.parameters;
    parameters.handling.friction=c.f(0x2c);
    for (unsigned i=0;i<3;++i) parameters.weatherGripLoss[i]=c.f(0x538+i*4);
    auto &road=parameters.road;
    road.playerVehicle=true; road.aerodynamics.vehicle=true;
    road.aerodynamics.downforce=p.f(0x204);
    road.landing.vehicle=road.landing.hasPerformance=road.landing.supportAssist=true;
    road.landing.applySuspensionTuning=globals[0]!=0;
    road.landing.suspensionStiffness=p.f(0x298); road.landing.suspensionTuning=OriginalBuffer{tuning}.f(0x4c);
    traceVehicle.state.collision=PrepareCollisionBody(c.f(0x20),c.vector(0x90),c.i(0xa0),c.f(0x28));
    traceVehicle.state.collision.vehicle=true;
    traceVehicle.state.collision.body.surfaceResponse=1;
    ResetSimulation(traceVehicle,traceRoad,c.vector(8),kIdentityBasis,7);
    WriteSimulationTrace(car);
}

EXPORT unsigned stepSimulationTrace(unsigned char *car,unsigned tick,unsigned throttle,unsigned brake) {
    traceVehicle.command={std::uint8_t(throttle),std::uint8_t(brake),2,0,false};
    SimulationVehicle *vehicles[]{&traceVehicle};
    SimulationContext context; context.tick=tick;
    StepSimulation(vehicles,{traceRoad,{},{},{}},context,traceRandom);
    WriteSimulationTrace(car);
    return traceRandom.state;
}

EXPORT void mirrorSimulation(unsigned char *car,unsigned char *target,int targetKind) {
    auto read=[](OriginalBuffer c) {
        SimulationState state;
        auto &body=state.collision.body;
        body.position=c.vector(8); body.velocity=c.vector(0x14); body.angularVelocity=c.vector(0x58);
        for(unsigned i=0;i<9;++i) body.basis[i]=c.f(0x34+4*i);
        state.raceProgress={c.i(0xf0),c.i(0x1fc),c.i(0x200),c.i(0xf4)};
        state.preparedRoad.contact.row=c.get<unsigned>(0xf8);
        state.handling.input.direction.brakeInput=c.b(0x451);
        return state;
    };
    OriginalBuffer c{car};
    auto state=read(c),followed=read({target});
    MirrorSimulation(state,targetKind==0 ? nullptr : targetKind==2 ? &state : &followed);
    if(targetKind==0) return;
    auto const &body=state.collision.body;
    c.vector(8,body.position); c.vector(0x14,state.handling.input.velocity);
    c.vector(0x58,state.handling.input.angularVelocity);
    for(unsigned i=0;i<9;++i) c.put(0x34+4*i,body.basis[i]);
    c.put(0xf0,state.raceProgress.previousRow); c.put(0xf4,state.raceProgress.totalRowsTravelled);
    c.put(0x1fc,state.raceProgress.completedLaps); c.put(0x200,state.raceProgress.reverseCrossings);
    WriteTraceContact(c,0xf8,state.preparedRoad.contact);
    c.put(0x134,0u); // Cleared raw polygon index; typed empty contact uses polygon=-1.
    c.put(0x451,state.handling.input.direction.brakeInput);
}
