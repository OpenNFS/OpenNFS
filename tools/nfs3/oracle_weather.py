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
    parser.add_argument('--game', choices=['nfs3','nfs4'], default='nfs3')
    args = parser.parse_args()
    if args.game=='nfs4':
        original=Oracle(args.executable,{'17a0f96c3bcfb94fc72d31a429ef56e14ec028e4a6ed1f692cdd8efc0b762980'})
        cycle_fn,section_fn=0x542c90,0x542d90
        durations_addr,start_addr,tick_addr=0x8b1bbc,0x8b1be8,0x853b5c
        section_addr,offset_addr,maximum_addr,road_addr=0x8b1bdc,0x8b1be4,0x8b1bd4,0x65a9d0
    else:
        original = Oracle(args.executable)
        cycle_fn,section_fn=0x4dd330,0x4dd3d0
        durations_addr,start_addr,tick_addr=0x8ca1f0,0x8ca248,0x7d3684
        section_addr,offset_addr,maximum_addr,road_addr=0x8ca23c,0x8ca244,0x8ca234,0x5dd940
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
        original.put(durations_addr, '4i', *endpoints)
        original.put(start_addr, 'i', start)
        original.put(tick_addr, 'i', tick)
        original.call(cycle_fn, floating=False, registers={UC_X86_REG_EAX: maximum})
        expected = c.c_int(original.cpu.reg_read(UC_X86_REG_EAX)).value
        expected_start = struct.unpack('<i', original.cpu.mem_read(start_addr, 4))[0]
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
        original.put(section_addr, '3h', start, end, fade)
        original.put(offset_addr, 'i', offset)
        original.put(maximum_addr, 'i', maximum)
        original.put(road_addr, 'i', road)
        original.call(section_fn, floating=False, registers={UC_X86_REG_EAX: slice & 0xffffffff})
        expected = c.c_int(original.cpu.reg_read(UC_X86_REG_EAX)).value
        actual = native.weatherSection(maximum, slice, start, end, fade, offset, road)
        counts['section'] += 1
        if expected != actual:
            failures.append(dict(kind='section', case=case, expected=expected, actual=actual))
    report = dict(game=args.game,executable_sha256=original.sha256, cases=counts, failed=len(failures), failures=failures[:8])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
