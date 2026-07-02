"""Compare NFS3 mark strength and the installed game's surface mark table."""
import argparse
import ctypes as c
import json
import random
from pathlib import Path
from oracle import Oracle, CAR


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, {'240a083a78ac3b836f0bdf3fe643a1c6568c12eefa5a186a2f6edd808596dca6'})
    native = c.CDLL(str(args.bridge.resolve()))
    native.nfs3MarkStrength.argtypes = [c.POINTER(c.c_float), c.c_int]
    native.nfs3MarkStrength.restype = c.c_float
    native.nfs3MarkType.argtypes = [c.c_float, c.c_uint, c.c_uint]
    rng = random.Random(0x429880)
    maximum_error, failures, cases = 0., [], 0
    for case in range(12000):
        values = (c.c_float * 10)(*[rng.uniform(-15, 15) for _ in range(6)],
                                 rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(0, 100))
        if case % 127 == 0: values[0:3] = [0, 0, 0]
        axle = rng.randrange(-3, 4)
        front = case % 2
        original.put(CAR + 0xa4, '3f', *values[:3])
        original.put(CAR + 0xe4, '3f', *values[3:6])
        original.put(CAR + 0xd8, '3f', *values[6:9])
        original.put(CAR + 0xb8, 'f', values[9])
        original.put(CAR + (0x598 if front else 0x594), 'i', axle)
        expected = original.call(0x429880, edx=front)
        actual = native.nfs3MarkStrength(values, axle)
        error = abs(actual - expected)
        maximum_error = max(maximum_error, error)
        cases += 1
        if error > .000001:
            failures.append(dict(values=list(values), axle=axle, expected=expected, actual=actual))
            break
    for weather in range(3):
        for surface in range(32):
            for effect in [0., -0., .00001, 10.]:
                expected = original.get(0x553090 + weather * 0x240 + (surface & 15) * 36, 'i') != 0 if effect else False
                actual = native.nfs3MarkType(effect, surface, weather)
                if actual != expected: failures.append(dict(weather=weather, surface=surface, effect=effect))
    report = dict(executable_sha256=original.sha256, strength_cases=cases, table_cases=384,
                  maximum_strength_error=maximum_error, failures=failures, stubs=[],
                  scope='00429880 and mark table; excludes wheel-effect gate, geometry, storage and rendering')
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
