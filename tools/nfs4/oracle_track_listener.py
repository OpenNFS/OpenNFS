"""Compare original fixed-point track-emitter geometry without stubbing helpers."""
import argparse
import ctypes as c
import json
import math
from pathlib import Path
import random
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256, f32
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.trackListener.argtypes = [c.POINTER(c.c_float), c.POINTER(c.c_int), c.POINTER(c.c_int)]
    native.trackListener.restype = None
    rng = random.Random(0x429420)
    failures = []
    for case in range(20000):
        angle = rng.uniform(-math.pi, math.pi)
        listener = [f32(rng.uniform(-12000, 12000)) for _ in range(3)]
        right = [f32(math.cos(angle)), 0., f32(math.sin(angle))]
        forward = [f32(-math.sin(angle)), 0., f32(math.cos(angle))]
        source = [rng.randrange(-12000 * 65536, 12000 * 65536) for _ in range(3)]
        if case % 5 == 0:
            source = [int(value * 65536) + rng.choice([-1, 0, 1, 32768, 65536]) for value in listener]
        if case % 7 == 0:
            listener = [0., 0., 0.]
            source = [rng.choice([-2147483648, -2147483647, -65536, 0, 65536, 2147483647]) for _ in range(3)]
        if case % 11 == 0:
            listener = [value / 65536 for value in [-1.5, .5, 1.5]]
            source = [0, 0, 0]
        if case % 13 == 0:
            right = [f32(rng.uniform(-2, 2)) for _ in range(3)]
            forward = [f32(rng.uniform(-2, 2)) for _ in range(3)]
        original.put(CAR, '3f', *listener)
        original.put(CAR + 12, '3f', *right)
        original.put(CAR + 36, '3f', *forward)
        original.put(CAR + 0x100, '3i', *source)
        original.call(0x429420, edx=CAR + 0x100, floating=False,
                      registers={UC_X86_REG_EAX: CAR, UC_X86_REG_EBX: CAR + 0x200})
        expected = [c.c_int(original.cpu.reg_read(UC_X86_REG_EAX)).value,
                    original.get(CAR + 0x200, 'i'), original.get(CAR + 0x204, 'i')]
        actual = (c.c_int * 3)()
        native.trackListener((c.c_float * 9)(*(listener + right + forward)), (c.c_int * 3)(*source), actual)
        if list(actual) != expected:
            failures.append(dict(case=case, listener=listener, source=source, right=right, forward=forward,
                                 expected=expected, actual=list(actual)))
    report = dict(executable_sha256=original.sha256, cases=20000, failed=len(failures), failures=failures[:10])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
