"""Compare original slot allocation, generation and replacement rollback.

Stop and post-stop validity checks are controlled backend boundaries; selection,
generation, table mutation and rollback execute in the original routine.
"""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
from oracle_handling import Oracle, SUPPORTED_SHA256, CAR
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
    native.voiceAllocation.argtypes = [c.POINTER(c.c_int), c.c_uint, c.c_int, c.c_int, c.c_int, c.c_uint,
                                       c.POINTER(c.c_uint), c.POINTER(c.c_int), c.c_int, c.POINTER(c.c_int)]
    native.voiceAllocation.restype = c.c_int
    stops = []
    fail_call = 0

    def hook(cpu, address, size, user):
        if address == 0x54b010:
            stops.append(c.c_int(cpu.reg_read(UC_X86_REG_EAX)).value)
        else:
            cpu.reg_write(UC_X86_REG_EAX, int(len(stops) != fail_call))
        stack = cpu.reg_read(UC_X86_REG_ESP)
        cpu.reg_write(UC_X86_REG_EIP, original.get(stack, 'I'))
        cpu.reg_write(UC_X86_REG_ESP, stack + 4)

    for address in (0x54b010, 0x54afb0):
        original.cpu.hook_add(UC_HOOK_CODE, hook, begin=address, end=address)
    rng = random.Random(0x564b1c)
    failures = []
    coverage = dict(success=0, exhausted=0, stop_failure=0, generation_wrap=0)
    layout = [(0, 'i'), (12, 'B'), (55, 'B'), (16, 'i'), (14, 'B'), (60, 'B')] + [(i, 'B') for i in range(4, 8)]
    for case in range(15000):
        data = []
        for i in range(32):
            values = [rng.choice([-1, i, 32 + i]), rng.randrange(3), rng.randrange(4),
                      c.c_int(rng.choice([0, 1, 100, 0xffffffff, rng.getrandbits(32)])).value,
                      rng.choice([0, 1, 100, 101, 102, 103, 127, 255]), rng.randrange(32)]
            values += [rng.randrange(32) for _ in range(4)]
            data += values
            base = 0x9ef3b8 + i * 100
            original.cpu.mem_write(base, bytes(100))
            for (offset, fmt), value in zip(layout, values): original.put(base + offset, fmt, value)
        mask = rng.choice([0, 1, 0xffffffff, rng.getrandbits(32)])
        count, limit = rng.randrange(1, 6), rng.choice([0, 1, 4, 16, 32])
        priority, clock = rng.randrange(256), rng.getrandbits(32)
        generation = rng.choice([0, 32, 0x7fffffe0, 0xffffffe0, rng.getrandbits(26) * 32])
        fail_call = rng.randrange(7)
        original.put(0x5c6218, 'I', generation)
        original.put(0x9ef372, 'B', limit)
        original.put(0x9ef378, 'I', clock)
        original.put(CAR, 'i', 1234567)
        stops.clear()
        original.call(0x564b1c, edx=count, floating=False,
                      registers={UC_X86_REG_EAX: mask, UC_X86_REG_EBX: priority, UC_X86_REG_ECX: CAR})
        expected_result = c.c_int(original.cpu.reg_read(UC_X86_REG_EAX)).value
        expected_generation, expected_handle = original.get(0x5c6218, 'I'), original.get(CAR, 'i')
        expected = [original.get(0x9ef3b8 + i * 100 + offset, fmt) for i in range(32) for offset, fmt in layout]
        actual = (c.c_int * len(data))(*data)
        gen, handle, events = c.c_uint(generation), c.c_int(1234567), (c.c_int * 6)()
        result = native.voiceAllocation(actual, mask, count, limit, priority, clock, c.byref(gen), c.byref(handle), fail_call, events)
        coverage['generation_wrap'] += int(expected_generation == 0)
        if expected_result >= 0: coverage['success'] += 1
        elif stops: coverage['stop_failure'] += 1
        else: coverage['exhausted'] += 1
        if (result != expected_result or gen.value != expected_generation or handle.value != expected_handle or
                list(actual) != expected or list(events)[1:1 + events[0]] != stops):
            failures.append(dict(case=case, input=data, mask=mask, count=count, limit=limit, priority=priority, clock=clock,
                                 generation=generation, fail_call=fail_call, actual=list(actual), expected=expected,
                                 result=result, expected_result=expected_result, handle=handle.value, expected_handle=expected_handle,
                                 new_generation=gen.value, expected_generation=expected_generation,
                                 events=list(events)[1:1 + events[0]], expected_events=list(stops)))
            if len(failures) >= 3: break
    report = dict(executable_sha256=original.sha256, cases=case + 1, coverage=coverage, failed=len(failures), failures=failures)
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
