"""Execute original variant parsing, range filtering, grouping and rollback."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
from oracle_handling import Oracle, SUPPORTED_SHA256, CAR, PERFORMANCE
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EIP, UC_X86_REG_ESP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.bankVariants.argtypes = [c.POINTER(c.c_int)] + [c.c_int] * 4 + [c.POINTER(c.c_int)] * 3
    native.bankVariants.restype = c.c_int
    events = []
    fail_variant = -1

    def hook(cpu, address, size, user):
        cleanup = 4
        if address == 0x563dc8:
            index = original.get(cpu.reg_read(UC_X86_REG_ECX), 'i')
            events.append(index)
            result = -9 if index == fail_variant else 32 + index
            if result >= 0:
                original.put(0x9ef3b8 + index * 100, 'i', result)
                original.put(0x9ef3b8 + index * 100 + 12, 'B', 1)
            cpu.reg_write(UC_X86_REG_EAX, result & 0xffffffff)
            cleanup = 20  # return plus four Watcom stack arguments
        elif address == 0x54b010:
            events.append(-c.c_int(cpu.reg_read(UC_X86_REG_EAX)).value)
        stack = cpu.reg_read(UC_X86_REG_ESP)
        cpu.reg_write(UC_X86_REG_EIP, original.get(stack, 'I'))
        cpu.reg_write(UC_X86_REG_ESP, stack + cleanup)

    for address in (0x563dc8, 0x54b010, 0x54b904, 0x54b91c):
        original.cpu.hook_add(UC_HOOK_CODE, hook, begin=address, end=address)
    rng = random.Random(0x564154)
    failures = []
    coverage = dict(empty=0, filtered=0, layered=0, single=0, rollback=0)
    for case in range(6000):
        count = rng.randrange(17)
        ranges, encoded = [], bytearray(b'PT\0\0')
        for i in range(count):
            values = [rng.choice([-128, -1, 0, 60, 127, 128, 255]) for _ in range(4)]
            if case % 3 == 0: values = [0, 127, 0, 127]
            omitted = {key for key in range(1, 5) if rng.randrange(3) == 0}
            for key in omitted: values[key - 1] = 127 if key in (2, 4) else 0
            ranges += values
            for key, value in enumerate([i] + values):
                if key in omitted: continue
                encoded += bytes([key, 4]) + struct.pack('>i', value)
            encoded += bytes([0xfe if i + 1 < count else 0xff])
        original.cpu.mem_write(CAR, bytes(20))
        note, velocity = rng.randrange(256), rng.randrange(256)
        if case % 3 == 0: note, velocity = 60, 127
        original.put(CAR + 5, 'B', note)
        original.put(CAR + 6, 'B', velocity)
        original.cpu.mem_write(PERFORMANCE, bytes(encoded))
        for i in range(32):
            original.cpu.mem_write(0x9ef3b8 + i * 100, bytes(100))
            original.put(0x9ef3b8 + i * 100, 'i', -1)
        previous = rng.choice([0, 254, 255, rng.randrange(256)])
        original.put(0x5c6204, 'B', previous)
        fail_variant = rng.randrange(-1, count + 1)
        events.clear()
        original.call(0x564154, edx=CAR, floating=False, registers={UC_X86_REG_EAX: PERFORMANCE if count else 0})
        expected_result = c.c_int(original.cpu.reg_read(UC_X86_REG_EAX)).value
        expected_group = original.get(0x5c6204, 'B')
        expected = [original.get(0x9ef3b8 + i * 100 + offset, fmt)
                    for i in range(32) for offset, fmt in ((0, 'i'), (12, 'B'), (55, 'B'), (54, 'B'))]
        actual, actual_events, group = (c.c_int * 128)(), (c.c_int * 65)(), c.c_int(previous)
        result = native.bankVariants((c.c_int * len(ranges))(*ranges), count, note, velocity, fail_variant,
                                     c.byref(group), actual, actual_events)
        starts = sum(event >= 0 for event in events)
        category = 'empty' if not count else 'rollback' if any(event < 0 for event in events) else (
            'filtered' if not starts else 'layered' if starts > 1 else 'single')
        coverage[category] += 1
        if (result != expected_result or group.value != expected_group or list(actual) != expected or
                list(actual_events)[1:1 + actual_events[0]] != events):
            failures.append(dict(case=case, count=count, ranges=ranges, note=note, velocity=velocity, fail_variant=fail_variant,
                                 result=result, expected_result=expected_result, group=group.value, expected_group=expected_group,
                                 actual=list(actual), expected=expected, events=list(actual_events)[1:1 + actual_events[0]],
                                 expected_events=list(events)))
            if len(failures) >= 3: break
    report = dict(executable_sha256=original.sha256, cases=case + 1, coverage=coverage, failed=len(failures), failures=failures)
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
