"""Exhaustively compare the NFS3 engine crossfade slice with native C++."""
import argparse
import ctypes
import json
import random
from pathlib import Path
from oracle import Oracle, CAR, STACK, PERFORMANCE, ARGUMENT
from unicorn.x86_const import UC_X86_REG_ESI, UC_X86_REG_EBP, UC_X86_REG_EBX, UC_X86_REG_EIP, UC_X86_REG_ECX


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, {'07e987193ebeb4b30ac3912f90d8b98f2a34b37632dbad232ecfcea12fdb7c0a'})
    native = ctypes.CDLL(str(args.bridge.resolve()))
    native.nfs3EngineBlend.argtypes = [ctypes.c_uint, ctypes.c_uint]
    native.nfs3EngineBlend.restype = ctypes.c_uint
    failures = []
    cases = 0
    for previous in range(256):
        for control in range(256):
            original.cpu.context_restore(original.initial_registers)
            original.put(CAR + 0x1f0, 'I', 0)
            original.put(CAR + 0x508, 'B', control)
            original.put(0x571078, 'i', previous)
            original.cpu.reg_write(UC_X86_REG_ESI, CAR)
            original.cpu.reg_write(UC_X86_REG_EBP, STACK)
            original.cpu.emu_start(0x41772a, 0x41779d, count=100)
            if original.cpu.reg_read(UC_X86_REG_EIP) != 0x41779d:
                raise RuntimeError('Slice did not reach its expected endpoint')
            expected = (original.get(0x571078, 'I') |
                        (original.get(STACK - 0x1c, 'I') << 8) |
                        ((original.cpu.reg_read(UC_X86_REG_EBX) & 255) << 16))
            actual = native.nfs3EngineBlend(previous, control)
            cases += 1
            if actual != expected:
                failures.append(dict(previous=previous, input=control, expected=expected, actual=actual))
                break
        if failures:
            break
    native.nfs3EngineRpm.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_uint]
    native.nfs3EngineRpm.restype = ctypes.c_int
    native.nfs3EnginePitch.argtypes = [ctypes.c_int, ctypes.c_int]
    native.nfs3EnginePitch.restype = ctypes.c_int
    rng = random.Random(0x411965)
    pitch_cases = 0
    for case in range(12000):
        rpm = rng.randrange(0, 40001)
        redline = rng.randrange(1000, 16001)
        input_type = rng.choice([0, 1, 2, 3, -1])
        airborne = rng.choice([0, 1, 5, 6, 100, 65535])
        original.put(CAR + 0x220, 'I', ARGUMENT)
        original.put(ARGUMENT + 0x1c, 'i', input_type)
        original.put(CAR + 0x528, 'I', PERFORMANCE)
        original.put(PERFORMANCE + 0x1c4, 'i', redline)
        original.put(CAR + 0x590, 'i', rpm)
        original.put(CAR + 0x164, 'H', airborne)
        original.cpu.reg_write(UC_X86_REG_ESI, CAR)
        original.cpu.emu_start(0x411965, 0x4119bf, count=100)
        expected = ctypes.c_int(original.cpu.reg_read(UC_X86_REG_EBX)).value
        actual = native.nfs3EngineRpm(rpm, redline, input_type, airborne)
        if actual != expected:
            failures.append(dict(stage='rpm', case=case, expected=expected, actual=actual))
            break
        multiplier = rng.choice([0, 32768, 65536, 131072, -65536, rng.randrange(-200000, 200000)])
        original.put(STACK - 0x30, 'i', actual)
        original.cpu.reg_write(UC_X86_REG_EBP, STACK)
        original.cpu.reg_write(UC_X86_REG_ECX, multiplier & 0xffffffff)
        original.cpu.emu_start(0x417488, 0x4174b5, count=100)
        expected_pitch = original.get(STACK - 8, 'i')
        actual_pitch = native.nfs3EnginePitch(actual, multiplier)
        if actual_pitch != expected_pitch:
            failures.append(dict(stage='pitch', case=case, expected=expected_pitch, actual=actual_pitch))
            break
        pitch_cases += 1
    report = dict(executable_sha256=original.sha256, cases=cases, pitch_cases=pitch_cases, failures=failures, stubs=[],
                  scope='Engine blend 0041772a..0041779d; RPM 00411965..004119bf; pitch 00417488..004174b5. Excludes spatial multiplier producer and playback')
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
