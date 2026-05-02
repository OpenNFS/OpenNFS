"""Compare original listener direction projection and Doppler rate controls."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
from oracle_handling import Oracle, SUPPORTED_SHA256, CAR, PERFORMANCE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.listenerMotion.argtypes = [c.POINTER(c.c_float), c.c_int, c.POINTER(c.c_int)]
    native.listenerMotion.restype = None
    rng = random.Random(0x427520)
    failures = []
    for case in range(20000):
        values = [rng.uniform(-1000, 1000) for _ in range(6)]
        values += [rng.uniform(-1, 1) for _ in range(3)]
        values += [rng.uniform(-200, 200) for _ in range(6)]
        if case % 100 == 0: values[3:6] = values[:3]
        if case < 4:
            values = [0, 0, 0, 0, 0, 10, 0, 0, 1, 0, 0, [-220, -219, -221, 0][case], 0, 0, 0]
        data = (c.c_float * 15)(*values)
        flags = case % 4 if case >= 4 else 1
        original.put(CAR, '3f', *data[:3])
        original.put(PERFORMANCE + 8, '3f', *data[3:6])
        original.put(PERFORMANCE + 0x4c, '3f', *data[6:9])
        original.call(0x427440, edx=PERFORMANCE, floating=False)
        projection = c.c_int(original.cpu.reg_read(UC_X86_REG_EAX)).value
        original.put(0x5cef24, '3f', *data[:3])
        original.put(CAR, '3f', *data[3:6])
        original.put(PERFORMANCE, '3f', *data[9:12])
        original.put(PERFORMANCE + 0x100, '3f', *data[12:15])
        original.call(0x427520, edx=PERFORMANCE if flags & 1 else 0, floating=False,
                      registers={UC_X86_REG_EBX: PERFORMANCE + 0x100 if flags & 2 else 0})
        doppler = c.c_int(original.cpu.reg_read(UC_X86_REG_EAX)).value
        actual = (c.c_int * 2)()
        native.listenerMotion(data, flags, actual)
        if tuple(actual) != (projection, doppler):
            failures.append(dict(case=case, actual=list(actual), expected=[projection, doppler]))
    report = dict(executable_sha256=original.sha256, cases=20000, failed=len(failures), failures=failures[:10])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
