"""Compare the complete recovered manual handling stage with original x86 code.

This does not execute the separate original collision/position integration stages.
"""
import argparse
import ctypes as c
import json
import math
from pathlib import Path
import random
import struct

from oracle import Oracle, CAR, PERFORMANCE, f32
from oracle_powertrain import Parameters, Derived, State, InputState, InputParameters, SETTINGS
from oracle_dynamics import Vector, Motion
from oracle_wheels import State as TireState, Wheel
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EBP


class RoadGrip(c.Structure):
    _fields_ = [("surface", c.c_float * 4), ("downforce", c.c_float * 4)]


class VehicleParameters(c.Structure):
    _fields_ = [("powertrain", Parameters), ("inputs", InputParameters)] + [
        (name, c.c_float) for name in ("inverseYawInertia", "frontDriveRatio", "maximumBrakingDeceleration",
        "frontBrakeBias", "frontGripBias", "lateralGripMultiplier", "minimumSteeringAcceleration",
        "downforceMultiplier", "loadTransferFactor", "turningCircleRadius")] + [("abs", c.c_bool), ("automatic", c.c_bool)]


class VehicleState(c.Structure):
    _fields_ = [("motion", Motion), ("inputs", InputState), ("powertrain", State), ("tires", TireState),
                ("roadGrip", RoadGrip), ("localAcceleration", Vector), ("acceleration", Vector), ("angularAcceleration", Vector)] + [
        (name, c.c_float) for name in ("slipRatio", "signedPlanarSpeed", "loadTransfer", "roadSurfaceGrip")] + [("reversePedals", c.c_bool)]


class Environment(c.Structure):
    _fields_ = [("roadBasis", c.c_float * 9), ("wheelSurfaces", c.c_uint * 4), ("roadNormalY", c.c_float),
                ("defaultSurface", c.c_uint), ("tick", c.c_int), ("weather", c.c_int)] + [
        (name, c.c_bool) for name in ("airborne", "handlingDisabled", "assistedGrip", "gripCheat", "specialHandling")]


class Input(c.Structure):
    _fields_ = [("throttle", c.c_uint8), ("brake", c.c_uint8), ("steering", c.c_int)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("bridge", type=Path)
    parser.add_argument("--report", type=Path, required=True)
    parser.add_argument("--cases", type=int, default=5000)
    parser.add_argument("--automatic", action="store_true")
    parser.add_argument("--prestart", action="store_true", help="Include the original pre-GO handling path")
    args = parser.parse_args()
    original = Oracle(args.executable)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.prepare.argtypes = [c.POINTER(Parameters), c.POINTER(Derived)]
    cpp.prepare.restype = None
    cpp.vehicleStep.argtypes = [c.POINTER(VehicleParameters), c.POINTER(Derived), c.POINTER(VehicleState), c.POINTER(Environment), c.POINTER(Input), c.POINTER(Wheel)]
    cpp.vehicleStep.restype = None
    rng = random.Random(0x4AD7A3)
    counts, failures = {}, []
    original_wheels = []
    def capture_wheels(cpu, address, size, data):
        base = cpu.reg_read(UC_X86_REG_EBP) - 0x14C
        original_wheels.extend(Wheel.from_buffer_copy(bytes(cpu.mem_read(base + i * 48, 48))) for i in range(4))
    original.cpu.hook_add(UC_HOOK_CODE, capture_wheels, begin=0x4AE04B, end=0x4AE04B)

    def check(name, expected, actual, case):
        counts[name] = counts.get(name, 0) + 1
        equal = struct.pack("<f", expected) == struct.pack("<f", actual) if isinstance(expected, float) else expected == actual
        if not equal:
            counts[name + "_failed"] = counts.get(name + "_failed", 0) + 1
            if sum(f["field"] == name for f in failures) < 2:
                failures.append(dict(field=name, expected=expected, actual=actual, case=case))

    p = VehicleParameters()
    p.automatic = args.automatic
    original.put(0x6FD548, "i", int(args.automatic))
    p.powertrain.mass, p.powertrain.maximumVelocity, p.powertrain.gasOffFactor = 1625, 93.055557, 0.35
    p.powertrain.minimumRPM, p.powertrain.redlineRPM, p.powertrain.gearCount = 1030, 7300, 7
    p.powertrain.shiftDelay, p.powertrain.serialNumber = 6, 16
    p.powertrain.velocityToRPM[:] = [-224.831268, 0, 244.404800, 160.820480, 118.499298, 93.106590, 71.946007, 0]
    p.powertrain.efficiency[:] = [0.8, 0, 0.98, 0.94, 0.8, 0.9, 1.1, 0]
    p.powertrain.shiftBlip[:] = [0, 0, 250, 250, 200, 150, 100, 100]
    p.powertrain.brakeBlip[:] = [0, 0, 270, 250, 200, 150, 100, 100]
    p.powertrain.torque[:] = [rng.uniform(100, 650) for _ in range(41)]
    p.inputs.brakeIncrease[:] = [64, 32, 16, 8, 4, 2, 1, 1]
    p.inputs.brakeDecrease[:] = [32] * 8
    p.inputs.turnIn, p.inputs.turnOut, p.inputs.steeringTune = 18, 32, 1
    p.inputs.digitalBrake = p.inputs.digitalSteering = True
    p.inverseYawInertia, p.frontDriveRatio, p.maximumBrakingDeceleration = 0.0005, 0.25, 12
    p.frontBrakeBias, p.frontGripBias, p.lateralGripMultiplier = 0.6, 0.5, 3.5
    p.minimumSteeringAcceleration, p.downforceMultiplier, p.loadTransferFactor, p.turningCircleRadius = 24, 0.002, 0.1, 12
    for offset, fmt, values in [(4, "f", [p.powertrain.mass]), (8, "i", [p.powertrain.gearCount]), (0x10, "i", [p.powertrain.shiftDelay]),
                                (0x14, "8i", p.powertrain.shiftBlip), (0x34, "8i", p.powertrain.brakeBlip),
                                (0x94, "8f", p.powertrain.velocityToRPM), (0xD4, "8f", p.powertrain.efficiency), (0x114, "41f", p.powertrain.torque),
                                (0x1C0, "ii", [p.powertrain.minimumRPM, p.powertrain.redlineRPM]), (0x1C8, "f", [p.powertrain.maximumVelocity]),
                                (0x250, "f", [p.powertrain.gasOffFactor]), (0x29C, "i", [p.powertrain.serialNumber]),
                                (0x1F0, "8f", p.inputs.brakeIncrease), (0x210, "8f", p.inputs.brakeDecrease),
                                (0x240, "2f", [p.inputs.turnIn, p.inputs.turnOut])]:
        original.put(PERFORMANCE + offset, fmt, *values)
    for name, offset in [("frontDriveRatio", 0x1D0), ("maximumBrakingDeceleration", 0x1D8), ("frontBrakeBias", 0x1DC),
                         ("frontGripBias", 0x234), ("minimumSteeringAcceleration", 0x23C), ("lateralGripMultiplier", 0x248),
                         ("downforceMultiplier", 0x24C), ("loadTransferFactor", 0x254), ("turningCircleRadius", 0x258)]:
        original.put(PERFORMANCE + offset, "f", getattr(p, name))
    original.put(SETTINGS + 0x40, "7f", 1, 0, 1, 1, 1, 1, 1)
    original.put(SETTINGS + 0x24, "i", 1)
    original.put(SETTINGS + 0x2C, "i", 1)
    original.put(0x7D3680, "i", 1)
    original.put(0x6FD3B0, "i", 2)
    original.put(0x6FD4F4, "i", 1)
    derived = Derived()
    cpp.prepare(p.powertrain, derived)
    for case in range(args.cases):
        original.cpu.mem_write(CAR, bytes(0x600))
        original.put(CAR + 0x528, "I", PERFORMANCE)
        original.put(CAR + 0x220, "I", SETTINGS)
        original.put(CAR + 0x54C, "8f", *derived.rpmToVelocity)
        original.put(CAR + 0x56C, "8f", *derived.effectiveRatio)
        original.put(CAR + 0x58C, "f", derived.dragCoefficient)
        original.put(CAR + 0xB0, "f", p.powertrain.mass)
        original.put(CAR + 0x100, "f", p.inverseYawInertia)
        state, environment = VehicleState(), Environment()
        roll, pitch, yaw = rng.uniform(-0.4, 0.4), rng.uniform(-0.4, 0.4), rng.uniform(-math.pi, math.pi)
        cr, sr, cp, sp, cy, sy = math.cos(roll), math.sin(roll), math.cos(pitch), math.sin(pitch), math.cos(yaw), math.sin(yaw)
        environment.roadBasis[:] = [cy * cr + sy * sp * sr, cp * sr, -sy * cr + cy * sp * sr,
                                    -cy * sr + sy * sp * cr, cp * cr, sy * sr + cy * sp * cr,
                                    sy * cp, -sp, cy * cp]
        environment.roadNormalY = environment.roadBasis[4]
        environment.defaultSurface = rng.randrange(16)
        environment.wheelSurfaces[:] = [environment.defaultSurface] * 4
        environment.tick, environment.weather = rng.randrange(0, 512) if args.prestart else rng.randrange(512, 2000), rng.randrange(3)
        environment.airborne = rng.randrange(10) == 0
        gear = rng.randrange(7)
        state.powertrain = State(rng.randrange(1000, 8500), gear, gear, gear, rng.randrange(7), False, rng.randrange(2), False, rng.randrange(385))
        state.inputs = InputState(rng.randrange(256), rng.randrange(256), rng.randrange(-128, 129))
        state.loadTransfer = rng.uniform(-3, 3)
        requested = Input(rng.randrange(256), rng.randrange(256), rng.randrange(-128, 129))
        for name, offset, scale in [("velocity", 0xA4, 80), ("angularVelocity", 0xE4, 0.5),
                                   ("localVelocity", 0x4EC, 80), ("localAngularVelocity", 0x4F8, 0.5)]:
            vector = Vector(*[rng.uniform(-scale, scale) for _ in range(3)])
            setattr(state.motion, name, vector)
            original.put(CAR + offset, "3f", vector.x, vector.y, vector.z)
        original.put(CAR + 0x190, "9f", *environment.roadBasis)
        original.put(CAR + 0x134, "f", environment.roadNormalY)
        original.put(CAR + 0x18C, "i", environment.defaultSurface)
        original.put(0x7D3684, "i", environment.tick)
        original.put(0x7D3680, "i", int(environment.tick >= 512))
        original.put(CAR + 0x160, "ih", environment.weather, environment.airborne)
        original.put(CAR + 0x504, "BBB", requested.throttle, requested.brake, gear)
        original.put(CAR + 0x508, "BBBBBB", state.inputs.throttle, state.inputs.brake, gear, gear, 0, state.powertrain.handbrake)
        original.put(CAR + 0x510, "h", state.powertrain.shiftTicks)
        original.put(CAR + 0x514, "iii", state.powertrain.handbrakeTicks, requested.steering, state.inputs.steering)
        original.put(CAR + 0x590, "i", state.powertrain.rpm)
        original.put(CAR + 0x5BC, "f", state.loadTransfer)
        original_wheels.clear()
        original.call(0x4AD7A3, floating=False)
        wheels = (Wheel * 4)()
        cpp.vehicleStep(p, derived, state, environment, requested, wheels)
        for wheel_index, expected_wheel in enumerate(original_wheels):
            for field, kind in Wheel._fields_:
                check("wheel_" + field, getattr(expected_wheel, field), getattr(wheels[wheel_index], field),
                      dict(case=case, wheel=wheel_index))
        for name, offset in [("velocity", 0xA4), ("angularVelocity", 0xE4), ("localVelocity", 0x4EC), ("localAngularVelocity", 0x4F8)]:
            for index, axis in enumerate("xyz"):
                check(name + axis, original.get(CAR + offset + 4 * index), getattr(getattr(state.motion, name), axis), case)
        for name, offset in [("localAcceleration", 0x4E0), ("acceleration", 0x2E8), ("angularAcceleration", 0x2F4)]:
            for index, axis in enumerate("xyz"):
                check(name + axis, original.get(CAR + offset + 4 * index), getattr(getattr(state, name), axis), case)
        for name, offset in [("slipRatio", 0x5B0), ("signedPlanarSpeed", 0x5A4), ("loadTransfer", 0x5BC), ("roadSurfaceGrip", 0x20C)]:
            check(name, original.get(CAR + offset), getattr(state, name), case)
        for index in range(4):
            check("surface", original.get(CAR + 0x5D8 + index * 4), state.roadGrip.surface[index], case)
            check("downforce", original.get(CAR + 0x5C8 + index * 4), state.roadGrip.downforce[index], case)
        for name, offset, fmt in [("rpm", 0x590, "i"), ("gear", 0x50B, "B"), ("previousGear", 0x50A, "B"),
                                  ("handbrake", 0x50D, "B"), ("wheelspin", 0x594, "i"), ("handbrakeTicks", 0x514, "i"), ("shiftTicks", 0x510, "h")]:
            check(name, original.get(CAR + offset, fmt), getattr(state.powertrain, name), case)
        for name, offset, fmt in [("frontSkid", 0x5C0, "f"), ("rearSkid", 0x5C4, "f"), ("slidingWheels", 0x59C, "i")]:
            check(name, original.get(CAR + offset, fmt), getattr(state.tires, name), case)
        # Continue a small number of cases without resetting state. Contacts and
        # basis stay fixed: this tests handling history, not a recorded race.
        if case < 10:
            for step in range(128):
                environment.tick += 1
                original.put(0x7D3684, "i", environment.tick)
                original.put(0x7D3680, "i", int(environment.tick >= 512))
                requested = Input(255 if step < 64 else 0, 0 if step < 96 else 255, 96 if step < 64 else -96)
                state.powertrain.requestedGear = state.powertrain.gear
                original.put(CAR + 0x504, "BBB", requested.throttle, requested.brake, state.powertrain.requestedGear)
                original.put(CAR + 0x518, "i", requested.steering)
                original_wheels.clear()
                original.call(0x4AD7A3, floating=False)
                cpp.vehicleStep(p, derived, state, environment, requested, wheels)
                for name, offset in [("velocity", 0xA4), ("angularVelocity", 0xE4)]:
                    for index, axis in enumerate("xyz"):
                        check("sequence_" + name + axis, original.get(CAR + offset + 4 * index),
                              getattr(getattr(state.motion, name), axis), dict(case=case, step=step))
                check("sequence_rpm", original.get(CAR + 0x590, "i"), state.powertrain.rpm, dict(case=case, step=step))
                check("sequence_loadTransfer", original.get(CAR + 0x5BC), state.loadTransfer, dict(case=case, step=step))
    args.report.write_text(json.dumps(dict(executable_sha256=original.sha256, counts=counts, failures=failures), indent=2) + "\n")
    print(json.dumps(counts, indent=2))
    if failures:
        print(json.dumps(failures[:8], indent=2))
        raise SystemExit(1)


if __name__ == "__main__":
    main()
