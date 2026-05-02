"""Compare per-voice timer transitions; stub device/recalculation calls, record events."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
from oracle_handling import Oracle, SUPPORTED_SHA256, CAR
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EIP, UC_X86_REG_ESP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.voiceEnvelope.argtypes = [c.POINTER(c.c_int), c.POINTER(c.c_int)]
    native.voiceEnvelope.restype = None
    events = [0, 0, 0]
    def stub(cpu, address, size, user):
        if address in (0x567cfc, 0x566670, 0x54b010):
            events[(0x567cfc, 0x566670, 0x54b010).index(address)] = 1
        stack = cpu.reg_read(UC_X86_REG_ESP)
        cpu.reg_write(UC_X86_REG_EIP, original.get(stack, 'I'))
        cpu.reg_write(UC_X86_REG_ESP, stack + 4)
    for address in (0x54937c, 0x567cfc, 0x567da0, 0x566670, 0x566710, 0x54b010):
        original.cpu.hook_add(UC_HOOK_CODE, stub, begin=address, end=address)
    rng = random.Random(0x54b760)
    voice = 0x9ef3b8
    offsets = [0x14, 0x18, 0x1c, 0x20, 0x24, 0x28, 0x30, 0x31, 0x3a, 0x38, 0x3b, 0x39]
    formats = ['i'] * 6 + ['b', 'b', 'B', 'B', 'B', 'B']
    failures = []
    transitions = 0
    for case in range(5000):
        values = [rng.choice([0, rng.randrange(-100000, 100001)]), rng.randrange(-65536, 128 << 16),
                  rng.randrange(128 << 16), rng.choice([0, rng.randrange(-100000, 100001)]),
                  rng.randrange(128 << 16), rng.choice([0, 1, 2, 100, 0x7fffffff]),
                  8, rng.randrange(8), rng.randrange(256), rng.randrange(256),
                  rng.randrange(256), rng.randrange(256), case % 2, (case // 2) % 2, 0, 0, 0]
        points = (c.c_int * 16)(*[value for _ in range(8) for value in
                                (rng.choice([-1, 1, 2, 8, 100]), rng.randrange(128))])
        data = (c.c_int * 17)(*values)
        original.cpu.mem_write(voice, bytes(3200))
        original.put(voice, 'i', 1)
        original.put(voice + 0xc, 'B', 1)
        original.put(0x9ef375, 'B', 0)
        original.put(voice + 0x40, 'I', CAR)
        original.cpu.mem_write(CAR, bytes(points))
        original.put(voice + 0x50, 'I', CAR + 0x100 if values[12] else 0)
        original.put(voice + 0x54, 'I', CAR + 0x200 if values[13] else 0)
        for offset, fmt, value in zip(offsets, formats, values):
            original.put(voice + offset, fmt, value)
        for tick in range(16):
            events[:] = [0, 0, 0]
            original.call(0x54b760, floating=False)
            native.voiceEnvelope(data, points)
            expected = [original.get(voice + offset, fmt) for offset, fmt in zip(offsets, formats)]
            expected += values[12:14] + events
            transitions += 1
            if list(data) != expected:
                failures.append(dict(case=case, tick=tick, actual=list(data), expected=expected))
                break
            if events[2]:
                break
    report = dict(executable_sha256=original.sha256, voices=5000, transitions=transitions,
                  failed=len(failures), failures=failures[:10])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
