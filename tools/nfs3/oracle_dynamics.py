"""Compare world/local motion damping with the original NFS3 executable."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct

from oracle import Oracle, CAR, PERFORMANCE, f32


class Vector(c.Structure):
    _fields_ = [(axis, c.c_float) for axis in "xyz"]


class Motion(c.Structure):
    _fields_ = [(name, Vector) for name in ("velocity", "angularVelocity", "localVelocity", "localAngularVelocity")]


class Environment(c.Structure):
    _fields_ = [(name, c.c_float) for name in ("throttle", "brake", "slipRatio", "turningCircleRadius", "localGravityForward")] + [
        ("steering", c.c_int), ("gear", c.c_int), ("throttleByte", c.c_uint8), ("brakeByte", c.c_uint8), ("airborne", c.c_bool)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("bridge", type=Path)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.motion.argtypes = [c.c_int, c.POINTER(Motion), c.POINTER(Environment)]
    cpp.motion.restype = None
    cpp.yawDemand.argtypes = [c.c_float] * 4 + [c.c_int] * 2
    cpp.yawDemand.restype = c.c_float
    rng = random.Random(0x4AEA88)
    counts, failures = {}, []

    def check(name, expected, actual, case):
        counts[name] = counts.get(name, 0) + 1
        if struct.pack("<f", expected) != struct.pack("<f", actual):
            counts[name + "_failed"] = counts.get(name + "_failed", 0) + 1
            if sum(f["field"] == name for f in failures) < 3:
                failures.append(dict(field=name, expected=expected, actual=actual, case=case))

    boundaries = [0, -0.0, 1, -1, 2, -2, 4, -4, 5, -5, 20, -20]
    for stage, address in enumerate([0x4AEFFC, 0x4AE79B, 0x4AF140, 0x4AEA88]):
        for case in range(5000):
            state = Motion()
            for name, offset in [("velocity", 0xA4), ("angularVelocity", 0xE4),
                                 ("localVelocity", 0x4EC), ("localAngularVelocity", 0x4F8)]:
                values = [f32(rng.choice(boundaries + [rng.uniform(-1.9, 1.9), rng.uniform(-100, 100)])) for _ in range(3)]
                setattr(state, name, Vector(*values))
                original.put(CAR + offset, "3f", *values)
            environment = Environment(rng.choice([0, 0.5, 0.75, 1]), rng.choice([0, 0.5, 0.75, 1]),
                                      rng.uniform(-0.5, 0.5), rng.uniform(5, 20), rng.choice([0, 0.5, -0.5, 1]),
                                      rng.randrange(-128, 129), rng.randrange(7), rng.choice([0, 31, 32, 255]),
                                      rng.choice([0, 31, 32, 255]), rng.randrange(2))
            for name, offset, fmt in [("throttle", 0x5F0, "f"), ("brake", 0x5EC, "f"), ("slipRatio", 0x5B0, "f"),
                                     ("steering", 0x51C, "i"), ("gear", 0x50B, "B"), ("throttleByte", 0x508, "B"),
                                     ("brakeByte", 0x509, "B"), ("airborne", 0x164, "h")]:
                original.put(CAR + offset, fmt, getattr(environment, name))
            original.put(PERFORMANCE + 0x258, "f", environment.turningCircleRadius)
            original.put(0x7A3A48, "f", environment.localGravityForward)
            description = dict(state={name: [getattr(getattr(state, name), axis) for axis in "xyz"] for name, _ in Motion._fields_},
                               environment={name: getattr(environment, name) for name, _ in Environment._fields_})
            original.call(address, floating=False)
            cpp.motion(stage, state, environment)
            for name, offset in [("velocity", 0xA4), ("angularVelocity", 0xE4),
                                 ("localVelocity", 0x4EC), ("localAngularVelocity", 0x4F8)]:
                for index, axis in enumerate("xyz"):
                    check(f"stage{stage}_{name}_{axis}", original.get(CAR + offset + index * 4),
                          getattr(getattr(state, name), axis), description)
    for case in range(5000):
        values = [f32(rng.uniform(700, 3000)), f32(rng.uniform(0.00001, 0.001)),
                  f32(rng.uniform(-5, 5)), f32(rng.uniform(-120, 120)), rng.randrange(7), rng.randrange(2)]
        for (offset, fmt), value in zip([(0xB0, "f"), (0x100, "f"), (0xE8, "f"), (0x5A4, "f"), (0x50B, "B"), (0x164, "h")], values):
            original.put(CAR + offset, fmt, value)
        check("yawDemand", original.call(0x4AF254), cpp.yawDemand(*values), values)
    args.report.write_text(json.dumps(dict(executable_sha256=original.sha256, counts=counts, failures=failures), indent=2) + "\n")
    print(json.dumps(counts, indent=2))
    if failures:
        print(json.dumps(failures[:3], indent=2))
        raise SystemExit(1)


if __name__ == "__main__":
    main()
