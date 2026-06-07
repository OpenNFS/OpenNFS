"""Compare NFS3 packed vertex lighting against the unmodified executable routine."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
from oracle import Oracle, CAR, SUPPORTED_SHA256
from unicorn.x86_const import UC_X86_REG_EAX


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.nfs3AmbientColour.argtypes = [c.c_uint, c.c_int, c.c_int, c.c_int]
    native.nfs3AmbientColour.restype = c.c_uint
    rng = random.Random(0x419660)
    failures = []
    cases = [(v * 0x01010101, (p, p, p)) for v in range(256) for p in (-1, 0, 1, 99, 100, 101, 199, 200)]
    cases += [(rng.getrandbits(32), tuple(rng.randrange(-100, 301) for _ in range(3))) for _ in range(10000)]
    for colour, percentages in cases:
        original.put(CAR, 'I', colour)
        original.put(0x55d148, '3i', *percentages)
        original.call(0x419660, edx=CAR, floating=False, registers={UC_X86_REG_EAX: 1})
        expected = int.from_bytes(original.cpu.mem_read(CAR, 4), 'little')
        actual = native.nfs3AmbientColour(colour, *percentages)
        if expected != actual:
            failures.append(dict(colour=colour, percentages=percentages, expected=expected, actual=actual))
    report = dict(executable_sha256=original.sha256, cases=len(cases), failed=len(failures), failures=failures[:8])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
