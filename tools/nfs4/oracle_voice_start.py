"""Compare the original bank-start wrapper, stubbing only final allocation."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
from oracle_handling import Oracle, SUPPORTED_SHA256
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EIP, UC_X86_REG_ESP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.voiceStart.argtypes = [c.POINTER(c.c_int)] * 2
    native.voiceStart.restype = None
    requests = []
    allocation_result = -8

    def hook(cpu, address, size, user):
        pointer = cpu.reg_read(UC_X86_REG_EAX)
        # Offsets 14/15 are not initialized by the game's default initializer;
        # compare only fields the wrapper supplies to our backend interface.
        requests.append([original.get(pointer + offset, fmt) for offset, fmt in
                         ((0, 'i'), (4, 'b'), (5, 'B'), (8, 'B'), (9, 'B'), (12, 'H'), (16, 'H'))])
        defaults = [(6, 'B', 127), (7, 'B', 64), (10, 'B', 127), (11, 'B', 1), (18, 'H', 0)]
        assert all(original.get(pointer + offset, fmt) == value for offset, fmt, value in defaults)
        stack = cpu.reg_read(UC_X86_REG_ESP)
        cpu.reg_write(UC_X86_REG_EAX, allocation_result & 0xffffffff)
        cpu.reg_write(UC_X86_REG_EIP, original.get(stack, 'I'))
        cpu.reg_write(UC_X86_REG_ESP, stack + 4)

    original.cpu.hook_add(UC_HOOK_CODE, hook, begin=0x54b2d0, end=0x54b2d0)
    rng = random.Random(0x42e1f0)
    failures = []
    coverage = dict(disabled=0, absent_bank=0, allocated=0, track_gain=0)
    for case in range(20000):
        bank = rng.choice([-1, 0, 1, 3, 22, 127, 128, 255, 256, 1003])
        track = bank if case % 2 else 3
        values = [int(case % 7 != 0), bank, track, rng.randrange(-2, 200), rng.randrange(-300, 400),
                  rng.randrange(-300, 400), rng.randrange(-100000, 100000), rng.randrange(128), rng.randrange(128),
                  rng.choice([-1, -8, -9, -10, 0, 123, 777])]
        # Cover signed wrapped multiplication in addition to ordinary mix levels.
        if case % 11 == 0:
            values[7:9] = [rng.randrange(-2147483648, 2147483648) for _ in range(2)]
        allocation_result = values[9]
        original.put(0x5aebf4, 'i', values[0])
        original.put(0x5cf0bc, 'i', track)
        original.put(0x7c3d00, 'i', values[7])
        original.put(0x5cefec, 'i', values[8])
        original.put(0x5cf090, 'i', 100)
        requests.clear()
        original.call(0x42e1f0, edx=values[3], floating=False,
                      registers={UC_X86_REG_EAX: bank & 0xffffffff, UC_X86_REG_EBX: values[6] & 0xffffffff,
                                 UC_X86_REG_ECX: values[5] & 0xffffffff}, stack_arguments=struct.pack('<i', values[4]))
        expected = [c.c_int(original.cpu.reg_read(UC_X86_REG_EAX)).value, original.get(0x5cf090, 'i') - 100, len(requests)]
        if requests:
            expected += requests[0]
            coverage['allocated'] += 1
            coverage['track_gain'] += int(bank == track)
        elif not values[0]: coverage['disabled'] += 1
        else: coverage['absent_bank'] += 1
        actual = (c.c_int * 10)()
        native.voiceStart((c.c_int * 10)(*values), actual)
        if list(actual)[:len(expected)] != expected:
            failures.append(dict(case=case, input=values, actual=list(actual), expected=expected))
            if len(failures) >= 10: break
    report = dict(executable_sha256=original.sha256, cases=case + 1, coverage=coverage,
                  failed=len(failures), failures=failures)
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
