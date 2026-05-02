"""Compare original starting-grid rev state, pitch, and shared random consumption."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
from oracle_handling import Oracle, CAR, PERFORMANCE, SUPPORTED_SHA256
from unicorn.x86_const import UC_X86_REG_EAX


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.startingGridEngine.argtypes = [c.POINTER(c.c_int), c.POINTER(c.c_uint), c.c_uint, c.c_int, c.c_int, c.c_int]
    native.startingGridEngine.restype = c.c_int
    original.put(CAR + 0x474, 'I', PERFORMANCE)
    rng = random.Random(0x428640)
    failures = []
    transitions = 0
    for case in range(2000):
        slot = case % 4
        redline = rng.randrange(1500, 15001)
        start = rng.randrange(-300, 301)
        tick = start - rng.randrange(400)
        state = [0] * 7 if case % 2 == 0 else [rng.randrange(500, 16000), rng.randrange(-200, 601),
                rng.randrange(2000, 5001), rng.randrange(4000, 15001), rng.choice([0, 0, 1, 20]), rng.randrange(5), start - rng.randrange(200)]
        random_state = [rng.getrandbits(32) for _ in range(6)]
        if case % 31 == 0:
            random_state = [0xffffffff] * 6
        address = 0x5ced48 + slot * 28
        original.put(address, '7i', *state)
        original.put(0x5c3a68, '6I', *random_state)
        original.put(PERFORMANCE + 0x178, 'i', redline)
        original.put(0x853b64, 'i', start)
        actual_state = (c.c_int * 7)(*state)
        actual_random = (c.c_uint * 6)(*random_state)
        for step in range(128):
            original.put(0x853b5c, 'i', tick + step)
            original.call(0x428640, edx=CAR, floating=False, registers={UC_X86_REG_EAX: slot})
            expected_pitch = c.c_int(original.cpu.reg_read(UC_X86_REG_EAX)).value
            actual_pitch = native.startingGridEngine(actual_state, actual_random, slot, redline, tick + step, start)
            expected_state = [original.get(address + i * 4, 'i') for i in range(7)]
            expected_random = [original.get(0x5c3a68 + i * 4, 'I') for i in range(6)]
            transitions += 1
            if actual_pitch != expected_pitch or list(actual_state) != expected_state or list(actual_random) != expected_random:
                failures.append(dict(case=case, step=step, pitch=[expected_pitch, actual_pitch],
                                     expected=expected_state, actual=list(actual_state),
                                     expected_random=expected_random, actual_random=list(actual_random)))
                break
    report = dict(executable_sha256=original.sha256, cases=2000, transitions=transitions,
                  failed=len(failures), failures=failures[:10])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
