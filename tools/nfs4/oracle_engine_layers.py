"""Compare the original engine-layer control slice, before audio middleware calls.

The only stub is camera-mode query 0043ded0, whose result is injected explicitly.
This does not validate voice lifecycle, pitch-to-rate conversion or mixing.
"""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
from oracle_handling import Oracle, SUPPORTED_SHA256, CAR
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBP, UC_X86_REG_EIP, UC_X86_REG_ESP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.engineLayer.argtypes = [c.c_int] * 8 + [c.POINTER(c.c_int)]
    native.engineLayer.restype = None
    native.engineVolumeStep.argtypes = [c.c_int, c.c_int]
    native.engineVolumeStep.restype = c.c_int
    cpu = original.cpu
    frame = CAR + 0xf000
    table = CAR + 0x1000
    volume_curve = CAR + 0x2000
    pitch_curve = CAR + 0x2200
    original.put(0x5cf390, 'I', CAR)
    original.put(0x5cf398, '2I', table, table)
    mode = 0

    def camera_mode(uc, address, size, user):
        uc.reg_write(UC_X86_REG_EAX, mode)
        stack = uc.reg_read(UC_X86_REG_ESP)
        uc.reg_write(UC_X86_REG_EIP, original.get(stack, 'I'))
        uc.reg_write(UC_X86_REG_ESP, stack + 4)

    def zero_volume(uc, address, size, user):
        uc.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, camera_mode, begin=0x43ded0, end=0x43ded0)
    cpu.hook_add(UC_HOOK_CODE, zero_volume, begin=0x42f9a2, end=0x42f9a2)
    rng = random.Random(0x42f350)
    failures = []
    running_cases = 0
    for case in range(10000):
        layer = rng.randrange(8)
        index = rng.randrange(512)
        slot = rng.choice([0, 40, 63, 64, 96, 127])
        curve_volume = rng.randrange(128)
        pitch = rng.randrange(256)
        master, blend, balance = [rng.randrange(128) for _ in range(3)]
        second = rng.randrange(2)
        mode = rng.randrange(4)
        original.put(CAR + 4, 'ii', master, blend)
        original.put(CAR + 0x12, 'B', balance)
        original.put(CAR + 0x18, 'h', index)
        original.put(table + 0x20 + layer, 'B', slot)
        original.put(table + 0x128 + layer * 4, 'I', volume_curve)
        original.put(table + 0x148 + layer * 4, 'I', pitch_curve)
        original.put(volume_curve + index, 'b', curve_volume)
        original.put(pitch_curve + index, 'B', pitch)
        original.put(frame - 0x1c, 'i', 0)
        original.put(frame - 0x20, 'i', second)
        original.put(frame - 0x10, 'i', layer)
        cpu.context_restore(original.initial_registers)
        cpu.reg_write(UC_X86_REG_EBP, frame)
        cpu.reg_write(UC_X86_REG_ESP, frame - 0x100)
        cpu.emu_start(0x42f3f5, 0x42f55c, count=1000)
        end = cpu.reg_read(UC_X86_REG_EIP)
        if end not in (0x42f55c, 0x42f9a2):
            raise RuntimeError(f'Engine control slice did not finish: {end:#x}')
        running = int(end == 0x42f55c)
        expected = (running, original.get(frame - 0x14, 'i') if running else 0, original.get(frame - 4, 'B'))
        output = (c.c_int * 3)()
        native.engineLayer(slot, curve_volume, pitch, master, blend, balance, second, mode in (1, 2), output)
        running_cases += running
        if tuple(output) != expected:
            failures.append(dict(case=case, actual=list(output), expected=expected))
    cpu.hook_add(UC_HOOK_CODE, zero_volume, begin=0x42f80d, end=0x42f80d)
    original.put(frame - 0x24, 'i', 0)
    for current in range(128):
        for target in range(128):
            original.put(CAR + 0x1c, 'B', current)
            original.put(frame - 0x14, 'i', target)
            cpu.context_restore(original.initial_registers)
            cpu.reg_write(UC_X86_REG_EBP, frame)
            cpu.emu_start(0x42f6d5, 0x42f7cf, count=1000)
            end = cpu.reg_read(UC_X86_REG_EIP)
            if end not in (0x42f7cf, 0x42f80d):
                raise RuntimeError(f'Engine volume slice did not finish: {end:#x}')
            expected = original.get(CAR + 0x1c, 'B')
            actual = native.engineVolumeStep(current, target)
            if actual != expected:
                failures.append(dict(current=current, target=target, actual=actual, expected=expected))
    report = dict(executable_sha256=original.sha256, layer_cases=10000, volume_step_cases=128*128, running=running_cases,
                  failed=len(failures), failures=failures[:20])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
