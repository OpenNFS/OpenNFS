"""Compare recovered High Stakes functions with the owner's original executable."""
import argparse
import ctypes as c
import json
import math
from pathlib import Path
import random
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "nfs3"))
from oracle import Oracle, CAR, PERFORMANCE, f32

SUPPORTED_SHA256 = {"17a0f96c3bcfb94fc72d31a429ef56e14ec028e4a6ed1f692cdd8efc0b762980"}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("bridge", type=Path)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    original.put(CAR + 0x474, "I", PERFORMANCE)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.torque.argtypes = [c.POINTER(c.c_float), c.c_int, c.c_float, c.c_int]
    cpp.torque.restype = c.c_float
    for name, signature in {
        "slip": [c.c_float, c.c_float], "planar": [c.c_float, c.c_float], "lateral": [c.c_float],
        "handbrake": [c.c_float, c.c_int, c.c_int, c.c_int], "transfer": [c.c_float, c.c_int, c.c_int],
    }.items():
        getattr(cpp, name).argtypes = signature
        getattr(cpp, name).restype = c.c_float
    rng = random.Random(0x4FDAC0)
    failures, counts = [], {}
    def check(name, expected, actual, inputs):
        counts[name] = counts.get(name, 0) + 1
        if struct.pack("<f", expected) != struct.pack("<f", actual):
            counts[name + "_failed"] = counts.get(name + "_failed", 0) + 1
            if len(failures) < 20:
                failures.append(dict(routine=name, inputs=inputs, expected=expected, actual=actual))
    rpms = list(range(-1000, 12001))
    for rpm in rpms:
        curve = (c.c_float * 21)(*[rng.uniform(0, 1000) for _ in range(21)])
        damage, mode = c.c_float(rng.uniform(0, 1)).value, rng.randrange(5)
        original.put(PERFORMANCE + 0x118, "21f", *curve)
        original.put(CAR + 0x57C, "f", damage)
        original.put(0x7C4CD4, "i", mode)
        expected = original.call(0x4FDAC0, edx=rpm)
        actual = cpp.torque(curve, rpm, damage, mode)
        check("torque", expected, actual, [rpm, damage, mode])
    # x87 PC=24 still has an extended exponent. Cover squared velocities that
    # underflow/overflow binary32 even though the final magnitude is finite.
    for case in range(10000):
        exponent=rng.randrange(-149,127)
        x=f32(math.ldexp(rng.uniform(-1,1),exponent))
        z=f32(math.ldexp(rng.uniform(-1,1),exponent))
        original.put(CAR+0x434,'f',x); original.put(CAR+0x43c,'f',z)
        original.call(0x501800,floating=False)
        check('planar_extended_exponent',original.get(CAR+0x4f4),cpp.planar(x,z),[x,z])
    boundaries = [-5.000001, -5., -2., -1., -0., 0., 1., 2., 5., 5.000001]
    for case in range(5000):
        x, z = f32(rng.uniform(-100, 100)), f32(boundaries[case] if case < len(boundaries) else rng.uniform(-120, 120))
        original.put(CAR + 0x434, "f", x)
        original.put(CAR + 0x43C, "f", z)
        original.call(0x5017B0, floating=False)
        check("slip", original.get(CAR + 0x500), cpp.slip(x, z), [x, z])
        original.call(0x501800, floating=False)
        check("planar", original.get(CAR + 0x4F4), cpp.planar(x, z), [x, z])
        velocity = f32(boundaries[case] if case < len(boundaries) else rng.uniform(-3, 3))
        original.put(CAR + 0x434, "f", velocity)
        original.call(0x502840, floating=False)
        check("lateral", original.get(CAR + 0x434), cpp.lateral(velocity), [velocity])
        weather, gear, enabled = rng.randrange(3), rng.randrange(8), rng.randrange(2)
        original.put(CAR + 0xE0, "i", weather)
        original.put(CAR + 0x453, "B", gear)
        original.put(CAR + 0x455, "B", enabled)
        original.put(CAR + 0x43C, "f", velocity)
        original.call(0x502900, floating=False)
        check("handbrake", original.get(CAR + 0x43C), cpp.handbrake(velocity, enabled, gear, weather), [velocity, enabled, gear, weather])
        original.put(CAR + 0x50C, "f", x)
        original.put(CAR + 0x4E4, "i", enabled)
        original.call(0x502600, floating=False)
        check("transfer", original.get(CAR + 0x50C), cpp.transfer(x, enabled, weather), [x, enabled, weather])
    report = dict(executable_sha256=original.sha256, counts=counts, failures=failures)
    args.report.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))
    return int(bool(failures))


if __name__ == "__main__":
    raise SystemExit(main())
