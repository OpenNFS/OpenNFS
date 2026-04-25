"""Compare original cents conversion and cached voice-rate update, without audio stubs."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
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
    native.centsToPlaybackRate.argtypes = [c.c_int]
    native.centsToPlaybackRate.restype = c.c_int
    native.playbackRate.argtypes = [c.c_int] * 8 + [c.POINTER(c.c_ushort)]
    native.playbackRate.restype = None
    failures = []
    for cents in range(-32768, 32768):
        original.call(0x567c80, floating=False, registers={UC_X86_REG_EAX: cents & 0xffffffff})
        expected = c.c_int(original.cpu.reg_read(UC_X86_REG_EAX)).value
        actual = native.centsToPlaybackRate(cents)
        if actual != expected:
            failures.append(dict(cents=cents, expected=expected, actual=actual))
    rng = random.Random(0x567cfc)
    for case in range(10000):
        voice_index = rng.randrange(32)
        voice = 0x9ef3b8 + voice_index * 100
        base, depth, modulation_depth = [rng.randrange(-32768, 32768) for _ in range(3)]
        pitch = rng.randrange(128)
        mapped_pitch, modulation = [rng.randrange(-128, 128) for _ in range(2)]
        mapped, enabled = [rng.randrange(2) for _ in range(2)]
        cached = 0 if case % 2 else rng.randrange(65536)
        multiplier = rng.randrange(65536)
        original.put(voice + 0x2f, 'B', pitch)
        original.put(voice + 0x3b, 'B', 0)
        original.put(voice + 0x4c, 'I', CAR if mapped else 0)
        original.put(CAR + pitch, 'b', mapped_pitch)
        original.put(voice + 0x54, 'I', CAR + 0x1000 if enabled else 0)
        original.put(CAR + 0x1000, 'b', modulation)
        original.put(voice + 0x58, 'hhhHHH', modulation_depth, depth, base, cached, multiplier, 0)
        original.call(0x567cfc, floating=False, registers={UC_X86_REG_EAX: voice_index})
        expected = (original.get(voice + 0x5e, 'H'), original.get(voice + 0x62, 'H'))
        output = (c.c_ushort * 2)()
        native.playbackRate(cached, base, depth, mapped_pitch if mapped else pitch,
                            modulation_depth, modulation, enabled, multiplier, output)
        if tuple(output) != expected:
            failures.append(dict(case=case, expected=expected, actual=list(output)))
    report = dict(executable_sha256=original.sha256, cents_cases=65536, voice_cases=10000,
                  failed=len(failures), failures=failures[:20])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
