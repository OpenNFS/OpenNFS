"""Compare NFS3 random state transitions, including carry boundaries."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
from oracle import Oracle
from unicorn.x86_const import UC_X86_REG_EAX


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable)
    native = c.CDLL(str(args.bridge.resolve()))
    native.nfs3Random.argtypes = [c.POINTER(c.c_uint)]
    native.nfs3Random.restype = c.c_uint
    rng = random.Random(0x4e0d88)
    states = [[0]*6, [0xffffffff]*6]
    states += [[rng.choice([0,1,0xfffffffe,0xffffffff]) for _ in range(6)] for _ in range(2000)]
    states += [[rng.getrandbits(32) for _ in range(6)] for _ in range(8000)]
    failures = []
    cases = 0
    for state in states:
        actual_state = (c.c_uint * 6)(*state)
        original.put(0x5644e0, '6I', *state)
        for step in range(4):
            original.call(0x4e0d88, floating=False)
            expected = original.cpu.reg_read(UC_X86_REG_EAX)
            expected_state = struct.unpack('<6I', original.cpu.mem_read(0x5644e0, 24))
            actual = native.nfs3Random(actual_state)
            cases += 1
            if actual != expected or tuple(actual_state) != expected_state:
                failures.append(dict(state=state, step=step, actual=actual, expected=expected))
    report = dict(executable_sha256=original.sha256, cases=cases, failed=len(failures), failures=failures[:8])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
