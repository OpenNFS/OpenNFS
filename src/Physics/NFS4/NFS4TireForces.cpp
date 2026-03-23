#include "NFS4TireForces.h"
#include "../Shared/OriginalFloat.h"
#include <algorithm>
#include <cmath>
#include <bit>

namespace OpenNFS::NFS4 {
    namespace {
        void RotateWheelVector(float &lateral, float &forward, float turns) {
            float const radians=ClassicPhysics::MultiplyOriginalConstant(turns,6.2831853);
            float const sine=static_cast<float>(std::sin(static_cast<double>(radians)));
            float const cosine=static_cast<float>(std::cos(static_cast<double>(radians)));
            float const x=cosine*lateral-sine*forward;
            forward=cosine*forward+sine*lateral;
            lateral=x;
        }
    }
    void CalculateTireForce(TireForce &wheel, TireParameters const &p, TireState &state) {
        wheel.slip=0;
        float lateralLimit=wheel.gripLimit-wheel.gripLimit*p.gripLoss;
        if (std::abs(wheel.steeringTurns)!=0) RotateWheelVector(wheel.lateralVelocity,wheel.forwardVelocity,wheel.steeringTurns);
        bool braking=false;
        if (wheel.longitudinalDemand<0 && wheel.forwardVelocity<0) {
            if (p.throttle<=.25f || p.gear!=0) {
                wheel.longitudinalDemand=std::max(wheel.longitudinalDemand,wheel.forwardVelocity);
                braking=true;
            }
        } else if (wheel.longitudinalDemand>0 && wheel.forwardVelocity>0 && (p.throttle<=.25f || p.gear<2)) {
            wheel.longitudinalDemand=std::min(wheel.longitudinalDemand,wheel.forwardVelocity);
            braking=true;
        }
        wheel.longitudinalDemand*=p.lateralGripMultiplier;
        if (!p.handbrake) state.handbrakeTicks=0;
        else state.handbrakeTicks=std::min(state.handbrakeTicks+(p.weather==1 ? 3 : p.weather==2 ? 4 : 1),384);
        bool const locked=p.handbrake && (!wheel.front || (braking && std::abs(wheel.longitudinalDemand)>wheel.gripLimit));
        if (locked) {
            ResolveLockedTire(wheel,p,state);
            constexpr float kMinimumLockedSpeed=std::bit_cast<float>(0x400f0cb4u);
            if (p.planarSpeed>=kMinimumLockedSpeed) return;
        }
        if (braking && wheel.gripLimit<std::abs(wheel.longitudinalDemand) && !p.handbrake && p.antiLockBrakes) {
            wheel.longitudinalDemand=std::clamp(wheel.longitudinalDemand,-wheel.gripLimit,wheel.gripLimit);
            wheel.slip=p.raceTick%4==0 ? 3.0f : 0.0f;
        }
        float const angle=static_cast<float>(std::atan2(static_cast<double>(wheel.lateralVelocity),
            static_cast<double>(std::abs(wheel.forwardVelocity)))*.159154958);
        float const radians=ClassicPhysics::MultiplyOriginalConstant(angle*.5f,6.283184714);
        float lateral=static_cast<float>(std::sin(static_cast<double>(radians))*static_cast<double>(lateralLimit));
        lateral*=p.gear==0 ? 2.0f : 4.0f;
        lateralLimit=std::min(std::abs(lateral),p.minimumSteeringAcceleration*2.0f);
        float const speed=std::abs(p.forwardVelocity);
        if ((std::abs(p.throttle)<.02f && speed<13.4f && std::abs(static_cast<float>(p.steering))>=127) ||
            (std::abs(p.throttle)<.015f && speed<13.4f)) lateralLimit*=.25f;
        lateral=std::clamp(wheel.lateralVelocity,-lateralLimit,lateralLimit);
        if (!wheel.front) lateral=(lateral*1.4f)/p.understeerGradient;
        else {
            if (p.handbrake && speed<.5f) lateral=0;
            lateral=p.understeerGradient*(lateral*.8f);
        }
        wheel.lateralForce=lateral; wheel.verticalForce=0; wheel.longitudinalForce=wheel.longitudinalDemand;
        LimitTireForce(wheel,p);
        if (std::abs(wheel.steeringTurns)!=0) RotateWheelVector(wheel.lateralForce,wheel.longitudinalForce,wheel.steeringTurns);
        if (wheel.front) state.frontSlip=wheel.slip;
        else if (!p.handbrake || std::sqrt(wheel.lateralForce*wheel.lateralForce+wheel.longitudinalForce*wheel.longitudinalForce)>10)
            state.rearSlip=wheel.slip;
    }
    void ResolveLockedTire(TireForce &wheel, TireParameters const &p, TireState &state) {
        state.slipCounter+=wheel.front ? 1 : 2;
        wheel.slip=wheel.front ? state.frontSlip : state.rearSlip;
        float limit=wheel.gripLimit*wheel.downforce;
        float const speed=std::sqrt(wheel.lateralVelocity*wheel.lateralVelocity+wheel.forwardVelocity*wheel.forwardVelocity);
        if (speed<=limit) wheel.slip=0;
        else {
            float const smoothing=std::max(p.tuningEnabled ? .95f-p.gearingTune*.25f : .7f,.5f);
            wheel.slip=(speed-limit)*smoothing+wheel.slip*smoothing;
        }
        wheel.slip=std::min(wheel.slip,p.maximumSlip);
        limit-=limit*p.gripLoss;
        float const scale=std::abs(speed)<=std::abs(limit) ? .75f : std::abs(limit/speed);
        wheel.lateralForce=HandbrakeGripMultiplier(state.handbrakeTicks)*(wheel.lateralVelocity*scale);
        wheel.verticalForce=0;
        wheel.longitudinalForce=wheel.longitudinalDemand*scale;
        if (p.gear==1) { wheel.lateralForce*=.05f; wheel.longitudinalForce*=.05f; }
        if (wheel.front) state.frontSlip=wheel.slip;
        else state.rearSlip=wheel.slip;
    }
    float HandbrakeGripMultiplier(int handbrakeTicks) {
        if (handbrakeTicks<=0) return 1;
        constexpr float kFullHandbrakeTicks=384;
        float exponent=static_cast<float>(handbrakeTicks)/kFullHandbrakeTicks;
        exponent-=.5f;
        exponent=ClassicPhysics::MultiplyOriginalConstant(exponent,-12.56636);
        exponent=ClassicPhysics::MultiplyOriginalConstant(exponent,1.4426950408889634);
        float const integer=std::trunc(exponent);
        float const fraction=exponent-integer;
        float const power=std::ldexp(static_cast<float>(std::exp2(static_cast<double>(fraction))),static_cast<int>(integer));
        float const denominator=power+1.0f;
        float const reduction=static_cast<float>(.8/static_cast<double>(denominator));
        return (1.0f-reduction)*.75f;
    }
    void LimitTireForce(TireForce &wheel, TireParameters const &p) {
        float const magnitude=std::sqrt(wheel.lateralForce*wheel.lateralForce+wheel.longitudinalForce*wheel.longitudinalForce);
        float const available=wheel.gripLimit-wheel.gripLimit*p.gripLoss;
        wheel.slip=0;
        if (available<magnitude) {
            if (!wheel.front && p.assistedGrip) {
                if (std::abs(p.slipRatio)>.15f) {
                    float const scale=magnitude==0 ? 1.0f : available/magnitude;
                    wheel.slip=p.raceTick%4==0 ? 0 : available*2.0f;
                    if (p.gear>2) wheel.lateralForce*=scale;
                    wheel.longitudinalForce*=scale;
                }
            } else {
                if (std::abs(p.forwardVelocity)>5 || p.wheelspin!=0) wheel.slip=magnitude-available;
                float loss=std::min((magnitude-available)*p.gripLoss,available*p.gripLoss);
                if (p.weather==1) loss*=1.5f;
                else if (p.weather==2) loss*=2.0f;
                float scale=(magnitude<=available-loss || magnitude==0) ? 1.0f : (available-loss)/magnitude;
                float const smoothing=std::max(p.tuningEnabled ? .95f-p.gearingTune*.25f : .7f,.5f);
                wheel.slip=(magnitude-available)*smoothing+wheel.slip*smoothing;
                if (!wheel.front && p.gear==2 && p.surfaceGrip>=.95f && p.throttle>=.85f &&
                    static_cast<float>(p.redlineRPM)*.85f<=static_cast<float>(p.rpm)) {
                    wheel.lateralForce*=scale;
                    if (!p.assistedGrip) scale=(scale*.5f)*wheel.longitudinalForce;
                    else scale=wheel.longitudinalForce*scale;
                    wheel.longitudinalForce=scale;
                }
            }
        }
        if (!wheel.front && p.wheelspin==1) wheel.slip=magnitude;
        wheel.slip=std::min(wheel.slip,p.maximumSlip);
    }
}
