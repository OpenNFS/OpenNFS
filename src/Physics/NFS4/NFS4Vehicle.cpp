#include "NFS4Vehicle.h"
#include "../Shared/OriginalFloat.h"
#include <algorithm>
#include <cmath>

namespace OpenNFS::NFS4 {
    void ResetVehicleHandling(VehicleHandlingState &state) {
        constexpr std::uint8_t kFirstGear = 2; // Reverse = 0, neutral = 1.
        state.input.direction.requestedGear = kFirstGear;
        state.input.direction.gear = kFirstGear;
        state.input.gears.gear = kFirstGear;
        state.powertrain.gears.gear = kFirstGear;
        state.input.direction.reversePedals = false;
        state.worldAcceleration = {};
        state.angularAcceleration = {};
        state.localVelocity = {};
        state.input.direction.localVelocity = {};
        state.localAngularVelocity = {};
        state.powertrain.wheelspin = 0;
        state.slipRatio = 0;
        state.tires.frontSlip = 0;
        state.tires.rearSlip = 0;
        state.motionState = 0;
    }

    void ApplyTakeoffRotation(ClassicPhysics::Vector3 &angularVelocity,
        ClassicPhysics::Vector3 &localAngularVelocity, ClassicPhysics::Matrix3 const &basis,
        ClassicPhysics::Vector3 const &velocity, ClassicPhysics::Vector3 const &roadNormal,
        ClassicPhysics::Vector3 const &acceleration, bool leftRoad, float impact, bool playerVehicle) {
        if (!leftRoad || impact != 0) return;
        if ((velocity.x * roadNormal.x + velocity.y * roadNormal.y) + velocity.z * roadNormal.z <= 0) return;
        // Initialized by 0x00445380, globals 0x00676108..0x00676114.
        constexpr float kPitchRetention = .15f, kRollRetention = 1.0f;
        constexpr float kPitchAcceleration = -.00354f, kRollAcceleration = -.04f;
        auto const &v = angularVelocity;
        localAngularVelocity = {(v.x * basis[0] + v.y * basis[1]) + v.z * basis[2],
                                (v.x * basis[3] + v.y * basis[4]) + v.z * basis[5],
                                (v.x * basis[6] + v.y * basis[7]) + v.z * basis[8]};
        auto &local = localAngularVelocity;
        local.x *= kPitchRetention;
        local.z *= kRollRetention;
        if (playerVehicle) {
            local.x = acceleration.z * kPitchAcceleration + local.x;
            local.z -= acceleration.x * kRollAcceleration;
        }
        angularVelocity = {(local.x * basis[0] + local.y * basis[3]) + local.z * basis[6],
                           (local.x * basis[1] + local.y * basis[4]) + local.z * basis[7],
                           (local.x * basis[2] + local.y * basis[5]) + local.z * basis[8]};
    }

    namespace {
        using ClassicPhysics::Vector3;
        using ClassicPhysics::Matrix3;
        constexpr float kHandlingFrequency=32.0f;
        constexpr float kHandlingStep=1.0f/kHandlingFrequency;

        Vector3 ToWorld(Vector3 const &v, Matrix3 const &m) {
            return {(v.x*m[0]+v.y*m[3])+v.z*m[6],
                    (v.x*m[1]+v.y*m[4])+v.z*m[7],
                    (v.x*m[2]+v.y*m[5])+v.z*m[8]};
        }
        Vector3 ToLocal(Vector3 const &v, Matrix3 const &m) {
            return {(v.x*m[0]+v.y*m[1])+v.z*m[2],
                    (v.x*m[3]+v.y*m[4])+v.z*m[5],
                    (v.x*m[6]+v.y*m[7])+v.z*m[8]};
        }
        void IntegrateVelocity(Vector3 &v, Vector3 const &a) {
            v.x=a.x*kHandlingStep+v.x;
            v.y=a.y*kHandlingStep+v.y;
            v.z=a.z*kHandlingStep+v.z;
        }
    }

    void DampOverturnedMotion(Vector3 &velocity, Vector3 &angularVelocity, Matrix3 const &roadFrame,
                              float clearance, float friction, bool airborne, bool disabled) {
        constexpr float kMaximumSlidingClearance=.2f;
        constexpr float kMinimumSupportingNormal=.5f;
        if (clearance>kMaximumSlidingClearance || roadFrame[4]<kMinimumSupportingNormal || airborne) return;
        float linearFriction=ClassicPhysics::MultiplyOriginalConstant(friction,.95);
        float angularFriction=friction;
        if (disabled) { linearFriction*=.5f; angularFriction*=.5f; }
        Vector3 local=ToLocal(velocity,roadFrame);
        local.x*=linearFriction; local.z*=linearFriction;
        velocity=ToWorld(local,roadFrame);
        local=ToLocal(angularVelocity,roadFrame);
        local.y*=angularFriction;
        angularVelocity=ToWorld(local,roadFrame);
    }

    void StepPlayerHandling(VehicleHandlingState &s, PlayerHandlingParameters const &p) {
        if (p.disabled || p.roadAlignment<.9f) {
            s.powertrain.wheelspin=0; s.slipRatio=0;
            s.tires.frontSlip=0; s.tires.rearSlip=0;
            s.powertrain.rpm=std::max(s.powertrain.rpm-500,p.vehicle.powertrain.idleRPM);
            DampOverturnedMotion(s.input.velocity,s.input.angularVelocity,p.roadFrame,p.clearance,p.friction,
                                  p.vehicle.input.airborne,p.disabled);
            return;
        }
        auto vehicle=p.vehicle;
        auto const &frame=vehicle.handlingFrame;
        s.localVelocity=vehicle.input.direction.raceTick<vehicle.input.direction.raceStartTick ? Vector3{} : ToLocal(s.input.velocity,frame);
        if (!vehicle.input.airborne) s.localAngularVelocity=ToLocal(s.input.angularVelocity,frame);
        vehicle.localGravity=ToLocal({0,-9.81f,0},frame);
        s.surfaceGrip=SurfaceGrip(vehicle.grip.bodySurface);
        vehicle.tires.surfaceGrip=s.surfaceGrip;
        s.slipRatio=SlipRatio(s.localVelocity.x,s.localVelocity.z);
        s.planarSpeed=SignedPlanarSpeed(s.localVelocity.x,s.localVelocity.z);
        StepVehicleHandling(s,vehicle);
    }

    void StepVehicleHandling(VehicleHandlingState &s, VehicleHandlingParameters const &p) {
        s.acceleration={};
        std::array<TireForce,4> wheels{};
        float const yaw=YawResistance(s.input.angularVelocity.y,s.planarSpeed,p.bodyMass,p.inverseYawInertia,
                                       s.input.gears.gear,p.input.airborne);
        if (p.powertrain.spoilerFunctionType==1) {
            s.aerodynamicBalance=0;
            if (s.localVelocity.z>11.175749778747559f)
                s.aerodynamicBalance=.0694444477558136f/(s.localVelocity.z-11.175749778747559f)+.02777777798473835f;
        }
        Vector3 const resistance{-(s.localVelocity.x*kHandlingFrequency)*.5f,
                                 -(s.localVelocity.y*kHandlingFrequency)*.5f,
                                 -(s.localVelocity.z*kHandlingFrequency)*.5f};
        for (unsigned i=0;i<4;++i) {
            auto &wheel=wheels[i];
            wheel.front=i<2;
            if (!p.input.airborne) {
                wheel.lateralVelocity=wheel.front ? resistance.x+yaw : resistance.x-yaw;
                wheel.verticalVelocity=resistance.y;
                wheel.forwardVelocity=resistance.z;
            }
        }
        s.input.direction.localVelocity=s.localVelocity;
        auto inputParameters=p.input;
        inputParameters.direction.rpm=s.powertrain.rpm;
        inputParameters.suppressThrottle=s.motionState==2;
        UpdateDriverInput(s.input,inputParameters);
        s.localVelocity=s.input.direction.localVelocity;
        float const steering=SteeringTurns(s.input.steering,s.localVelocity.z,s.slipRatio,
            p.tires.minimumSteeringAcceleration,s.input.handbrake,p.input.airborne,p.wheelDamage);
        auto motion=[&] {
            return MotionCorrectionParameters{s.input.gears.gear,s.input.direction.throttleInput,s.input.direction.brakeInput,
                s.input.steering,p.input.airborne,s.input.throttle,s.input.brake,s.localVelocity.z,s.slipRatio,p.turningCircleRadius,p.localGravity.z};
        };
        DampCoasting(s.input.velocity,s.input.angularVelocity,motion());
        auto power=p.powertrain;
        power.gears.speed=s.planarSpeed; power.gears.throttle=s.input.throttle; power.gears.slip=s.slipRatio;
        power.requestedGear=s.input.direction.requestedGear;
        power.throttleInput=s.input.direction.throttleInput; power.brakeInput=s.input.direction.brakeInput;
        power.forwardVelocity=s.localVelocity.z;
        s.powertrain.gears=s.input.gears; s.powertrain.handbrake=s.input.handbrake;
        s.powertrain.handbrakeTicks=s.tires.handbrakeTicks;
        float const drive=StepPowertrain(s.powertrain,power);
        s.input.gears=s.powertrain.gears; s.input.direction.gear=s.powertrain.gears.gear;
        s.input.handbrake=s.powertrain.handbrake; s.tires.handbrakeTicks=s.powertrain.handbrakeTicks;
        float const frontDrive=drive*p.driveFrontFraction;
        if (p.input.airborne || p.disableTires || p.grip.roadNormalY<.5f) {
            s.tires.frontSlip=0; s.tires.rearSlip=0;
            s.angularAcceleration={};
            // The original deliberately retains the previous vertical acceleration.
            s.worldAcceleration.x=0; s.worldAcceleration.z=0;
            return;
        }
        s.motionState=0;
        float brake=s.input.brake*p.brakeStrength;
        if (p.enhancedBrakes) brake=ClassicPhysics::MultiplyOriginalConstant(brake,1.2);
        if (s.input.brake>.15f && p.powertrain.spoilerFunctionType==1)
            brake=std::abs(s.localVelocity.z)*p.brakingDrag+brake;
        brake=std::min(brake,std::abs(s.localVelocity.z*kHandlingFrequency));
        if (s.localVelocity.z>0) brake=-brake;
        float const frontBrake=(s.input.handbrake ? p.brakeFrontFraction+.05f : p.brakeFrontFraction)*brake;
        auto gripParameters=p.grip;
        gripParameters.forwardVelocity=s.localVelocity.z; gripParameters.brake=s.input.brake;
        gripParameters.aerodynamicBalance=s.aerodynamicBalance;
        s.grip=CalculateRoadGrip(gripParameters);
        s.aerodynamicBalance=s.grip.aerodynamicBalance;
        std::array<float,4> load{};
        bool const damage=power.raceMode==0 || power.raceMode==2;
        for (unsigned i=0;i<4;++i) {
            wheels[i].longitudinalDemand=i<2 ? frontDrive+frontBrake : (brake-frontBrake)+(drive-frontDrive);
            if (damage) wheels[i].longitudinalDemand=(1.0f-p.suspensionDamage[i]*.25f)*wheels[i].longitudinalDemand;
            load[i]=s.grip.surface[i]*(-p.localGravity.y*p.tires.lateralGripMultiplier);
            if (damage) load[i]=(1.0f-p.suspensionDamage[i]*.25f)*load[i];
        }
        if (std::none_of(load.begin(),load.end(),[](float value) { return value>0; })) return;
        s.loadTransfer=DampLoadTransfer(s.loadTransfer,s.powertrain.wheelspin==1,p.tires.weather);
        s.tires.slipCounter=0;
        for (unsigned i=0;i<4;++i) {
            auto &wheel=wheels[i];
            float const frontLoad=load[i]*p.gripFrontFraction;
            float const rearRemoved=(1.0f-p.gripFrontFraction)*load[i];
            wheel.gripLimit=(i<2 ? frontLoad-s.loadTransfer : (load[i]-rearRemoved)+s.loadTransfer)*s.grip.downforce[i];
            wheel.downforce=s.grip.downforce[i];
            wheel.steeringTurns=i<2 ? steering : 0;
            auto tire=p.tires;
            tire.gear=s.input.gears.gear; tire.wheelspin=s.powertrain.wheelspin; tire.rpm=s.powertrain.rpm;
            tire.forwardVelocity=s.localVelocity.z; tire.slipRatio=s.slipRatio; tire.throttle=s.input.throttle;
            tire.handbrake=s.input.handbrake; tire.steering=s.input.steering;
            CalculateTireForce(wheel,tire,s.tires);
        }
        for (auto &wheel:wheels) {
            wheel.lateralForce=p.handlingFrame[4]*wheel.lateralForce;
            wheel.longitudinalForce=p.handlingFrame[4]*wheel.longitudinalForce;
        }
        s.tires.frontSlip=(2.0f-p.handlingFrame[4])*s.tires.frontSlip;
        s.tires.rearSlip=(2.0f-p.handlingFrame[4])*s.tires.rearSlip;
        float const frontLateral=(wheels[0].lateralForce+wheels[1].lateralForce)*.5f;
        float const rearLateral=(wheels[3].lateralForce+wheels[2].lateralForce)*.5f;
        s.acceleration.x=rearLateral+frontLateral;
        s.acceleration.z=(wheels[3].longitudinalForce+wheels[2].longitudinalForce)*.5f+
                         (wheels[0].longitudinalForce+wheels[1].longitudinalForce)*.5f;
        s.acceleration.z=LongitudinalAcceleration(s.acceleration.z,p.tires.lateralGripMultiplier,p.tires.gearingTune,
                                                s.input.gears.gear,p.tires.weather,p.tires.tuningEnabled);
        s.loadTransfer=s.acceleration.z*p.loadTransferScale+(-p.localGravity.z*.1f);
        s.worldAcceleration=ToWorld(s.acceleration,p.handlingFrame);
        IntegrateVelocity(s.input.velocity,s.worldAcceleration);
        StopAtFullLock(s.input.velocity,motion());
        s.localVelocity=ToLocal(s.input.velocity,p.handlingFrame);
        s.localVelocity.x=DampLateralVelocity(s.localVelocity.x);
        s.localVelocity.z=DampHandbrakeVelocity(s.localVelocity.z,s.input.handbrake,s.input.gears.gear,p.tires.weather);
        s.input.velocity=ToWorld(s.localVelocity,p.handlingFrame);
        float const angularForce=(((p.bodyMass*p.inverseYawInertia)*4.0f)*.03125f)*(frontLateral-rearLateral);
        s.angularAcceleration=ToWorld({0,angularForce,0},p.handlingFrame);
        IntegrateVelocity(s.input.angularVelocity,s.angularAcceleration);
        s.localAngularVelocity=ToLocal(s.input.angularVelocity,p.handlingFrame);
        DampYaw(s.input.velocity,s.localAngularVelocity.y,s.localVelocity,motion());
        s.input.angularVelocity=ToWorld(s.localAngularVelocity,p.handlingFrame);
        DampNeutral(s.input.velocity,s.input.angularVelocity,motion());
    }
}
