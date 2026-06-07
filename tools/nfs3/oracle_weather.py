"""Compare original precipitation cycle and road-section density routines."""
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
    native.weatherCycle.argtypes = [c.POINTER(c.c_int), c.POINTER(c.c_int), c.c_int, c.c_int]
    native.weatherCycle.restype = c.c_int
    native.weatherSection.argtypes = [c.c_int] * 7
    native.weatherSection.restype = c.c_int
    rng = random.Random(0x4dd330)
    failures = []
    counts = dict(cycle=0, section=0)
    for case in range(10000):
        durations = [rng.randrange(-100, 2000) for _ in range(4)]
        if case % 5 == 0: durations = [0, 0, 0, 0]
        endpoints = []
        for d in durations: endpoints.append(d + (endpoints[-1] if endpoints else 0))
        start = rng.randrange(100000)
        elapsed = rng.choice(endpoints) + rng.choice([-1, 0, 1]) if case % 2 else rng.randrange(10000)
        tick = start + elapsed
        maximum = rng.randrange(801)
        original.put(0x8ca1f0, '4i', *endpoints)
        original.put(0x8ca248, 'i', start)
        original.put(0x7d3684, 'i', tick)
        original.call(0x4dd330, floating=False, registers={UC_X86_REG_EAX: maximum})
        expected = c.c_int(original.cpu.reg_read(UC_X86_REG_EAX)).value
        expected_start = struct.unpack('<i', original.cpu.mem_read(0x8ca248, 4))[0]
        actual_start = c.c_int(start)
        actual = native.weatherCycle((c.c_int * 4)(*durations), c.byref(actual_start), tick, maximum)
        counts['cycle'] += 1
        if (actual, actual_start.value) != (expected, expected_start):
            failures.append(dict(kind='cycle', case=case, durations=durations, elapsed=elapsed, expected=[expected,expected_start], actual=[actual,actual_start.value]))
    for case in range(10000):
        road = rng.randrange(10, 2000)
        start, end = rng.randrange(road), rng.randrange(road)
        fade, offset = rng.randrange(100), rng.randrange(-10, 11)
        if case % 5 == 0: start = end = fade = 0
        slice = rng.choice([start, end, start+fade, end-fade]) if case % 2 else rng.randrange(road)
        maximum = rng.randrange(801)
        original.put(0x8ca23c, '3h', start, end, fade)
        original.put(0x8ca244, 'i', offset)
        original.put(0x8ca234, 'i', maximum)
        original.put(0x5dd940, 'i', road)
        original.call(0x4dd3d0, floating=False, registers={UC_X86_REG_EAX: slice & 0xffffffff})
        expected = c.c_int(original.cpu.reg_read(UC_X86_REG_EAX)).value
        actual = native.weatherSection(maximum, slice, start, end, fade, offset, road)
        counts['section'] += 1
        if expected != actual:
            failures.append(dict(kind='section', case=case, expected=expected, actual=actual))
    report = dict(executable_sha256=original.sha256, cases=counts, failed=len(failures), failures=failures[:8])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
