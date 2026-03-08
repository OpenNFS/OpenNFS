"""Compare original High Stakes shape-specific support and assist gates."""
import argparse
import ctypes as c
import json
import math
import random
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from unicorn.x86_const import UC_X86_REG_EAX


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.supported.argtypes = [c.POINTER(c.c_float)]
    cpp.supported.restype = c.c_int
    rng = random.Random(0x4F36B0)
    failed, failures, supported_count = 0, [], 0
    for case in range(12000):
        angle = rng.uniform(-3, 3)
        sine, cosine = math.sin(angle), math.cos(angle)
        values = [rng.uniform(-1, 1) for _ in range(3)]
        values += [cosine, sine, 0, -sine, cosine, 0, 0, 0, 1]
        values += [rng.uniform(.2, 3) for _ in range(3)]
        values += [rng.uniform(-1, 1) for _ in range(3)]
        values += [rng.uniform(-1, 1) for _ in range(6)]
        vehicle, player_assist, flags = rng.randrange(2), rng.randrange(2), rng.randrange(8)
        assisted = (vehicle and player_assist and flags & 4) or (flags & 2 and not flags & 1)
        values += [case % 4, bool(assisted), rng.randrange(2), rng.choice([0, 0, 0, 2, 8])]
        data = (c.c_float * 28)(*values)
        if case < 100:
            # Straddle the five-degree support boundary using binary32 inputs.
            data[12:15] = [1, 1, 1]
            data[15:18] = [math.tan(math.radians(5)) * (1 + (case - 50) * 1e-7), 1, 0]
            data[25] = 0
            vehicle, player_assist, flags = 0, 0, 0
        for index, offset, count in [(0,8,3),(3,0x34,9),(12,0x90,3),(15,0x7C,3),(21,0x11C,3)]:
            original.put(CAR + offset, str(count) + 'f', *data[index:index+count])
        original.put(CAR + 0xA0, 'I', int(data[24]))
        original.put(CAR + 6, 'B', vehicle)
        original.put(CAR + 0x1F8, 'I', flags)
        original.put(0x7C4CCC, 'I', player_assist)
        original.put(CAR + 0x138, 'I', CAR + 0x2100 if data[26] else 0)
        original.put(CAR + 0x10C, 'I', CAR + 0x2000)
        original.put(CAR + 0x2000, '3f', *data[18:21])
        original.put(CAR + 0x144, 'I', int(data[27]))
        original.call(0x4F36B0, floating=False)
        expected = original.cpu.reg_read(UC_X86_REG_EAX)
        actual = cpp.supported(data)
        supported_count += expected != 0
        if expected != actual:
            failed += 1
            if len(failures) < 10:
                failures.append(dict(case=case, inputs=list(data), expected=expected, actual=actual))
    report = dict(executable_sha256=original.sha256, cases=12000, supported=supported_count, failed=failed, failures=failures)
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))
    return int(bool(failed))


if __name__ == '__main__':
    raise SystemExit(main())
