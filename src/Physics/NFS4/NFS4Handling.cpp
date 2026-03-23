#include "NFS4Handling.h"
#include "../Shared/TorqueCurve.h"
#include "../Shared/ClassicHandling.h"
#include "../Shared/OriginalFloat.h"
#include <algorithm>
#include <stdexcept>
#include <cmath>

namespace OpenNFS::NFS4 {
    float TireGripLoss(float tireTune, int weather, bool tuningEnabled) {
        if (!tuningEnabled) tireTune = 1;
        constexpr float kTuningOffset = -.8f;
        float const adjusted = tireTune + kTuningOffset;
        if (weather == 2) return (1.0f / std::max(12.0f - adjusted * 24.0f, 4.0f)) * 3.0f;
        if (weather == 1) return (1.0f / std::max(16.0f - adjusted * 32.0f, 6.0f)) * 3.0f;
        return 1.0f / std::max(28.0f - adjusted * 40.0f, 16.0f);
    }

    float MaximumTireSlip(float tireTune, bool tuningEnabled) {
        if (!tuningEnabled) tireTune = 1;
        return 12.0f - tireTune * 4.0f;
    }
    namespace {
        bool FullLockStop(MotionCorrectionParameters const &p) {
            return p.throttle>=.5f && p.brake>=.75f && std::abs(static_cast<float>(p.steering))>64 && std::abs(p.forwardVelocity)<=5;
        }
        void ScaleMotion(ClassicPhysics::Vector3 &v, float factor) { v.x*=factor; v.y*=factor; v.z*=factor; }
    }
    void StopAtFullLock(ClassicPhysics::Vector3 &velocity, MotionCorrectionParameters const &p) {
        if (FullLockStop(p)) ScaleMotion(velocity,0);
    }
    void DampCoasting(ClassicPhysics::Vector3 &velocity, ClassicPhysics::Vector3 &angular, MotionCorrectionParameters const &p) {
        float const speed=std::abs(p.forwardVelocity);
        if (!p.airborne && p.throttleInput<32 && p.brakeInput<32 &&
            ((speed>0 && speed<4 && p.gear==0) || (speed<5 && p.gear>1))) {
            ScaleMotion(velocity,.8f); ScaleMotion(angular,.8f);
        }
    }
    void DampNeutral(ClassicPhysics::Vector3 &velocity, ClassicPhysics::Vector3 &angular, MotionCorrectionParameters const &p) {
        if (p.gear==1 && std::abs(p.forwardGravity)<.5f) {
            float const factor=std::abs(p.forwardVelocity)<20 || std::abs(static_cast<float>(p.steering))>32 ? .99f : .998f;
            ScaleMotion(velocity,factor); ScaleMotion(angular,factor);
        }
    }
    void DampYaw(ClassicPhysics::Vector3 &velocity, float &yaw, ClassicPhysics::Vector3 const &local,
                 MotionCorrectionParameters const &p) {
        if (FullLockStop(p)) yaw=0;
        else if (std::abs(static_cast<float>(p.steering))<4 && p.gear==0) yaw*=.95f;
        float const forward=std::abs(local.z), lateral=std::abs(local.x);
        if (forward==lateral) return;
        bool const sideways=lateral>forward;
        if (sideways && std::sqrt((local.x*local.x+local.y*local.y)+local.z*local.z)>=2) return;
        constexpr float kRadiansPerTurn=6.2831854820251465f;
        float const rotationalSpeed=((std::abs(yaw)*kRadiansPerTurn)*p.turningCircleRadius)*.5f;
        if (rotationalSpeed>forward && rotationalSpeed>lateral)
            yaw*=std::min(std::abs(local.z/rotationalSpeed),.98f);
        else if (sideways) yaw*=std::abs(p.slip)>=.2f ? .95f : .9f;
        else yaw*=std::abs(p.slip)<.2f ? .95f : .99f;
        if (sideways) ScaleMotion(velocity,forward<5 ? .7f : .8f);
    }
    float LongitudinalAcceleration(float force, float lateralGripMultiplier, float gearingTune,
                                   unsigned gear, int weather, bool tuningEnabled) {
        float acceleration=force/lateralGripMultiplier;
        if (weather!=1 && weather!=2 && tuningEnabled) {
            if (gearingTune>1.0f && gear<=3)
                acceleration=(gearingTune*.1f+1.0f)*acceleration;
            else if (gearingTune<1.0f)
                acceleration=((gearingTune-1.0f)*.1f+1.0f)*acceleration;
        }
        return acceleration;
    }
    float SurfaceGrip(unsigned surface) {
        constexpr std::array<float,32> kSurfaceGrip{
            1,1,.75f,.8f,.98f,.8f,.75f,.95f,.75f,.75f,.98f,.95f,.95f,.8f,1,.75f,
            .98f,.98f,.8f,.8f,.8f,.8f,.8f,.8f,1,.87f,.75f,1,.87f,.75f,.75f,.6525f};
        return kSurfaceGrip.at(surface);
    }
    RoadGrip CalculateRoadGrip(RoadGripParameters const &p) {
        constexpr float kAssistedGrip = 1.41f;
        RoadGrip result;
        result.aerodynamicBalance = p.aerodynamicBalance;
        float const normal = std::clamp(p.roadNormalY,.75f,1.0f);
        for (unsigned wheel=0;wheel<4;++wheel) {
            unsigned const surface = p.airborne || p.wheelSurfaces[wheel]<0
                ? p.bodySurface : static_cast<unsigned>(p.wheelSurfaces[wheel])&31;
            float grip = SurfaceGrip(surface);
            if (p.blendSurfaceGrip) grip=(grip+1.0f)*.5f;
            float bonus=(grip*normal)*.25f;
            if (p.weather==2) bonus=ClassicPhysics::MultiplyOriginalConstant(bonus,.8);
            else if (p.weather==1) bonus=ClassicPhysics::MultiplyOriginalConstant(bonus,.9);
            result.surface[wheel]=(bonus+normal)*grip;
            if (p.assistedGrip || p.gripCheat) result.surface[wheel]*=kAssistedGrip;
        }
        float downforce=(1.0f-p.aerodynamicDamage*.5f)*p.downforce;
        if (p.assistedGrip) downforce*=kAssistedGrip;
        if (std::abs(p.forwardVelocity)<=10.0f) {
            result.downforce.fill(downforce+1.0f);
        } else {
            result.downforce[0]=result.downforce[1]=p.forwardVelocity*downforce+1.0f;
            float rearMultiplier=1.5f;
            if (p.brake>.15f && p.adaptiveDownforce) {
                rearMultiplier=1.75f;
                result.aerodynamicBalance=.25f;
            }
            result.downforce[2]=result.downforce[3]=(p.forwardVelocity*downforce)*rearMultiplier+1.0f;
        }
        return result;
    }
    float SteeringTurns(int steering, float forwardVelocity, float slip,
        float minimumSteeringAcceleration, bool handbrake, bool airborne,
        std::array<float,4> const &wheelDamage) {
        if (airborne) return 0;
        constexpr float kMediumSpeed = 13.4f;
        constexpr float kHighSpeed = 26.7f;
        constexpr float kCountersteerSlope = .0056f;
        constexpr float kCountersteerBase = .85f;
        constexpr float kMinimumCountersteer = .55f;
        float command = static_cast<float>(steering);
        if (command != 0) {
            float const damage = command > 0 ? wheelDamage[1]+wheelDamage[3] : wheelDamage[0]+wheelDamage[2];
            command *= 1.0f - (damage*.5f)*.25f;
        }
        float const speed = std::abs(forwardVelocity);
        if (handbrake && speed > 0) {
            if ((slip < 0 && command > 0) || (slip > 0 && command < 0))
                command *= std::max(kCountersteerBase-speed*kCountersteerSlope,kMinimumCountersteer);
        } else {
            bool const highSpeed = forwardVelocity > kHighSpeed;
            bool const intoSlide = highSpeed
                ? ((slip > .05f && command > 0) || (slip < -.05f && command < 0))
                : ((slip > .15f && command > 0) || (slip < -.15 && command < 0));
            if ((highSpeed || forwardVelocity > kMediumSpeed) && intoSlide) {
                float const factor = std::abs(slip)*2.0f;
                if (factor < 1) command *= factor;
            }
        }
        if (speed > 40) {
            float const divisor = std::clamp(ClassicPhysics::MultiplyOriginalConstant(speed,.015),1.0f,1.5f);
            command /= divisor;
        }
        constexpr float kInputScale = 1.0f/128;
        constexpr float kSteeringGain = 1.5f;
        constexpr float kTurnsPerDegree = .0027777778450399637f;
        command *= kInputScale;
        return std::clamp((minimumSteeringAcceleration*kSteeringGain)*kTurnsPerDegree*command,-1.0f,1.0f);
    }
    float YawResistance(float angularVelocity, float speed, float mass,
                        float inverseYawInertia, unsigned gear, bool airborne) {
        if (airborne) return -0.0f;
        constexpr float kYawScale = 32;
        constexpr float kSpeedScale = .0125f;
        constexpr float kSpeedOffset = -.25f;
        float resistance = -(std::abs(angularVelocity)*kYawScale*(mass*inverseYawInertia));
        resistance *= std::clamp(std::abs(speed)*kSpeedScale+kSpeedOffset,.1f,1.0f);
        if (gear == 0) resistance *= .5f;
        return -resistance;
    }
    float TorqueAtRPM(TorqueCurve const &curve, int rpm, float engineDamage, int raceMode) {
        constexpr float kTorqueSamplesPerRPM = 0.002f; // 0x0059bbc4; multiply, not divide by 500.
        constexpr float kEngineDamageTorqueLoss = 0.25f; // 0x0059bbc8
        float torque = Physics::SampleTorqueCurve(curve, static_cast<float>(rpm) * kTorqueSamplesPerRPM);
        if (raceMode == 0 || raceMode == 2)
            torque = (1.0f - engineDamage * kEngineDamageTorqueLoss) * torque;
        return torque;
    }
    float SlipRatio(float lateral, float forward) { return Physics::SlipRatio(lateral, forward); }
    float SignedPlanarSpeed(float lateral, float forward) {
        // 0x00501800 uses Euclidean speed, unlike NFS3's piecewise approximation.
        float const speed = ClassicPhysics::OriginalPlanarMagnitude(lateral,forward);
        return forward < 0 ? -speed : speed;
    }
    float DampLateralVelocity(float velocity) { return Physics::DampLateralVelocity(velocity); }
    float DampHandbrakeVelocity(float velocity, bool handbrake, int gear, int weather) {
        return Physics::DampHandbrakeVelocity(velocity, handbrake, gear, weather == 1 || weather == 2);
    }
    float DampLoadTransfer(float transfer, bool wheelspin, int weather) {
        return Physics::DampLoadTransfer(transfer, wheelspin, weather == 1 || weather == 2);
    }
}
