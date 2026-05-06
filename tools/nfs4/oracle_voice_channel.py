"""Exercise persistent original sound channels with successful and failed starts.

Only middleware calls are replaced. State, control ordering, release gating and
voice accounting execute in the original game. Start's internal accounting is
excluded on both sides, because that wrapper is a separate validation boundary.
"""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
from oracle_handling import Oracle, SUPPORTED_SHA256
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_EIP, UC_X86_REG_ESP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.voiceChannel.argtypes = [c.POINTER(c.c_int)] * 3
    native.voiceChannel.restype = c.c_int
    events = []
    start_result = -1
    controls = {0x54b010: 1, 0x54ae20: 2, 0x54adf0: 3, 0x54b19c: 4, 0x54b1d0: 5}

    def hook(cpu, address, size, user):
        reg = lambda r: c.c_int(cpu.reg_read(r)).value
        stack = cpu.reg_read(UC_X86_REG_ESP)
        if address == 0x42e1f0:
            events.append([0, reg(UC_X86_REG_EAX) - 1000, reg(UC_X86_REG_EDX),
                           original.get(stack + 4, 'i'), reg(UC_X86_REG_ECX), reg(UC_X86_REG_EBX)])
            cpu.reg_write(UC_X86_REG_EAX, start_result & 0xffffffff)
        else:
            kind = controls[address]
            if kind == 2:
                assert reg(UC_X86_REG_EDX) == 5 and reg(UC_X86_REG_EBX) == -1
            events.append([kind, reg(UC_X86_REG_EAX), reg(UC_X86_REG_EDX) if kind >= 3 else 0, 0, 0, 0])
        cpu.reg_write(UC_X86_REG_EIP, original.get(stack, 'I'))
        cpu.reg_write(UC_X86_REG_ESP, stack + (8 if address == 0x42e1f0 else 4))

    for address in (0x42e1f0, *controls):
        original.cpu.hook_add(UC_HOOK_CODE, hook, begin=address, end=address)
    for bank in range(23):
        original.put(0x5cf098 + bank * 12, 'i', 1000 + bank)
    states = [(c.c_int * 2)(-1, -1) for _ in range(39)]
    for channel in range(39):
        original.put(0x5cf1f4 + channel * 8, '2i', -1, -1)
    rng = random.Random(0x42cdf0)
    failures = []
    coverage = dict(starts=0, failed_starts=0, updates=0, releases=0, replacements=0)
    for case in range(30000):
        # Consecutive operations on one channel expose remembered errors and
        # repeated-selector behavior, rather than resetting state each call.
        channel = (case // 12) % 39
        state = states[channel]
        previous = list(state)
        selector = state[1] if case % 3 else rng.choice([0, 1, 2, 4, 10, 11, 12, 74, 127])
        if selector < 0:
            selector = 4
        start_result = rng.choice([-1, -8, -9, -10, 0, 123, 777])
        values = [channel, selector, rng.randrange(-30, 160), rng.randrange(-30, 160), rng.randrange(65536),
                  int(case % 12 in (7, 11)), int(case % 12 != 7)]
        values += [rng.randrange(128) for _ in range(6)]
        values += [rng.randrange(19), rng.randrange(2), rng.randrange(2), start_result]
        for address, value in zip((0x7c3d00, 0x7c3d04, 0x5cefe0, 0x5cefe4, 0x5cefe8, 0x5cefec, 0x7c4ce4), values[7:14]):
            original.put(address, 'i', value)
        original.put(0x7c4d30, 'B', 0xc0 if values[14] else 0)
        original.put(0x5aec04, 'i', values[15])
        original.put(0x5aebf4, 'i', values[6])
        original.put(0x5cf090, 'i', 100)
        events.clear()
        original.call(0x42cdf0 if values[5] else 0x42ce90, edx=selector, floating=False,
                      registers={UC_X86_REG_EAX: channel, UC_X86_REG_EBX: values[2] & 0xffffffff,
                                 UC_X86_REG_ECX: values[3] & 0xffffffff}, stack_arguments=struct.pack('<i', values[4]))
        output = (c.c_int * 25)()
        adjustment = native.voiceChannel(state, (c.c_int * 17)(*values), output)
        actual_events = [list(output)[1 + i * 6:7 + i * 6] for i in range(output[0])]
        expected_state = [original.get(0x5cf1f4 + channel * 8 + i * 4, 'i') for i in range(2)]
        expected_adjustment = original.get(0x5cf090, 'i') - 100
        for event in events:
            if event[0] == 0:
                coverage['starts'] += 1
                coverage['failed_starts'] += int(start_result < 0)
            elif event[0] == 1: coverage['replacements'] += 1
            elif event[0] == 2: coverage['releases'] += 1
            elif event[0] == 3: coverage['updates'] += 1
        if actual_events != events or list(state) != expected_state or adjustment != expected_adjustment:
            failures.append(dict(case=case, previous=previous, input=values, actual=list(state), expected=expected_state,
                                 events=actual_events, expected_events=list(events), adjustment=adjustment,
                                 expected_adjustment=expected_adjustment))
            if len(failures) >= 10:
                break
    report = dict(executable_sha256=original.sha256, cases=case + 1, coverage=coverage,
                  failed=len(failures), failures=failures)
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
