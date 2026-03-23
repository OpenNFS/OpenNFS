"""Compare original lap crossing and ordering, including consecutive row updates."""
import argparse
import ctypes as c
import json
import random
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable', type=Path)
    ap.add_argument('bridge', type=Path)
    ap.add_argument('--report', type=Path, required=True)
    ap.add_argument('--cases', type=int, default=10000)
    args = ap.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.raceProgress.argtypes = [c.POINTER(c.c_int)]
    cpp.raceProgress.restype = None
    rng = random.Random(0x44def0)
    failed = 0
    failures = []
    offsets = [0xf0, 0x1fc, 0x200, 0xf4]
    for case in range(args.cases):
        count = rng.randrange(3, 10001)
        reverse = rng.randrange(2)
        state = [rng.randrange(count), rng.randrange(-2, 100), rng.randrange(5), -1]
        for offset, value in zip(offsets, state):
            original.put(CAR + offset, 'i', value)
        original.put(0x65a9d0, 'i', count)
        original.put(0x7c4cf0, 'i', reverse)
        # Exact third boundaries, a full wrap, repeated rows and jumps across
        # either seam exercise both crossing debt and ordinary progression.
        rows = [0, count-1, 0, 0, count//3, 2*(count//3),
                2*(count//3)+1, count//3-1, rng.randrange(count)]
        for row in rows:
            original.put(CAR + 0xf8, 'i', row)
            original.call(0x44def0, floating=False)
            original.call(0x44e0d0, floating=False)
            expected = [original.get(CAR + offset, 'i') for offset in offsets]
            data = (c.c_int * 7)(*state, row, count, reverse)
            cpp.raceProgress(data)
            state = list(data)[:4]
            if state != expected:
                failed += 1
                if len(failures) < 10:
                    failures.append(dict(case=case, row=row, expected=expected, actual=state))
    report = dict(executable_sha256=original.sha256, cases=args.cases,
                  transitions=args.cases*9, failed=failed, failures=failures)
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))
    return int(failed != 0)


if __name__ == '__main__':
    raise SystemExit(main())
