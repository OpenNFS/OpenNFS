"""Bitwise checks of High Stakes position, orientation and box-plane geometry."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256, f32


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("bridge", type=Path)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.body.argtypes = [c.POINTER(c.c_float), c.c_uint]
    cpp.body.restype = None
    rng = random.Random(0x4F6EF0)
    counts, failures = {}, []
    def check(name, actual, expected, case):
        counts[name] = counts.get(name, 0) + 1
        if struct.pack('<' + 'f' * len(actual), *actual) != struct.pack('<' + 'f' * len(expected), *expected):
            counts[name + '_failed'] = counts.get(name + '_failed', 0) + 1
            if len(failures) < 20:
                failures.append(dict(routine=name, case=case, actual=actual, expected=expected))
    def read(offset, count):
        return list(struct.unpack('<' + 'f' * count, original.cpu.mem_read(CAR + offset, count * 4)))
    threshold = struct.unpack('<f', struct.pack('<I', 0x37fba882))[0]
    previous = None
    for case in range(6000):
        frequency = 32 if case % 2 else 64
        values = [rng.uniform(-1000, 1000) for _ in range(3)]
        values += [rng.uniform(-100, 100) for _ in range(3)]
        values += [v + rng.uniform(-.001, .001) for v in [1,0,0,0,1,0,0,0,1]]
        angular = [rng.uniform(-3, 3) for _ in range(3)]
        if case < 12:
            angular = [0., 0., 0.]
            angular[case % 3] = threshold * frequency * [0, .9999, 1, 1.0001][case // 3]
        values += angular
        values += [rng.uniform(-1, 1) for _ in range(3)]
        values += [rng.uniform(.1, 3) for _ in range(3)]
        values += [rng.uniform(-1000, 1000) for _ in range(3)]
        values += [rng.uniform(0, .04), rng.randrange(256)]
        if case >= 5000:
            values[0:3] = previous[0:3]
            values[6:15] = previous[6:15]
            values[27:29] = previous[27:29]
        data = (c.c_float * 33)(*values)
        original.put(CAR + 4, 'B', 1)
        original.put(0x853B5C, 'i', 1)
        original.put(0x853B64, 'i', 0)
        for index, offset, count in [(0,8,3),(3,0x14,3),(6,0x34,9),(15,0x58,3),
                                      (18,0xB0,3),(21,0x90,3),(24,0xC8,3),(27,0x8C,1)]:
            original.put(CAR + offset, str(count) + 'f', *data[index:index+count])
        original.put(CAR + 0x88, 'B', int(data[28]))
        original.put(CAR + 0xA0, 'i', 0)
        original.call(0x4F6850, floating=False)
        original.call(0x4F6EF0, edx=frequency, floating=False)
        clearance = original.call(0x4F3FC0)
        original.call(0x4F5F20, floating=False)
        cpp.body(data, frequency)
        for name, index, offset, count in [('position',0,8,3),('orientation',6,0x34,9),
                                          ('normal',29,0x7C,3),('airborne_limit',15,0x58,3),
                                          ('accumulated',27,0x8C,1)]:
            check(name, list(data[index:index+count]), read(offset,count), case)
        check('countdown', [data[28]], [original.get(CAR+0x88,'B')], case)
        check('clearance', [data[32]], [clearance], case)
        previous = list(data)
    report = dict(executable_sha256=original.sha256, counts=counts, failures=failures)
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
