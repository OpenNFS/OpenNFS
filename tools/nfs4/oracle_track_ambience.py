"""Compare composed track ambience with original traversal, geometry, gates and RNG."""
import argparse
import ctypes as c
import json
import math
from pathlib import Path
import random
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256, f32
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_EIP, UC_X86_REG_ESP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.trackAmbience.argtypes = [c.POINTER(c.c_short), c.POINTER(c.c_uint), c.POINTER(c.c_int), c.c_uint,
                                    c.POINTER(c.c_float), c.POINTER(c.c_int), c.c_uint, c.POINTER(c.c_int),
                                    c.POINTER(c.c_uint), c.POINTER(c.c_int)]
    native.trackAmbience.restype = c.c_int
    requests, stopped = [], []

    def boundary(cpu, address, size, user):
        stack = cpu.reg_read(UC_X86_REG_ESP)
        adjustment = 4
        if address == 0x42ce90:
            requests.extend([c.c_int(cpu.reg_read(reg)).value for reg in
                             (UC_X86_REG_EAX, UC_X86_REG_EDX, UC_X86_REG_EBX, UC_X86_REG_ECX)])
            requests.append(original.get(stack + 4, 'i'))
            adjustment = 8
        elif address == 0x42cdf0:
            stopped.append(cpu.reg_read(UC_X86_REG_EAX))
        cpu.reg_write(UC_X86_REG_EIP, original.get(stack, 'I'))
        cpu.reg_write(UC_X86_REG_ESP, stack + adjustment)

    # Only camera block setup and final middleware requests are stubbed.
    for address in (0x4338f0, 0x42ce90, 0x42cdf0):
        original.cpu.hook_add(UC_HOOK_CODE, boundary, begin=address, end=address)
    original.put(0x655b94, 'I', CAR + 0x2000)
    original.put(CAR + 0x2010, 'i', 0)
    rng = random.Random(0x435180437)
    failures, frames = [], 0
    for case in range(500):
        neighbours = [rng.randrange(16) if rng.randrange(10) == 0 else -1 for _ in range(300)]
        counts = [rng.randrange(4) if case % 13 else 0 for _ in range(16)]
        settings = [case % 2, rng.choice([0, 3, 10, 10, 18]), case % 19 == 0,
                    case % 3 == 0, case % 7 == 0, case % 5 == 0]
        position = [f32(rng.uniform(-4000, 4000)) for _ in range(3)]
        angle = rng.uniform(-math.pi, math.pi)
        listener = position + [f32(math.cos(angle)), 0., f32(math.sin(angle)), f32(-math.sin(angle)), 0., f32(math.cos(angle))]
        sources = []
        for i, count in enumerate(counts):
            source = [int(value * 65536) + rng.randrange(-100 * 65536, 100 * 65536) for value in position]
            source.append((rng.choice([0, 1, 1, 2]) << 16) | rng.choice([0, 1, 4, 4, 9]))
            sources.extend(source)
            original.put(0x5e0b6c + i * 0x5e8, '2I', count, CAR + 0x3000 + i * 32)
            original.put(CAR + 0x3000 + i * 32, '4i', *source)
        for i, block in enumerate(neighbours):
            original.put(0x5e0668 + i * 4, '2h', block, 0)
        original.put(CAR, '2i', settings[2], settings[0])
        original.put(CAR + 8, '6f', *listener[:6])
        original.put(CAR + 44, '3f', *listener[6:])
        original.put(CAR + 0x2000, 'i', 16 + settings[0])
        for address, value in zip((0x7c4ce4, 0x7c4bec, 0x5cefdc, 0x7c4cf4), (settings[1], settings[3], settings[4], settings[5])):
            original.put(address, 'i', value)
        phase = c.c_int(1 if case % 2 else rng.randrange(8))
        random_state = (c.c_uint * 6)(*[rng.getrandbits(32) for _ in range(6)])
        original.put(0x5aef44, 'i', phase.value)
        original.put(0x5c3a68, '6I', *random_state)
        initial_frame = rng.getrandbits(32)
        for step in range(16):
            frame = (initial_frame + step) & 0xffffffff
            original.put(0x686378, 'I', frame)
            requests.clear()
            stopped.clear()
            original.call(0x435180, floating=False, registers={UC_X86_REG_EAX: CAR})
            actual = (c.c_int * 1501)()
            stop = native.trackAmbience((c.c_short * 300)(*neighbours), (c.c_uint * 16)(*counts),
                                        (c.c_int * len(sources))(*sources), 16, (c.c_float * 9)(*listener),
                                        (c.c_int * 6)(*settings), frame, c.byref(phase), random_state, actual)
            expected_random = [original.get(0x5c3a68 + i * 4, 'I') for i in range(6)]
            expected_phase = original.get(0x5aef44, 'i')
            frames += 1
            if requests != list(actual)[1:1 + actual[0] * 5] or stopped != ([] if stop < 0 else [stop]) or \
                    phase.value != expected_phase or list(random_state) != expected_random:
                failures.append(dict(case=case, step=step, expected=requests[:50], actual=list(actual)[:51],
                                     stopped=stopped[:], stop=stop, phase=[expected_phase, phase.value],
                                     expected_random=expected_random, actual_random=list(random_state)))
                break
    report = dict(executable_sha256=original.sha256, cases=500, frames=frames, failed=len(failures), failures=failures[:5])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
