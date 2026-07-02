"""Compare original HS wheel-effect strength and installed surface mark types."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from unicorn.x86_const import UC_X86_REG_EBX


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.wheelEffect.argtypes = [c.POINTER(c.c_float), c.POINTER(c.c_int)]
    native.wheelEffect.restype = c.c_float
    native.wheelMark.argtypes = [c.c_float, c.c_uint, c.c_uint]
    native.wheelMarkStrength.argtypes = [c.POINTER(c.c_float), c.c_int, c.c_int, c.c_int, c.POINTER(c.c_float)]
    native.wheelMarkStrength.restype = c.c_float
    rng = random.Random(0x44b9f0)
    failures, counts = [], dict(strength=0, surface=0, opacity_strength=0)
    maximum_error = 0.
    maximum_width_error = 0.
    for case in range(12000):
        values = (c.c_float * 5)(rng.choice([1., .9, .8999999, .9000001, -1.]),
                                 rng.uniform(-1, 2), rng.uniform(-1, 20), rng.uniform(-2, 2), rng.uniform(-1, 100))
        flags = (c.c_int * 6)(int(case % 19 == 0), rng.randrange(4), rng.randrange(4), rng.randrange(2), rng.randrange(128), case % 4)
        original.put(CAR + 0x80, 'f', values[0])
        original.put(CAR + 0x510, '2f', *values[1:3])
        original.put(CAR + 0x500, 'f', values[3])
        original.put(CAR + 0x19c, 'f', values[4])
        original.put(CAR + 0x1a4, 'h', flags[0])
        original.put(0x7c4bec, 'i', flags[1])
        original.put(CAR + 0x800, 'i', flags[2])
        original.put(CAR + 0x1f9, 'B', flags[3] * 2)
        original.put(CAR + 0x77e, 'B', flags[4])
        expected = original.call(0x44b9f0, edx=flags[5])
        actual = native.wheelEffect(values, flags)
        counts['strength'] += 1
        if struct.pack('<f', actual) != struct.pack('<f', expected):
            failures.append(dict(values=list(values), flags=list(flags), expected=expected, actual=actual))
            break
    for case in range(6000):
        data = (c.c_float * 14)(*[rng.uniform(-10, 10) for _ in range(6)],
                                rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(0, 100), rng.random(),
                                rng.uniform(.05, .5), rng.uniform(.1, 1), rng.uniform(.1, 1))
        steering, axle, front = rng.randrange(-128, 129), rng.randrange(-2, 3), case % 2
        original.put(CAR + 0x14, '3f', *data[:3])
        original.put(CAR + 0x58, '3f', *data[3:6])
        original.put(CAR + 0x34, '9f', 1, 0, 0, 0, 1, 0, *data[6:9])
        original.put(CAR + 0x19c, 'f', data[9])
        wheel = 0 if front else 2
        original.put(CAR + 0x9bc + wheel * 4, 'f', data[10])
        original.put(CAR + 0xa2c + wheel * 12, '3f', *data[11:14])
        original.put(CAR + 0x464, 'i', steering)
        original.put(CAR + (0x4e8 if front else 0x4e4), 'i', axle)
        expected = original.call(0x4497d0, edx=wheel, registers={UC_X86_REG_EBX: CAR + 0x3000})
        width = c.c_float()
        actual = native.wheelMarkStrength(data, steering, axle, front, c.byref(width))
        expected_width = original.get(CAR + 0x3000)
        width_error = abs(width.value - expected_width)
        maximum_width_error = max(maximum_width_error, width_error)
        error = abs(actual - expected)
        maximum_error = max(maximum_error, error)
        counts['opacity_strength'] += 1
        if error > .000001 or width_error > .000001:
            failures.append(dict(values=list(data), steering=steering, axle=axle, front=front, expected=expected, actual=actual,
                                 expected_width=expected_width, width=width.value))
            break
    for weather in range(3):
        for surface in range(32):
            for effect in [0., -0., 1., .00001]:
                expected = original.get(0x5bfe10 + weather * 0x360 + (surface & 15) * 36, 'i') if effect else 0
                actual = native.wheelMark(effect, surface, weather)
                counts['surface'] += 1
                if actual != expected:
                    failures.append(dict(weather=weather, surface=surface, effect=effect, expected=expected, actual=actual))
    report = dict(executable_sha256=original.sha256, counts=counts, failures=failures, maximum_opacity_strength_error=maximum_error,
                  maximum_width_error=maximum_width_error,
                  scope='0044b9f0 binary32 results, both 004497d0 outputs and original mark-type table; no particles or rendering', stubs=[])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
