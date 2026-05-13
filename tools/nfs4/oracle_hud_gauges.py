"""Compare small HUD needle vertices with HS, stopping before render-state setup.

The original geometry instructions run unmodified. GPU setup and triangle
submission are not executed; this does not validate the rasterized HUD.
"""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256, f32
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ESP, UC_X86_REG_FPCW, UC_X86_REG_EIP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.hudNeedle.argtypes = [c.c_int] + [c.c_float] * 5 + [c.POINTER(c.c_float)]
    cpp.hudNeedle.restype = None
    rng = random.Random(0x4d36d0)
    maximum_error = 0
    cases = 10000
    for kind, entry, vertices in [(0, 0x4d36d0, 0x5baf64), (1, 0x4d4980, 0x5bb2a4)]:
        for case in range(cases):
            reading = f32(rng.uniform(0, 12000 if kind else 130)) if case else 0.
            left, top = f32(rng.uniform(0, 3000)), f32(rng.uniform(0, 1500))
            right, bottom = f32(left + rng.uniform(32, 256)), f32(top + rng.uniform(32, 256))
            original.put(CAR, '4f', top, left, bottom, right)
            stack = CAR + 0xf000
            original.put(stack, 'If', 0x20000006, reading)
            original.cpu.context_restore(original.initial_registers)
            original.cpu.reg_write(UC_X86_REG_EAX, CAR)
            original.cpu.reg_write(UC_X86_REG_ESP, stack)
            original.cpu.reg_write(UC_X86_REG_FPCW, 0x007f)
            original.cpu.emu_start(entry, 0x469170, count=10000)
            if original.cpu.reg_read(UC_X86_REG_EIP) != 0x469170:
                raise RuntimeError('Did not reach the render-state boundary')
            actual = (c.c_float * 6)()
            cpp.hudNeedle(kind, reading, left, top, right, bottom, actual)
            expected = [original.get(vertices + i * 32 + axis * 4) for i in range(3) for axis in range(2)]
            error = max(abs(a - b) for a, b in zip(expected, actual))
            maximum_error = max(maximum_error, error)
            if error > .002:
                raise AssertionError((kind, case, reading, expected, list(actual), error))
    report = dict(executable_sha256=original.sha256, cases_per_gauge=cases,
                  maximum_pixel_error=maximum_error, tolerance_pixels=.002, mismatches=0,
                  scope='needle vertices before render-state setup; no rasterization', stubs=[])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))


if __name__ == '__main__':
    main()
