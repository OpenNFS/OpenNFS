"""Compare original middleware volume, modulation and curve lookup arithmetic."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
from oracle_handling import Oracle, SUPPORTED_SHA256, CAR
from unicorn.x86_const import UC_X86_REG_EAX


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.voiceVolume.argtypes = [c.c_int] * 6 + [c.POINTER(c.c_byte)]
    native.voiceVolume.restype = c.c_int
    rng = random.Random(0x566670)
    voice = 0x9ef3b8
    failures = []
    for case in range(20000):
        enabled, mapped = case % 2, case % 3 == 0
        master, volume, bank, amplitude, modulation = [rng.randrange(128) for _ in range(5)]
        if not mapped:
            master, bank, modulation = [rng.randrange(-128, 128) for _ in range(3)]
            if case % 5 == 0:
                volume, amplitude = [rng.randrange(-32768, 32768) for _ in range(2)]
        curve = (c.c_byte * 128)(*[rng.randrange(-128, 128) for _ in range(128)]) if mapped else None
        original.put(0x9ef371, 'b', master)
        original.put(voice + 0x1c, 'I', (volume << 16) & 0xffffffff)
        original.put(voice + 0x2c, 'b', bank)
        original.put(voice + 0x24, 'I', (amplitude << 16) & 0xffffffff)
        original.put(voice + 0x50, 'I', CAR if enabled else 0)
        original.put(voice + 0x3a, 'B', 0)
        original.put(CAR, 'b', modulation)
        original.put(voice + 0x44, 'I', CAR + 0x100 if mapped else 0)
        if mapped:
            original.cpu.mem_write(CAR + 0x100, bytes(curve))
        original.call(0x566670, floating=False, registers={UC_X86_REG_EAX: 0})
        expected = original.get(voice + 0x2d, 'b')
        actual = native.voiceVolume(master, volume, bank, amplitude, modulation, enabled, curve)
        if actual != expected:
            failures.append(dict(case=case, actual=actual, expected=expected))
    report = dict(executable_sha256=original.sha256, cases=20000, failed=len(failures), failures=failures[:20])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
