#include "NFS3VehicleStep.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace OpenNFS::NFS3 {
    namespace {
        Vector3 ToWorld(Vector3 const &v, std::array<float, 9> const &m) {
            return {(v.x * m[0] + v.y * m[3]) + v.z * m[6],
                    (v.x * m[1] + v.y * m[4]) + v.z * m[7],
                    (v.x * m[2] + v.y * m[5]) + v.z * m[8]};
        }
        Vector3 ToLocal(Vector3 const &v, std::array<float, 9> const &m) {
            return {(v.x * m[0] + v.y * m[1]) + v.z * m[2],
                    (v.x * m[3] + v.y * m[4]) + v.z * m[5],
                    (v.x * m[6] + v.y * m[7]) + v.z * m[8]};
        }
        // 0x004a97cb: automatic pedal direction and near-stop neutral selection.
        void UpdateDrivingDirection(VehicleParameters const &p, VehicleState &s, DriverInput &input, int tick) {
            constexpr int kDirectionAssistStartTick = 572;
            constexpr float kDirectionChangeSpeed = .5f;
            if (!p.automatic || !p.directionAssist || tick < kDirectionAssistStartTick) { s.reversePedals = false; return; }
            auto &g = s.powertrain;
            if (g.gear != 0) s.reversePedals = false;
            if (g.requestedGear != g.gear) { s.reversePedals = false; return; }
            auto &v = s.motion.localVelocity;
            bool const slow = std::sqrt((v.x * v.x + v.y * v.y) + v.z * v.z) < kDirectionChangeSpeed;
            if (slow && input.brake > 128 && s.inputs.throttle == 0 &&
                (g.gear == 2 || g.gear == 1) && !s.reversePedals) {
                g.requestedGear = 0;
                s.reversePedals = true;
            } else if ((slow && ((input.throttle > 128 && g.gear == 0) || (input.throttle != 0 && g.gear == 1)) &&
                        s.inputs.throttle == 0 && ((g.gear == 0 && s.reversePedals) || (g.gear == 1 && !s.reversePedals))) ||
                       (input.throttle != 0 && g.gear == 1 && s.inputs.throttle == 0)) {
                g.requestedGear = 2;
                s.reversePedals = false;
            } else if (slow && s.inputs.throttle == 0 && !s.reversePedals && input.throttle < 8 &&
                       (g.gear == 0 || g.gear == 2) && g.rpm < p.powertrain.minimumRPM + 50) {
                g.requestedGear = 1;
                s.reversePedals = false;
                s.inputs.brake = 255;
                v = {};
            }
            if (s.reversePedals && g.gear == 0) std::swap(input.throttle, input.brake);
        }
        void IntegrateVelocity(Vector3 &velocity, Vector3 const &acceleration) {
            velocity.x = acceleration.x * kTickSeconds + velocity.x;
            velocity.y = acceleration.y * kTickSeconds + velocity.y;
            velocity.z = acceleration.z * kTickSeconds + velocity.z;
        }
    }

    void StepHandling(VehicleParameters const &p, PowertrainDerived const &d,
                            VehicleState &s, VehicleEnvironment const &e, DriverInput const &input,
                            std::array<WheelForces, 4> *wheelOutput) {
        if (e.defaultSurface >= kSurfaceGrip.size() || p.lateralGripMultiplier <= 0) {
            throw std::invalid_argument("Invalid NFS3 road surface or lateral grip");
        }
        auto &motion = s.motion;
        s.localAcceleration = {};
        s.roadSurfaceGrip = kSurfaceGrip[e.defaultSurface];
        motion.localVelocity = e.tick < 512 ? Vector3{} : ToLocal(motion.velocity, e.roadBasis);
        if (!e.airborne) motion.localAngularVelocity = ToLocal(motion.angularVelocity, e.roadBasis);
        s.slipRatio = SlipRatio(motion.localVelocity.x, motion.localVelocity.z);
        s.signedPlanarSpeed = SignedPlanarSpeed(motion.localVelocity.x, motion.localVelocity.z);
        Vector3 const velocityDemand{-(motion.localVelocity.x * 32.0f) * 0.5f,
                                     -(motion.localVelocity.y * 32.0f) * 0.5f,
                                     -(motion.localVelocity.z * 32.0f) * 0.5f};
        float const yaw = YawDemand(p.powertrain.mass, p.inverseYawInertia, motion.angularVelocity.y,
                                    s.signedPlanarSpeed, s.powertrain.gear, e.airborne);
        Vector3 const gravity = ToLocal({0, -9.81f, 0}, e.roadBasis);
        std::array<WheelForces, 4> wheels{};
        for (unsigned i = 0; i < wheels.size(); ++i) {
            auto &w = wheels[i];
            w.front = i < 2;
            if (!e.airborne) {
                w.lateralDemand = w.front ? velocityDemand.x + yaw : velocityDemand.x - yaw;
                w.verticalDemand = velocityDemand.y;
                w.longitudinalDemand = velocityDemand.z;
            }
        }
        auto pedals = input;
        UpdateDrivingDirection(p, s, pedals, e.tick);
        bool const raceRunning = e.tick >= 512;
        StepInputs(s.inputs, p.inputs, pedals.throttle, pedals.brake, pedals.steering, raceRunning);
        ApplyGearRequest(p.powertrain, d, s.powertrain, motion.localVelocity.z, p.automatic, e.tick, raceRunning);
        float const steer = SteeringTurns(s.inputs.steering, motion.localVelocity.z, s.slipRatio,
                                          p.minimumSteeringAcceleration, s.powertrain.handbrake, e.airborne);
        MotionEnvironment me{s.inputs.normalizedThrottle, s.inputs.normalizedBrake, s.slipRatio,
                             p.turningCircleRadius, gravity.z, s.inputs.steering, s.powertrain.gear,
                             s.inputs.throttle, s.inputs.brake, e.airborne};
        DampNearStop(motion, me);
        PowertrainEnvironment const pe{motion.localVelocity.z, s.signedPlanarSpeed, s.slipRatio,
                                       s.inputs.normalizedThrottle, s.inputs.throttle, s.inputs.brake, e.airborne, e.weather};
        float const traction = StepPowertrain(p.powertrain, d, s.powertrain, pe, p.automatic);
        float const frontTraction = traction * p.frontDriveRatio;
        if (e.airborne || e.handlingDisabled || e.roadNormalY < 0.5f) {
            s.tires.frontSkid = s.tires.rearSkid = 0;
            s.angularAcceleration = {};
            s.acceleration.x = s.acceleration.z = 0;
            return;
        }
        float braking = std::min(s.inputs.normalizedBrake * p.maximumBrakingDeceleration,
                                 std::abs(motion.localVelocity.z * 32.0f));
        if (motion.localVelocity.z > 0) braking = -braking;
        float const brakeBias = s.powertrain.handbrake ? p.frontBrakeBias + 0.05f : p.frontBrakeBias;
        float const frontBraking = brakeBias * braking;
        s.roadGrip = CalculateRoadGrip(e.wheelSurfaces, e.roadNormalY, motion.localVelocity.z,
                                       p.downforceMultiplier, e.weather, e.assistedGrip, e.gripCheat);
        std::array<float, 4> grip{};
        for (unsigned i = 0; i < grip.size(); ++i) grip[i] = s.roadGrip.surface[i] * (-gravity.y * p.lateralGripMultiplier);
        if (std::none_of(grip.begin(), grip.end(), [](float value) { return value > 0; })) return;
        s.loadTransfer = DampLoadTransfer(s.loadTransfer, s.powertrain.wheelspin, e.weather);
        s.tires.slidingWheels = 0;
        s.tires.handbrakeTicks = s.powertrain.handbrakeTicks;
        TireEnvironment const te{1.0f, p.lateralGripMultiplier, p.minimumSteeringAcceleration, motion.localVelocity.z,
                                 s.slipRatio, s.inputs.normalizedThrottle, s.roadSurfaceGrip, s.powertrain.gear,
                                 s.powertrain.rpm, p.powertrain.redlineRPM, s.inputs.steering, e.tick, e.weather,
                                 p.abs, e.specialHandling, e.assistedGrip, s.powertrain.wheelspin, s.powertrain.handbrake};
        for (unsigned i = 0; i < wheels.size(); ++i) {
            auto &w = wheels[i];
            w.traction = w.front ? frontTraction + frontBraking : (braking - frontBraking) + (traction - frontTraction);
            float const biasedGrip = w.front ? grip[i] * p.frontGripBias - s.loadTransfer :
                                              (grip[i] - (1.0f - p.frontGripBias) * grip[i]) + s.loadTransfer;
            w.grip = biasedGrip * s.roadGrip.downforce[i];
            w.downforce = s.roadGrip.downforce[i];
            w.steeringTurns = w.front ? steer : 0;
            ModelWheel(w, s.tires, te);
        }
        s.powertrain.handbrakeTicks = s.tires.handbrakeTicks;
        float const alignment = e.roadBasis[4];
        for (auto &w : wheels) { w.lateralForce *= alignment; w.longitudinalForce *= alignment; }
        if (wheelOutput) *wheelOutput = wheels;
        s.tires.frontSkid = (2.0f - alignment) * s.tires.frontSkid;
        s.tires.rearSkid = (2.0f - alignment) * s.tires.rearSkid;
        float const frontLateral = (wheels[0].lateralForce + wheels[1].lateralForce) * 0.5f;
        float const rearLateral = (wheels[3].lateralForce + wheels[2].lateralForce) * 0.5f;
        s.localAcceleration.x = rearLateral + frontLateral;
        s.localAcceleration.z = ((wheels[3].longitudinalForce + wheels[2].longitudinalForce) * 0.5f +
                                 (wheels[0].longitudinalForce + wheels[1].longitudinalForce) * 0.5f) / p.lateralGripMultiplier;
        s.loadTransfer = s.localAcceleration.z * p.loadTransferFactor + (-gravity.z * 0.1f);
        s.acceleration = ToWorld(s.localAcceleration, e.roadBasis);
        IntegrateVelocity(motion.velocity, s.acceleration);
        me.gear = s.powertrain.gear;
        StopBurnoutTranslation(motion, me);
        motion.localVelocity = ToLocal(motion.velocity, e.roadBasis);
        motion.localVelocity.x = DampLateralVelocity(motion.localVelocity.x);
        motion.localVelocity.z = DampHandbrakeVelocity(motion.localVelocity.z, s.powertrain.handbrake, s.powertrain.gear, e.weather);
        motion.velocity = ToWorld(motion.localVelocity, e.roadBasis);
        float const yawAcceleration = ((p.powertrain.mass * p.inverseYawInertia) * kTickSeconds) * (frontLateral - rearLateral);
        s.angularAcceleration = ToWorld({0, yawAcceleration, 0}, e.roadBasis);
        IntegrateVelocity(motion.angularVelocity, s.angularAcceleration);
        motion.localAngularVelocity = ToLocal(motion.angularVelocity, e.roadBasis);
        DampTurningCircle(motion, me);
        motion.angularVelocity = ToWorld(motion.localAngularVelocity, e.roadBasis);
        DampNeutralMotion(motion, me);
    }
}
