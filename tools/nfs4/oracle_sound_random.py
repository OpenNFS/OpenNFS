"""Compare original bank random offsets and all six shared RNG state words."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
from oracle_handling import Oracle, SUPPORTED_SHA256
from unicorn.x86_const import UC_X86_REG_EAX


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.soundRandomOffset.argtypes = [c.c_int, c.POINTER(c.c_uint)]
    native.soundRandomOffset.restype = c.c_int
    rng = random.Random(0x579530)
    failures = []
    transitions = 0
    for case in range(1000):
        words = [rng.getrandbits(32) for _ in range(6)]
        if case % 17 == 0: words = [0xffffffff] * 6
        original.put(0x5c3a68, '6I', *words)
        state = (c.c_uint * 6)(*words)
        for step in range(64):
            ranges = [-2147483648, -1, 0, 1, 127, 16384, 65535, 65536, 65537, 2147483647]
            extent = ranges[step] if step < len(ranges) else rng.randrange(-100000, 100001)
            original.call(0x579530, floating=False, registers={UC_X86_REG_EAX: extent & 0xffffffff})
            expected = c.c_int(original.cpu.reg_read(UC_X86_REG_EAX)).value
            actual = native.soundRandomOffset(extent, state)
            expected_state = [original.get(0x5c3a68 + i * 4, 'I') for i in range(6)]
            transitions += 1
            if actual != expected or list(state) != expected_state:
                failures.append(dict(case=case, step=step, range=extent, actual=actual, expected=expected,
                                     state=list(state), expected_state=expected_state))
                break
        if failures: break
    report = dict(executable_sha256=original.sha256, transitions=transitions, failed=len(failures), failures=failures)
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
