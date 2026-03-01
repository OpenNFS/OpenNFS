"""Original x86 wheel-force differential tests, including the handbrake curve."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct

from oracle import Oracle, CAR, PERFORMANCE, ARGUMENT
from oracle_powertrain import SETTINGS


class Wheel(c.Structure):
    _fields_ = [(name, c.c_float) for name in ["traction", "grip", "downforce", "steeringTurns", "lateralDemand",
                                              "verticalDemand", "longitudinalDemand", "lateralForce", "verticalForce", "longitudinalForce"]]
    _fields_ += [("front", c.c_bool), ("skid", c.c_float)]


class Environment(c.Structure):
    _fields_ = [(name, c.c_float) for name in ["tireFactor", "lateralGripMultiplier", "minimumSteeringAcceleration",
                                              "forwardVelocity", "slipRatio", "throttle", "roadGrip"]]
    _fields_ += [(name, c.c_int) for name in ["gear", "rpm", "redlineRPM", "steering", "tick", "weather"]]
    _fields_ += [(name, c.c_bool) for name in ["abs", "specialHandling", "assistedGrip", "wheelspin", "handbrake"]]


class State(c.Structure):
    _fields_ = [("frontSkid", c.c_float), ("rearSkid", c.c_float), ("handbrakeTicks", c.c_int), ("slidingWheels", c.c_int)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("bridge", type=Path)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.wheel.argtypes = [c.POINTER(Wheel), c.POINTER(State), c.POINTER(Environment)]
    cpp.wheel.restype = None
    cpp.handbrakeScale.argtypes = [c.c_int]
    cpp.handbrakeScale.restype = c.c_float
    rng = random.Random(0x4ACA4F)
    counts, failures = {}, []

    def check(name, expected, actual, case):
        counts[name] = counts.get(name, 0) + 1
        equal = (struct.pack("<f", expected) == struct.pack("<f", actual)) if isinstance(expected, float) else expected == actual
        if not equal:
            counts[name + "_failed"] = counts.get(name + "_failed", 0) + 1
            if sum(f["field"] == name for f in failures) < 3:
                failures.append(dict(field=name, expected=expected, actual=actual, case=case))

    original.put(CAR + 0x220, "I", SETTINGS)
    for ticks in range(385):
        original.put(CAR + 0x514, "i", ticks)
        check("handbrakeScale", original.call(0x4AC9DD), cpp.handbrakeScale(ticks), ticks)
    for case in range(5000):
        w = Wheel(rng.uniform(-30, 30), rng.uniform(1, 50), rng.uniform(0.5, 2), rng.uniform(-0.08, 0.08),
                  rng.uniform(-1500, 1500), 0, rng.uniform(-1500, 1500), 0, 0, 0, rng.randrange(2), 0)
        s = State(rng.uniform(0, 8), rng.uniform(0, 8), rng.randrange(385), 0)
        e = Environment(rng.uniform(0.8, 1.2), rng.uniform(2, 4), rng.uniform(15, 25), rng.uniform(-100, 100),
                        rng.uniform(-2, 2), rng.random(), rng.uniform(0.5, 1), rng.randrange(8), rng.randrange(1000, 8000),
                        7300, rng.randrange(-128, 129), case, rng.randrange(3), rng.randrange(2), rng.randrange(2),
                        rng.randrange(2), rng.randrange(2), rng.randrange(2))
        original.put(SETTINGS + 0x58, "f", e.tireFactor)
        original.put(0x6FD4FC, "I", 0x20 if e.specialHandling else 0)
        original.put(0x6FD4A4, "i", e.assistedGrip)
        original.put(0x7D3684, "i", e.tick)
        for offset, fmt, value in [(0x160, "i", e.weather), (0x4F4, "f", e.forwardVelocity), (0x5B0, "f", e.slipRatio),
                                   (0x5F0, "f", e.throttle), (0x20C, "f", e.roadGrip), (0x50B, "B", e.gear),
                                   (0x590, "i", e.rpm), (0x51C, "i", e.steering), (0x594, "i", e.wheelspin),
                                   (0x50D, "B", e.handbrake), (0x5C0, "f", s.frontSkid), (0x5C4, "f", s.rearSkid),
                                   (0x514, "i", s.handbrakeTicks), (0x59C, "i", s.slidingWheels)]:
            original.put(CAR + offset, fmt, value)
        original.put(PERFORMANCE + 0x23C, "f", e.minimumSteeringAcceleration)
        original.put(PERFORMANCE + 0x248, "f", e.lateralGripMultiplier)
        original.put(PERFORMANCE + 0x1D4, "B", e.abs)
        original.put(PERFORMANCE + 0x1C4, "i", e.redlineRPM)
        original.cpu.mem_write(ARGUMENT, bytes(w))
        description = dict(wheel={n: getattr(w, n) for n, _ in Wheel._fields_},
                           environment={n: getattr(e, n) for n, _ in Environment._fields_},
                           state={n: getattr(s, n) for n, _ in State._fields_})
        original.call(0x4ACA4F, ARGUMENT, floating=False)
        cpp.wheel(w, s, e)
        for field, _ in Wheel._fields_:
            if field != "front": check(field, original.get(ARGUMENT + getattr(Wheel, field).offset), getattr(w, field), description)
        for field, offset, fmt in [("frontSkid", 0x5C0, "f"), ("rearSkid", 0x5C4, "f"),
                                  ("handbrakeTicks", 0x514, "i"), ("slidingWheels", 0x59C, "i")]:
            check(field, original.get(CAR + offset, fmt), getattr(s, field), description)
    args.report.write_text(json.dumps(dict(executable_sha256=original.sha256, counts=counts, failures=failures), indent=2) + "\n")
    print(json.dumps(counts, indent=2))
    if failures:
        print(json.dumps(failures[:2], indent=2))
        raise SystemExit(1)


if __name__ == "__main__":
    main()
