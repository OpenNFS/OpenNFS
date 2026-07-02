"""Differential tests for the original manual/automatic powertrain and digital input path."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct

from oracle import Oracle, CAR, PERFORMANCE, f32

SETTINGS = CAR + 0x3000


class Parameters(c.Structure):
    _fields_ = [("torque", c.c_float * 41), ("velocityToRPM", c.c_float * 8),
                ("efficiency", c.c_float * 8), ("shiftBlip", c.c_int * 8), ("brakeBlip", c.c_int * 8),
                ("mass", c.c_float), ("maximumVelocity", c.c_float), ("gasOffFactor", c.c_float),
                ("minimumRPM", c.c_int), ("redlineRPM", c.c_int), ("gearCount", c.c_int),
                ("shiftDelay", c.c_int), ("serialNumber", c.c_int)]


class Derived(c.Structure):
    _fields_ = [("rpmToVelocity", c.c_float * 8), ("effectiveRatio", c.c_float * 8), ("dragCoefficient", c.c_float)]


class State(c.Structure):
    _fields_ = [("rpm", c.c_int), ("gear", c.c_int), ("previousGear", c.c_int), ("requestedGear", c.c_int),
                ("shiftTicks", c.c_int), ("shiftedDown", c.c_bool), ("handbrake", c.c_bool),
                ("wheelspin", c.c_bool), ("handbrakeTicks", c.c_int)]


class Environment(c.Structure):
    _fields_ = [("forwardVelocity", c.c_float), ("signedPlanarSpeed", c.c_float), ("slipRatio", c.c_float),
                ("throttle", c.c_float), ("throttleByte", c.c_uint8), ("brakeByte", c.c_uint8),
                ("airborne", c.c_bool), ("weather", c.c_int)]


class InputState(c.Structure):
    _fields_ = [("throttle", c.c_uint8), ("brake", c.c_uint8), ("steering", c.c_int),
                ("normalizedThrottle", c.c_float), ("normalizedBrake", c.c_float), ("steeringMagnitude", c.c_float)]


class InputParameters(c.Structure):
    _fields_ = [("brakeIncrease", c.c_float * 8), ("brakeDecrease", c.c_float * 8),
                ("turnIn", c.c_float), ("turnOut", c.c_float), ("steeringTune", c.c_float),
                ("digitalSteering", c.c_bool), ("digitalBrake", c.c_bool)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("bridge", type=Path)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.prepare.argtypes = [c.POINTER(Parameters), c.POINTER(Derived)]
    cpp.prepare.restype = None
    cpp.powertrain.argtypes = [c.POINTER(Parameters), c.POINTER(Derived), c.POINTER(State), c.POINTER(Environment)]
    cpp.powertrain.restype = c.c_float
    cpp.powertrainAutomatic.argtypes = cpp.powertrain.argtypes
    cpp.powertrainAutomatic.restype = c.c_float
    cpp.gearRequest.argtypes = [c.POINTER(Parameters), c.POINTER(Derived), c.POINTER(State), c.c_float, c.c_bool, c.c_int]
    cpp.gearRequest.restype = None
    cpp.inputs.argtypes = [c.POINTER(InputState), c.POINTER(InputParameters), c.c_int, c.c_int, c.c_int]
    cpp.inputs.restype = None
    cpp.inputsRaceState.argtypes = cpp.inputs.argtypes + [c.c_bool]
    cpp.inputsRaceState.restype = None
    cpp.gearRequestRaceState.argtypes = cpp.gearRequest.argtypes + [c.c_bool]
    cpp.gearRequestRaceState.restype = None
    cpp.automatic.argtypes = [c.POINTER(Parameters), c.POINTER(Derived), c.POINTER(State), c.c_float, c.c_float, c.c_float]
    cpp.automatic.restype = None
    rng = random.Random(0x4AABED1)
    counts, failures = {}, []

    def check(name, expected, actual, case):
        counts[name] = counts.get(name, 0) + 1
        equal = (struct.pack("<f", expected) == struct.pack("<f", actual)) if isinstance(expected, float) else expected == actual
        if not equal:
            counts[name + "_failed"] = counts.get(name + "_failed", 0) + 1
            if sum(f["field"] == name for f in failures) < 3:
                failures.append(dict(field=name, expected=expected, actual=actual, case=case))

    original.put(CAR + 0x220, "I", SETTINGS)
    original.put(SETTINGS + 0x40, "7f", 1, 0, 1, 1, 1, 1, 1)
    p = Parameters()
    p.mass, p.maximumVelocity, p.gasOffFactor = 1625, 93.055557, 0.35
    p.minimumRPM, p.redlineRPM, p.gearCount, p.shiftDelay, p.serialNumber = 1030, 7300, 7, 6, 16
    p.velocityToRPM[:] = [-224.831268, 0, 244.404800, 160.820480, 118.499298, 93.106590, 71.946007, 0]
    p.efficiency[:] = [0.8, 0, 0.98, 0.94, 0.8, 0.9, 1.1, 0]
    p.shiftBlip[:] = [0, 0, 250, 250, 200, 150, 100, 100]
    p.brakeBlip[:] = [0, 0, 270, 250, 200, 150, 100, 100]
    # Synthetic torque curve; game assets are not embedded in this test.
    p.torque[:] = [rng.uniform(100, 650) for _ in range(41)]
    for offset, fmt, values in [(4, "f", [p.mass]), (8, "i", [p.gearCount]), (0x10, "i", [p.shiftDelay]),
                                (0x14, "8i", p.shiftBlip), (0x34, "8i", p.brakeBlip),
                                (0x94, "8f", p.velocityToRPM), (0xD4, "8f", p.efficiency), (0x114, "41f", p.torque),
                                (0x1C0, "ii", [p.minimumRPM, p.redlineRPM]), (0x1C8, "f", [p.maximumVelocity]),
                                (0x250, "f", [p.gasOffFactor]), (0x29C, "i", [p.serialNumber])]:
        original.put(PERFORMANCE + offset, fmt, *values)
    original.call(0x4A78D6, floating=False)
    derived = Derived()
    cpp.prepare(p, derived)
    for gear in range(p.gearCount):
        check("rpmToVelocity", original.get(CAR + 0x54C + gear * 4), derived.rpmToVelocity[gear], gear)
        check("effectiveRatio", original.get(CAR + 0x56C + gear * 4), derived.effectiveRatio[gear], gear)
    check("dragCoefficient", original.get(CAR + 0x58C), derived.dragCoefficient, 0)

    # Suppress only local-player sound by choosing an original non-local car.
    original.put(0x6FD3B0, "i", 2)
    original.put(0x6FD4F4, "i", 1)
    original.put(CAR + 0x1F0, "i", 0)
    for case in range(20000):
        automatic = case >= 10000
        original.put(0x6FD548, "i", int(automatic))
        gear = rng.randrange(p.gearCount)
        state = State(rng.randrange(0, 11000), gear, gear, gear, rng.choice([0, 0, 0, 1, 5]),
                      rng.randrange(2), rng.randrange(2), False, rng.randrange(385))
        throttle = rng.randrange(256)
        environment = Environment(rng.uniform(-100, 130), rng.uniform(-100, 130), rng.uniform(-2, 2),
                                  f32(throttle / 255), throttle, rng.randrange(256), rng.randrange(2), rng.randrange(3))
        for offset, fmt, value in [(0x590, "i", state.rpm), (0x50B, "B", state.gear), (0x50A, "B", state.previousGear),
                                   (0x506, "B", state.requestedGear), (0x510, "h", state.shiftTicks), (0x50C, "B", state.shiftedDown),
                                   (0x50D, "B", state.handbrake), (0x594, "i", state.wheelspin), (0x514, "i", state.handbrakeTicks),
                                   (0x4F4, "f", environment.forwardVelocity), (0x5A4, "f", environment.signedPlanarSpeed),
                                   (0x5B0, "f", environment.slipRatio), (0x5F0, "f", environment.throttle),
                                   (0x508, "B", throttle), (0x509, "B", environment.brakeByte),
                                   (0x164, "h", environment.airborne), (0x160, "i", environment.weather)]:
            original.put(CAR + offset, fmt, value)
        description = dict(state={n: getattr(state, n) for n, _ in State._fields_},
                           environment={n: getattr(environment, n) for n, _ in Environment._fields_})
        original.put(CAR + 0x598, "i", 12345)  # Must be cleared, not merely left at its initial zero.
        expected = original.call(0x4AAED1)
        check("front_axle_effect_state", original.get(CAR + 0x598, "i"), 0, description)
        actual = (cpp.powertrainAutomatic if automatic else cpp.powertrain)(p, derived, state, environment)
        check("acceleration", expected, actual, description)
        for name, offset, fmt in [("rpm", 0x590, "i"), ("gear", 0x50B, "B"), ("previousGear", 0x50A, "B"),
                                  ("shiftedDown", 0x50C, "B"), ("shiftTicks", 0x510, "h"),
                                  ("handbrake", 0x50D, "B"), ("wheelspin", 0x594, "i"), ("handbrakeTicks", 0x514, "i")]:
            check(name, original.get(CAR + offset, fmt), getattr(state, name), description)

    # Non-local car in multiplayer: the original still performs all shift state
    # changes, but does not call the local player's gear-change sound routine.
    original.put(0x6FD3B0, "i", 2)
    original.put(0x6FD4F4, "i", 1)
    original.put(CAR + 0x1F0, "i", 0)
    for case in range(10000):
        gear = rng.randrange(p.gearCount)
        state = State(5000, gear, gear, gear, 0, False)
        speed = f32(rng.uniform(-20, 130))
        slip = f32(rng.choice([0.05, -0.05, 0.1, -0.1, rng.uniform(-0.15, 0.15)]))
        throttle = f32(rng.choice([0, 0.9, 1, rng.random()]))
        original.put(CAR + 0x50A, "BBB", state.previousGear, state.gear, state.shiftedDown)
        original.put(CAR + 0x510, "h", state.shiftTicks)
        original.put(CAR + 0x5A4, "f", speed)
        original.put(CAR + 0x5B0, "f", slip)
        original.put(CAR + 0x5F0, "f", throttle)
        original.call(0x4A90A0, floating=False)
        cpp.automatic(p, derived, state, speed, slip, throttle)
        for name, offset, fmt in [("gear", 0x50B, "B"), ("previousGear", 0x50A, "B"),
                                  ("shiftedDown", 0x50C, "B"), ("shiftTicks", 0x510, "h")]:
            check("automatic_" + name, original.get(CAR + offset, fmt), getattr(state, name),
                  dict(gear=gear, speed=speed, slip=slip, throttle=throttle))
    # Exercise complete input routine, comparing its extracted gear-request stage.
    original.put(0x7D3680, "i", 1)
    for offset in [0x200, 0x2E4]: original.put(CAR + offset, "i", 0)
    for case in range(4000):
        automatic = bool(case % 2)
        tick = rng.choice([0, 320, 511, 512, 571, 572, 1000])
        running = tick >= 512
        original.put(0x7D3680, "i", int(running))
        state = State(5000, rng.randrange(p.gearCount), rng.randrange(p.gearCount),
                      rng.randrange(p.gearCount), rng.randrange(8), bool(rng.randrange(2)))
        speed = f32(rng.uniform(-30, 130))
        original.put(0x6FD548, "i", int(automatic))
        original.put(0x7D3684, "i", tick)
        original.put(CAR + 0x50A, "BBB", state.previousGear, state.gear, state.shiftedDown)
        original.put(CAR + 0x506, "B", state.requestedGear)
        original.put(CAR + 0x510, "h", state.shiftTicks)
        original.put(CAR + 0x4F4, "f", speed)
        original.call(0x4A9BC4, floating=False)
        cpp.gearRequestRaceState(p, derived, state, speed, automatic, tick, running)
        for name, offset, fmt in [("gear", 0x50B, "B"), ("previousGear", 0x50A, "B"),
                                  ("requestedGear", 0x506, "B"), ("shiftedDown", 0x50C, "B"), ("shiftTicks", 0x510, "h")]:
            check("request_" + name, original.get(CAR + offset, fmt), getattr(state, name), case)
    original.put(0x6FD548, "i", 0)
    original.put(0x6FD3B0, "i", 0)

    # Manual gear unchanged, before and after GO, no assists: execute the entire original
    # input routine, then compare only the extracted input-ramping state.
    original.put(0x7D3680, "i", 1)
    original.put(0x7D3684, "i", 1000)
    for offset, fmt, value in [(0x506, "B", 2), (0x50B, "B", 2), (0x200, "i", 0), (0x2E4, "i", 0)]:
        original.put(CAR + offset, fmt, value)
    for case in range(3000):
        running = bool(case % 2)
        original.put(0x7D3680, "i", int(running))
        inputs = InputParameters()
        inputs.brakeIncrease[:] = [64, 32, 16, 8, 4, 2, 1, 1]
        inputs.brakeDecrease[:] = [32] * 8
        inputs.turnIn, inputs.turnOut, inputs.steeringTune = 18, 32, rng.choice([1, 1.25, 1.5])
        inputs.digitalBrake, inputs.digitalSteering = rng.randrange(2), rng.randrange(2)
        state = InputState(rng.randrange(256), rng.randrange(256), rng.randrange(-128, 129))
        requested = [rng.randrange(256), rng.randrange(256), rng.randrange(-128, 129)]
        original.put(PERFORMANCE + 0x1F0, "8f", *inputs.brakeIncrease)
        original.put(PERFORMANCE + 0x210, "8f", *inputs.brakeDecrease)
        original.put(PERFORMANCE + 0x240, "2f", inputs.turnIn, inputs.turnOut)
        original.put(SETTINGS + 0x48, "f", inputs.steeringTune)
        original.put(SETTINGS + 0x24, "i", inputs.digitalSteering)
        original.put(SETTINGS + 0x2C, "i", inputs.digitalBrake)
        original.put(CAR + 0x508, "BB", state.throttle, state.brake)
        original.put(CAR + 0x504, "BB", *requested[:2])
        original.put(CAR + 0x518, "ii", requested[2], state.steering)
        original.call(0x4A9BC4, floating=False)
        cpp.inputsRaceState(state, inputs, *requested, running)
        for name, offset, fmt in [("throttle", 0x508, "B"), ("brake", 0x509, "B"), ("steering", 0x51C, "i"),
                                  ("normalizedThrottle", 0x5F0, "f"), ("normalizedBrake", 0x5EC, "f"), ("steeringMagnitude", 0x5E8, "f")]:
            check("input_" + name, original.get(CAR + offset, fmt), getattr(state, name), case)
    args.report.write_text(json.dumps(dict(executable_sha256=original.sha256, counts=counts, failures=failures), indent=2) + "\n")
    print(json.dumps(counts, indent=2))
    if failures:
        print(json.dumps(failures[:2], indent=2))
        raise SystemExit(1)


if __name__ == "__main__":
    main()
