"""Compare original handle validation, group stop selection and volume ramps."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
from oracle_handling import Oracle, SUPPORTED_SHA256
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_EIP, UC_X86_REG_ESP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.voiceOwnership.argtypes = [c.POINTER(c.c_int)] + [c.c_int] * 5 + [c.POINTER(c.c_int)]
    native.voiceOwnership.restype = c.c_int
    stopped = []

    def hook(cpu, address, size, user):
        if address == 0x5493c0:
            stopped.append(cpu.reg_read(UC_X86_REG_EAX))
        stack = cpu.reg_read(UC_X86_REG_ESP)
        cpu.reg_write(UC_X86_REG_EIP, original.get(stack, 'I'))
        cpu.reg_write(UC_X86_REG_ESP, stack + 4)

    # Host locks and the final device stop are boundaries; handle resolution
    # and the complete 32-slot traversal execute unmodified in the game.
    for address in (0x54b904, 0x54b91c, 0x5493c0):
        original.cpu.hook_add(UC_HOOK_CODE, hook, begin=address, end=address)
    rng = random.Random(0x54ae20)
    failures = []
    for case in range(12000):
        data = []
        for i in range(32):
            handle = rng.choice([-1, i, 32 + i, 64 + i])
            status, group = rng.randrange(4), rng.choice([0, 1, 2, 255])
            volume = rng.randrange(-65536, 128 * 65536)
            data.extend([handle, status, group, volume, 0x12345678, 0x23456789])
            address = 0x9ef3b8 + i * 100
            original.cpu.mem_write(address, bytes(100))
            original.put(address, 'i', handle)
            original.put(address + 12, 'B', status)
            original.put(address + 55, 'B', group)
            original.put(address + 20, '3i', data[-1], data[-2], volume)
        slot = rng.randrange(32)
        handle = rng.choice([data[slot * 6], slot, 96 + slot, -8, -1])
        enabled = int(case % 17 != 0)
        fade = case % 2
        target = rng.choice([-32768, -1, 0, 1, 64, 127, 32767, 65536])
        ticks = rng.choice([-100, 0, 1, 5, 10, 100, 2147483647])
        original.put(0x9ef370, 'B', enabled)
        stopped.clear()
        original.call(0x54ae20 if fade else 0x54b010, edx=ticks, floating=False,
                      registers={UC_X86_REG_EAX: handle & 0xffffffff, UC_X86_REG_EBX: target & 0xffffffff})
        expected_result = c.c_int(original.cpu.reg_read(UC_X86_REG_EAX)).value
        expected = list(data)
        for i in range(32):
            expected[i * 6 + 4] = original.get(0x9ef3b8 + i * 100 + 24, 'i')
            expected[i * 6 + 5] = original.get(0x9ef3b8 + i * 100 + 20, 'i')
        actual = (c.c_int * len(data))(*data)
        visited = (c.c_int * 33)()
        result = native.voiceOwnership(actual, handle, enabled, fade, target, ticks, visited)
        if result != expected_result or list(actual) != expected or (not fade and list(visited)[1:1 + visited[0]] != stopped):
            failures.append(dict(case=case, handle=handle, enabled=enabled, fade=fade, target=target, ticks=ticks,
                                 result=result, expected_result=expected_result, actual=list(actual), expected=expected,
                                 visited=list(visited)[1:1 + visited[0]], stopped=list(stopped)))
            if len(failures) >= 5: break
    report = dict(executable_sha256=original.sha256, cases=case + 1, failed=len(failures), failures=failures)
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
