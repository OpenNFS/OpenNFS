"""Compare HS trail sampling and packed block storage, with original RNG intact.

Runs 00539a70 through 00521b00, including vector math and 005474d8.
Does not validate car-effects emission gates, texture decoding, or rasterization.
"""
import argparse
import ctypes as c
import json
import math
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256, f32
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    floats = c.POINTER(c.c_float)
    native.sampleSkidMark.argtypes = [c.c_int, floats, floats, c.c_float, c.c_float, c.c_int, c.c_int, floats]
    native.readSkidMarks.argtypes = [c.POINTER(c.c_ubyte), floats, c.POINTER(c.c_uint)]
    rng = random.Random(0x539a70)
    seed = [4063039062, 2284922601, 3324304687, 117621916, 2654289789, 1876900708]
    storage = CAR + 0x4000
    original.put(0x867504, 'I', storage)
    failures, transitions, maximum_error = [], 0, 0.
    counts = dict(stored=0, pool_wraps=0, block_rejects=0, stopping=0)
    for sequence in range(30):
        native.resetSkidMarks()
        original.cpu.mem_write(storage, bytes(0x3614))
        original.cpu.mem_write(0x8ae384, bytes(0x34))
        original.put(0x5c3a68, '6I', *seed)
        origin = (c.c_float * 3)(13., -2., 7.)
        original.put(0x5e062c, '3f', *origin)
        position = list(origin)
        tick = 0
        for step in range(900):
            previous_count = original.get(storage + 12, 'I')
            previous_position = bytes(original.cpu.mem_read(0x8ae3a0, 12))
            # Long continuous runs wrap the 512-entry block ring. Other runs
            # cover duplicate ticks, final samples, teleports and rejects.
            tick += 0 if sequence % 3 and step % 13 == 0 else 1
            if sequence % 3 == 0:
                position = [f32(13 + 20 * math.sin(step * .03)), -2., f32(7 + 20 * math.cos(step * .03))]
            else:
                position = [f32(p + rng.uniform(-.5, .5)) for p in position]
                if step % 61 == 0: position[0] += 9
                if step % 131 == 0: position = list(origin)
                if step == 200: position = [123., -2., 7.]
            if sequence == 1 and step < 8:
                position = [13., -2., 7. + [0, .25, .25001, .5, 8.25001, 17, 17.25, 17.25001][step]]
            point = (c.c_float * 3)(*position)
            normal = (c.c_float * 3)(0, 1, 0) if sequence < 10 else (c.c_float * 3)(.1, .97, -.13)
            strength = f32(rng.choice([0., 1., -.1, 1.2]) if step % 5 == 0 else rng.random())
            material = 2 if sequence % 2 else 1
            width = f32(.405 if material == 2 else .18)
            stopping = int(sequence % 3 != 0 and step % 43 == 0)
            counts['stopping'] += stopping
            original.put(0x853b5c, 'i', tick)
            original.put(CAR, '3f', *point)
            original.put(CAR + 16, '3f', *normal)
            original.call(0x539a70, edx=0, floating=False,
                          registers={UC_X86_REG_EAX: 0, UC_X86_REG_EBX: CAR, UC_X86_REG_ECX: CAR + 16},
                          stack_arguments=struct.pack('<iffii', stopping, strength, width, material, 0))
            native.sampleSkidMark(tick, point, normal, strength, width, material, stopping, origin)
            packed, state, integers = (c.c_ubyte * 0x3614)(), (c.c_float * 9)(), (c.c_uint * 10)()
            native.readSkidMarks(packed, state, integers)
            expected = bytes(original.cpu.mem_read(storage, 0x3614))
            expected_state = struct.unpack('<9f', original.cpu.mem_read(0x8ae388, 36))
            expected_integers = [original.get(0x8ae384, 'I'), original.get(0x8ae3ac, 'B'),
                                 original.get(0x8ae3b0, 'I'), original.get(0x8ae3b4, 'I')]
            expected_integers += [original.get(0x5c3a68 + i * 4, 'I') for i in range(6)]
            error = max(abs(a - b) for a, b in zip(expected_state, state))
            current_count = original.get(storage + 12, 'I')
            if current_count != previous_count:
                counts['stored'] += 1
                counts['pool_wraps'] += current_count < previous_count
            elif previous_position != bytes(original.cpu.mem_read(0x8ae3a0, 12)) and original.get(0x8ae3ac, 'B'):
                counts['block_rejects'] += 1
            maximum_error = max(maximum_error, error)
            transitions += 1
            if expected != bytes(packed) or expected_integers != list(integers) or error > .00002:
                differences = [i for i, (a, b) in enumerate(zip(expected, packed)) if a != b]
                failures.append(dict(sequence=sequence, step=step, offsets=differences[:20],
                                     error=error, integers=list(integers), expected_integers=expected_integers,
                                     expected_state=expected_state, state=list(state)))
                break
        if failures: break
    report = dict(executable_sha256=original.sha256, transitions=transitions, coverage=counts, failures=failures,
                  maximum_state_error=maximum_error, packed_storage_comparison='byte exact',
                  scope='trail sampling, geometry, opacity, UV repeats, block rings and RNG; no emission gates or GPU', stubs=[])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
