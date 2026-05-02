"""Compare nearby-car selection with original geometry and stubbed voice cleanup."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EIP, UC_X86_REG_ESP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.nearbyCars.argtypes = [c.POINTER(c.c_int), c.c_int, c.c_uint, c.c_int, c.c_uint, c.POINTER(c.c_int)]
    native.nearbyCars.restype = None
    stopped = []

    def cleanup(cpu, address, size, user):
        if address == 0x42ed40:
            stopped.append(cpu.reg_read(UC_X86_REG_EAX))
        else:
            cpu.reg_write(UC_X86_REG_EAX, 1)
        stack = cpu.reg_read(UC_X86_REG_ESP)
        cpu.reg_write(UC_X86_REG_EIP, original.get(stack, 'I'))
        cpu.reg_write(UC_X86_REG_ESP, stack + 4)

    for address in (0x42e8a0, 0x42ed40):
        original.cpu.hook_add(UC_HOOK_CODE, cleanup, begin=address, end=address)
    original.put(0x5cef24, '3f', 0, 0, 0)
    rng = random.Random(0x429650)
    failures = []
    for case in range(10000):
        count = rng.randrange(21)
        capacity = [0, 1, 2, 3, 4][case % 5]
        listener = case % 2
        mode = rng.choice([-1, 0, 1, 2, 3])
        followed = CAR + rng.randrange(max(count, 1)) * 0xa00
        original.put(0x661a60, 'i', count)
        original.put(0x7c4bec, 'i', mode)
        original.put(0x5cee58 + listener * 0xc4, 'I', followed)
        data = []
        for i in range(count):
            identity = CAR + i * 0xa00
            distance = rng.choice([0, 1, 20, 20, 74, 75, 76, rng.randrange(120)])
            flags = rng.randrange(256)
            excluded = rng.randrange(256)
            active = rng.randrange(4)
            original.put(0x661a88 + i * 4, 'I', identity)
            original.put(identity + 4, 'B', active)
            # Alternate axes/signs; execute the original distance helper, not a stub.
            position = [0., 0., 0.]
            position[i % 3] = distance * (-1 if i % 2 else 1)
            original.put(identity + 8, '3f', *position)
            original.put(identity + 0x1f8, 'B', flags)
            original.put(identity + 0x5a8, 'B', excluded)
            data.extend([identity, distance, bool(flags & 4), bool(excluded & 1), bool(active)])
        stopped.clear()
        original.call(0x429650, edx=capacity, floating=False, registers={UC_X86_REG_EAX: listener})
        actual = (c.c_int * 13)()
        native.nearbyCars((c.c_int * len(data))(*data), count, followed, mode, capacity, actual)
        expected_count = original.get(0x5ced9c + listener * 0xc4, 'i')
        expected = [expected_count]
        for i in range(capacity):
            address = 0x5ceda0 + listener * 0xc4 + i * 20
            identity = original.get(address, 'I')
            expected.extend([identity, original.get(address + 4, 'i') if identity else 0,
                             original.get(address + 8, 'i') if identity else 0])
        if list(actual)[:len(expected)] != expected or stopped != list(range(expected_count, capacity)):
            failures.append(dict(case=case, expected=expected, actual=list(actual), stopped=stopped[:]))
    report = dict(executable_sha256=original.sha256, cases=10000, failed=len(failures), failures=failures[:10])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
