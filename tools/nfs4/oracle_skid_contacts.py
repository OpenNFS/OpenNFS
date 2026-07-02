"""Run original HS contact/material transitions through the complete skid writer."""
import argparse
import ctypes as c
import json
import random
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from unicorn.x86_const import UC_X86_REG_EBX


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.sampleContactMark.argtypes = [c.c_int, c.c_float, c.c_int, c.c_int]
    native.readSkidMarks.argtypes = [c.POINTER(c.c_ubyte), c.POINTER(c.c_float), c.POINTER(c.c_uint)]
    native.contactMarkType.argtypes = [c.POINTER(c.c_float)]
    native.resetSkidMarks()
    storage = CAR + 0x4000
    original.put(0x867504, 'I', storage)
    original.cpu.mem_write(storage, bytes(0x3614))
    original.cpu.mem_write(0x8ae384, bytes(0x34))
    original.put(0x5e062c, '3f', 0, 0, 0)
    original.put(CAR + 0x14, '3f', 0, 0, 10)
    original.put(CAR + 0x34, '9f', 1, 0, 0, 0, 1, 0, 0, 0, 1)
    original.put(CAR + 0x19c, 'f', 10)
    original.put(CAR + 0x9bc, 'f', 1)
    original.put(CAR + 0xa2c, '3f', .18, .19, .19)
    original.put(CAR + 0x30c, '3f', 0, 1, 0)
    original.put(CAR + 0x32c, 'I', CAR + 0x2000)
    original.put(CAR + 0x2008, 'B', 1)
    rng = random.Random(0x44aea0)
    failures, tick, steps = [], 0, 0
    for step in range(6000):
        tick += int(step % 7 != 0)
        z = c.c_float((step % 100) * .1).value
        touching = int(rng.random() > .1)
        material = rng.choices([0, 1, 2], [2, 7, 1])[0]
        original.put(0x853b5c, 'i', tick)
        original.put(CAR + 0x2f0, '3f', 0, 0, z)
        original.put(CAR + 0x328, 'I', int(touching))
        original.call(0x44aea0 if material else 0x44ada0, edx=0, floating=False, registers={UC_X86_REG_EBX: material})
        native.sampleContactMark(tick, z, touching, material)
        packed, state, integers = (c.c_ubyte * 0x3614)(), (c.c_float * 9)(), (c.c_uint * 10)()
        native.readSkidMarks(packed, state, integers)
        expected = bytes(original.cpu.mem_read(storage, 0x3614))
        position = (c.c_float * 3)()
        actual_type = native.contactMarkType(position)
        steps += 1
        if (expected != bytes(packed) or actual_type != original.get(CAR + 0x9cc, 'B') or
            list(position) != [original.get(CAR + 0x9d0 + i * 4) for i in range(3)] or
            integers[2] != original.get(0x8ae3b0, 'I')):
            differences = [i for i, (a, b) in enumerate(zip(expected, packed)) if a != b]
            failures.append(dict(step=step, material=material, touching=touching, differences=differences[:20],
                                 actual_type=actual_type, expected_type=original.get(CAR + 0x9cc, 'B')))
            break
    report = dict(executable_sha256=original.sha256, transitions=steps, failures=failures, stubs=[],
                  scope='0044aea0/0044ada0 with original strength, width, geometry, storage and RNG; no particles/GPU')
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
