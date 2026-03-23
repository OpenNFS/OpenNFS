#include "NFS4Powertrain.h"
#include <cmath>
#include <stdexcept>
#include <algorithm>

namespace OpenNFS::NFS4 {
    PowertrainCalibration CalibratePowertrain(int gearCount, int redlineRPM, float mass,
        float maximumSpeed, std::array<float,8> const &rpmPerSpeed,
        std::array<float,8> const &efficiency, TorqueCurve const &torque,
        bool tuningEnabled, float aerodynamicTune) {
        if (gearCount<1 || gearCount>8 || redlineRPM<=0 || !(mass>0) || !(maximumSpeed>0))
            throw std::invalid_argument("Invalid NFS4 powertrain calibration");
        constexpr float kZeroRatioSpeedPerRPM=.01f;
        constexpr float kTorqueScale=.1f;
        constexpr float kTunedDragDivisor=1.0f/3.0f;
        constexpr float kUntunedDragMultiplier=1.5f;
        constexpr float kSpeedCubedScale=.3675715923309326f;
        constexpr float kDragScale=.98f;
        PowertrainCalibration result;
        for (int gear=0; gear<gearCount; ++gear) {
            result.speedPerRPM[gear]=rpmPerSpeed[gear]==0 ? kZeroRatioSpeedPerRPM : 1.0f/rpmPerSpeed[gear];
            result.torqueMultiplier[gear]=((rpmPerSpeed[gear]/mass)*kTorqueScale)*efficiency[gear];
            result.inverseRedlineSpeed[gear]=1.0f/(float(redlineRPM)*result.speedPerRPM[gear]);
        }
        int const topGear=gearCount-1;
        float const topGearRPM=std::nearbyint(maximumSpeed*rpmPerSpeed[topGear]);
        if (!std::isfinite(topGearRPM) || topGearRPM<0 || topGearRPM>=float(torque.size()*500))
            throw std::invalid_argument("NFS4 maximum speed falls outside the torque curve");
        int const torqueIndex=static_cast<int>(topGearRPM)/500;
        if (torqueIndex<0 || torqueIndex>=int(torque.size()) || efficiency[topGear]==0)
            throw std::invalid_argument("NFS4 maximum speed falls outside the torque curve");
        float drag=(torque[torqueIndex]*result.torqueMultiplier[topGear])/efficiency[topGear];
        drag=tuningEnabled ? drag/((aerodynamicTune+1.0f)*kTunedDragDivisor) : drag*kUntunedDragMultiplier;
        drag=drag/(((maximumSpeed*kSpeedCubedScale)*maximumSpeed)*maximumSpeed);
        result.dragCoefficient=drag*kDragScale;
        return result;
    }
    namespace {
        constexpr int kFreeRevRise = 250;
        constexpr int kFreeRevDecay = 150;
        constexpr int kMaximumHandbrakeTicks = 384;
        constexpr float kSimulationStep = 1.0f / 32.0f;
        constexpr float kUntunedDragScale = .24504773f;
    }
    void UpdateDrivingDirection(DirectionInputState &s, DirectionInputParameters const &p) {
        constexpr int kDirectionAssistDelay = 60;
        constexpr float kDirectionChangeSpeed = .5f;
        if (!p.enabled || !p.automatic || p.stopped || !p.raceRunning || p.raceTick<p.raceStartTick+kDirectionAssistDelay) {
            s.reversePedals=false;
            return;
        }
        if (s.gear!=0) s.reversePedals=false;
        if (s.requestedGear!=s.gear) {
            s.reversePedals=false;
            return;
        }
        auto const &v=s.localVelocity;
        float const speed=std::sqrt((v.x*v.x+v.y*v.y)+v.z*v.z);
        bool const slow=speed<kDirectionChangeSpeed;
        if (slow && s.brakeRequest>128 && s.throttleInput==0 && (s.gear==2 || s.gear==1) && !s.reversePedals) {
            s.requestedGear=0;
            s.reversePedals=true;
        } else if ((slow && ((s.throttleRequest>128 && s.gear==0) || (s.throttleRequest!=0 && s.gear==1)) &&
                    s.throttleInput==0 && ((s.gear==0 && s.reversePedals) || (s.gear==1 && !s.reversePedals))) ||
                   (s.throttleRequest!=0 && s.gear==1 && s.throttleInput==0)) {
            s.requestedGear=2;
            s.reversePedals=false;
        } else if (slow && s.throttleInput==0 && !s.reversePedals && s.throttleRequest<8 &&
                   (s.gear==0 || s.gear==2) && p.rpm<p.idleRPM+50) {
            s.requestedGear=1;
            s.reversePedals=false;
            s.brakeInput=255;
            s.localVelocity={};
        }
        if (s.reversePedals && s.gear==0) std::swap(s.throttleRequest,s.brakeRequest);
    }

    void UpdateDriverInput(DriverInputState &s, DriverInputParameters const &p) {
        auto &d=s.direction;
        d.gear=s.gears.gear;
        s.shifted=false;
        s.manualShift=false;
        UpdateDrivingDirection(d,p.direction);
        auto nearest=[](float value) { return static_cast<int>(std::nearbyint(value)); };
        if (!p.direction.stopped) {
            int release=16;
            if (p.tuningEnabled && p.throttleReleaseTune>1) {
                release=static_cast<std::uint8_t>(nearest((p.throttleReleaseTune-1.0f)*60.0f)+16);
            }
            int delta=int(d.throttleRequest)-int(d.throttleInput);
            d.throttleInput=static_cast<std::uint8_t>(int(d.throttleInput)+(delta<0 ? -std::min(-delta,release) : std::min(delta,16)));
            if (!p.smoothBrakes) d.brakeInput=d.brakeRequest;
            else {
                unsigned const band=d.brakeInput>>5;
                delta=int(d.brakeRequest)-int(d.brakeInput);
                int const step=nearest((delta<0 ? p.brakeRelease : p.brakeRise)[band]);
                d.brakeInput=static_cast<std::uint8_t>(int(d.brakeInput)+(delta<0 ? -std::min(-delta,step) : std::min(delta,step)));
            }
            if (s.gears.shiftTicks>0) --s.gears.shiftTicks;
            if (p.direction.raceRunning) {
                if (p.direction.automatic && p.direction.raceTick<p.direction.raceStartTick+60) d.requestedGear=2;
                if (d.requestedGear!=s.gears.gear) {
                    unsigned selected=d.requestedGear;
                    bool shift=!p.direction.automatic || selected<2;
                    if (p.direction.automatic && selected==2 && s.gears.gear<2) {
                        shift=true;
                        for (int gear=2;gear<p.gears.gearCount;++gear) {
                            if (static_cast<float>(p.gears.redlineRPM)*p.gears.speedPerRPM.at(gear)<d.localVelocity.z) selected=gear;
                        }
                    }
                    if (shift) {
                        s.gears.downshift=!p.direction.automatic && selected<s.gears.gear && selected>1;
                        s.gears.previousGear=s.gears.gear;
                        s.gears.gear=static_cast<std::uint8_t>(selected);
                        s.gears.shiftTicks=p.gears.shiftDelay;
                        s.shifted=true;
                        s.manualShift=!p.direction.automatic;
                    }
                }
            }
            if (!p.smoothSteering) s.steering=s.requestedSteering;
            else {
                bool const crossing=(s.requestedSteering>=0 && s.steering<0) || (s.requestedSteering<=0 && s.steering>0);
                int const target=crossing ? 0 : s.requestedSteering;
                int const step=nearest(crossing ? p.steeringReturn : p.steeringRise);
                int const difference=target-s.steering;
                s.steering+=difference<0 ? -std::min(-difference,step) : std::min(difference,step);
            }
        } else {
            s.steering=0; d.throttleInput=0; s.gears.downshift=false;
            d.throttleRequest=0; d.requestedGear=1; s.gears.gear=1; s.handbrake=true;
            d.brakeRequest=255; d.brakeInput=255;
            if (!p.airborne) {
                s.velocity.x*=.98f; s.velocity.y*=.98f; s.velocity.z*=.98f;
                s.angularVelocity.x*=.98f; s.angularVelocity.y*=.98f; s.angularVelocity.z*=.98f;
            }
        }
        d.gear=s.gears.gear;
        if (!p.direction.raceRunning) d.brakeInput=255;
        if (p.suppressThrottle) d.throttleInput=0;
        s.throttle=std::min(float(d.throttleInput)*(1.0f/255.0f),1.0f);
        s.brake=std::min(float(d.brakeInput)*(1.0f/255.0f),1.0f);
        s.steeringMagnitude=std::abs(float(s.steering+1))*(1.0f/128.0f);
    }

    float StepPowertrain(PowertrainState &s, PowertrainParameters const &p) {
        int const redline=p.gears.redlineRPM;
        bool const overrev=s.rpm>redline;
        s.shifted=false;
        if (overrev) {
            if (s.rpm>redline+redline/3) s.handbrake=true;
            s.rpm=redline;
        }
        float drag=p.tuningEnabled ? ((p.dragTune+1.0f)*.3333333432674408f)*.3675715923309326f : kUntunedDragScale;
        float const coefficient=(p.aerodynamicDamage*.5f+1.0f)*p.dragCoefficient;
        drag=(((coefficient*p.forwardVelocity)*p.forwardVelocity)*p.forwardVelocity)*drag;
        float const speed=std::abs(p.forwardVelocity);
        if (speed>p.gears.maximumSpeed) {
            float const excess=speed-p.gears.maximumSpeed;
            drag+=(excess*excess)*.01f;
        }
        int targetRPM=std::min(static_cast<int>(std::max(static_cast<float>(redline)*p.gears.throttle,static_cast<float>(p.idleRPM))),redline);
        if (p.stopped) {
            s.rpm=std::max(s.rpm-kFreeRevDecay,p.idleRPM); s.wheelspin=0; s.engineBrakingState=0;
            return 0;
        }
        float drive=0;
        if (s.gears.gear==1 || s.gears.shiftTicks>0 || p.airborne) {
            if (p.airborne) targetRPM+=p.shiftRPM[2];
            if (s.rpm<targetRPM && s.gears.shiftTicks==0) s.rpm=std::max(std::min(s.rpm+kFreeRevRise,targetRPM),p.idleRPM);
            else if (s.gears.shiftTicks==0) {
                if (s.rpm>=targetRPM) s.rpm=std::max(std::max(targetRPM,s.rpm-kFreeRevDecay),p.idleRPM);
            } else if (!s.gears.downshift) {
                int rise=p.spoilerFunctionType==8 ? 25 : p.gears.shiftDelay<5 ? 75 : 50;
                if (overrev) rise*=2;
                s.rpm=std::max(s.rpm+rise,p.idleRPM);
            } else {
                if (p.gears.throttle>0) s.rpm+=(p.brakeInput<65 ? p.shiftRPM : p.brakingShiftRPM).at(p.requestedGear);
                s.rpm=std::max(std::min(redline,s.rpm),p.idleRPM);
            }
            s.wheelspin=0; s.engineBrakingState=0;
        } else {
            if (p.automatic) s.shifted=ShiftAutomatically(s.gears,p.gears);
            else {
                auto manual=p.gears; manual.speed=p.forwardVelocity;
                LimitManualGear(s.gears,manual);
            }
            unsigned const gear=s.gears.gear;
            int const wheelRPM=std::abs(static_cast<int>(std::nearbyint(p.forwardVelocity*p.gears.rpmPerSpeed.at(gear))));
            auto torque=[&](int rpm) {
                float const force=TorqueAtRPM(p.torque,rpm,s.engineDamage,p.raceMode)*p.torqueMultiplier.at(gear);
                if (gear==2) return std::min(force,p.accelerationMode==2 ? 14.0f : 10.0f);
                if (gear==0) return std::max(force,-6.0f);
                return std::min(force,p.accelerationMode==2 ? 10.0f : 8.0f);
            };
            drive=torque(overrev ? redline : s.rpm);
            int rpmDemand=targetRPM-wheelRPM;
            if (std::abs(rpmDemand)<500 && targetRPM<redline-300) rpmDemand=0;
            int const rpmDifference=s.rpm-wheelRPM;
            s.wheelspin=0; s.engineBrakingState=0;
            auto damage=[&](float rate) {
                if ((p.raceMode==0 || p.raceMode==2) && p.damageAllowed && gear!=1) {
                    int const threshold=redline*95/100;
                    if (s.rpm>threshold) s.engineDamage+=(rate*(static_cast<float>(s.rpm)/static_cast<float>(threshold)))*kSimulationStep;
                }
            };
            bool const opposingMotion=((gear>1 && p.gears.speed<-.3f) || (gear==0 && p.gears.speed>.3f)) && p.throttleInput>8;
            if ((rpmDifference>redline/6 && s.gears.shiftTicks==0 && gear<5) || opposingMotion) {
                constexpr std::array<int,8> kWheelspinRPMDecay{50,50,10,15,20,22,50,50};
                s.wheelspin=1;
                if (opposingMotion) damage(.03f);
                s.rpm-=std::min(rpmDifference,targetRPM<2000 ? 125 : kWheelspinRPMDecay.at(gear));
            } else if (rpmDemand<0) {
                drive=-drive*p.engineBraking;
                if (gear>1 && p.forwardVelocity<0) drive=std::abs(drive);
                else if (gear==0 && p.forwardVelocity>0) drive=-std::abs(drive);
                int const rpmStep=static_cast<int>((p.gears.speedPerRPM.at(gear)*8.0f)*10240.0f);
                s.rpm+=std::min(rpmStep,-rpmDifference);
                s.rpm=overrev ? redline : std::max(std::max(targetRPM,s.rpm),p.idleRPM);
                float const maximumGearSpeed=static_cast<float>(redline)*p.gears.speedPerRPM.at(gear);
                if (speed>maximumGearSpeed*1.15f && gear>=2) {
                    if (!p.suppressOverrunDamage) damage(.01f);
                    s.wheelspin=1;
                    drive=(maximumGearSpeed/speed)*drive;
                    s.handbrake=true;
                    s.handbrakeTicks=std::min(s.handbrakeTicks+(p.weather==1 ? 3 : p.weather==2 ? 4 : 1),kMaximumHandbrakeTicks);
                } else if (!s.handbrake) s.handbrakeTicks=0;
            } else if (rpmDemand==0) {
                s.rpm=std::max(wheelRPM,p.idleRPM);
                drive=drag;
            } else {
                if (rpmDifference>200) s.rpm-=40;
                else if (rpmDifference<-300) s.rpm+=40;
                else s.rpm=std::max(wheelRPM,p.idleRPM);
                s.rpm=std::max(std::min(targetRPM,s.rpm),p.idleRPM);
                float const slipMultiplier=std::min(std::abs(p.gears.slip)*.6f+1.0f,1.5f);
                drive=(drive*p.gears.throttle)*slipMultiplier;
            }
            if (s.rpm<p.idleRPM) {
                s.wheelspin=0;
                drive=torque(p.idleRPM);
                s.rpm=p.idleRPM;
            }
        }
        if (p.airborne) return p.forwardVelocity>=0 ? -drag*.5f : drag;
        return p.forwardVelocity>=0 ? drive-drag : drag*2.0f+drive;
    }
    bool ShiftAutomatically(GearState &state, GearParameters const &p) {
        if (state.gear<=1) return false;
        if (p.gearCount<3 || p.gearCount>8 || state.gear>=8) throw std::invalid_argument("Invalid High Stakes gear configuration");
        int const downshiftRPM=p.redlineRPM-p.redlineRPM/6;
        bool const skipTop=p.maximumSpeed<static_cast<float>(p.redlineRPM)*p.speedPerRPM[p.gearCount-2];
        unsigned const maximumGear=static_cast<unsigned>(p.gearCount-1)-static_cast<unsigned>(skipTop);
        unsigned const higher=state.gear<maximumGear ? state.gear+1 : state.gear;
        unsigned const lower=state.gear<3 ? state.gear : state.gear-1;
        unsigned const twoLower=state.gear<4 ? state.gear : state.gear-2;
        auto rpm=[&](unsigned gear) { return static_cast<int>(std::nearbyint(p.speed*p.rpmPerSpeed[gear])); };
        int const currentRPM=rpm(state.gear), lowerRPM=rpm(lower), twoLowerRPM=rpm(twoLower);
        float const slip=std::abs(p.slip);
        unsigned requested=state.gear;
        bool downshift=true;
        if (p.throttle>.9f || static_cast<float>(p.redlineRPM)<std::abs(static_cast<float>(currentRPM))) {
            if (currentRPM>p.redlineRPM-p.redlineRPM/8 && state.gear<maximumGear) {
                requested=higher; downshift=false;
            } else if (twoLower!=state.gear && ((twoLower==2 && twoLowerRPM<p.redlineRPM/2) ||
                        (twoLower>2 && twoLowerRPM<downshiftRPM)) && slip<.05f) requested=twoLower;
            else if ((lower==2 && lowerRPM<p.redlineRPM/2 && slip<.05) ||
                     (lower>=3 && lowerRPM<downshiftRPM && slip<=.05f)) requested=lower;
        } else if ((lower==2 && lowerRPM<p.redlineRPM/2) ||
                   (lower>=3 && lowerRPM<downshiftRPM && slip<.1f)) requested=lower;
        if (requested==state.gear) return false;
        state.previousGear=state.gear;
        state.gear=static_cast<std::uint8_t>(requested);
        state.downshift=downshift;
        state.shiftTicks=p.shiftDelay;
        return true;
    }
    void LimitManualGear(GearState &state, GearParameters const &p) {
        if (p.speed<static_cast<float>(p.redlineRPM)*p.speedPerRPM[2] && state.gear>4) {
            state.gear=4;
            state.previousGear=3;
        }
    }
}
