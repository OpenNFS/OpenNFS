"""Compare original bank selection and dispatch requests with stubbed middleware."""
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
    native.voiceDispatch.argtypes = [c.POINTER(c.c_int), c.POINTER(c.c_int)]
    native.voiceDispatch.restype = None
    events = {}
    def hook(cpu, address, size, user):
        reg = lambda r: c.c_int(cpu.reg_read(r)).value
        stack = cpu.reg_read(UC_X86_REG_ESP)
        if address == 0x42e1f0:
            events['start'] = [reg(UC_X86_REG_EAX) - 1000, reg(UC_X86_REG_EDX), original.get(stack + 4, 'i'), reg(UC_X86_REG_ECX), reg(UC_X86_REG_EBX)]
            cpu.reg_write(UC_X86_REG_EAX, 777)
        elif address == 0x54b010: events['stop'] = True
        else: events[address] = reg(UC_X86_REG_EDX)
        cpu.reg_write(UC_X86_REG_EIP, original.get(stack, 'I'))
        cpu.reg_write(UC_X86_REG_ESP, stack + (8 if address == 0x42e1f0 else 4))
    for address in (0x42e1f0, 0x54b010, 0x54adf0, 0x54b19c, 0x54b1d0):
        original.cpu.hook_add(UC_HOOK_CODE, hook, begin=address, end=address)
    for bank in range(23): original.put(0x5cf098 + bank * 12, 'i', 1000 + bank)
    rng = random.Random(0x42ce90)
    failures = []
    for case in range(20000):
        channel = case % 39
        selector = rng.choice([0, 1, 2, 10, 11, 12, 74, 127, 5])
        previous = rng.choice([-1, selector, 1, 74])
        values = [channel, selector, rng.randrange(-30, 160), rng.randrange(-30, 160), rng.randrange(65536), previous,
                  rng.randrange(2)] + [rng.randrange(128) for _ in range(6)] + [rng.choice([0, 3, 4]), rng.randrange(2), rng.randrange(2)]
        for address, value in zip((0x7c3d00, 0x7c3d04, 0x5cefe0, 0x5cefe4, 0x5cefe8, 0x5cefec, 0x7c4ce4), values[7:14]):
            original.put(address, 'i', value)
        original.put(0x7c4d30, 'B', 0xc0 if values[14] else 0)
        original.put(0x5aec04, 'i', values[15])
        original.put(0x5cf1f4 + channel * 8, '2i', 123 if values[6] else -1, previous)
        events.clear()
        original.call(0x42ce90, edx=selector, floating=False,
                      registers={UC_X86_REG_EAX: channel, UC_X86_REG_EBX: values[2] & 0xffffffff, UC_X86_REG_ECX: values[3] & 0xffffffff},
                      stack_arguments=struct.pack('<i', values[4]))
        actual = (c.c_int * 8)()
        native.voiceDispatch((c.c_int * 16)(*values), actual)
        if 'start' in events:
            expected = events['start'] + [1, int(events.get('stop', False)), int(channel in (31, 19, 33))]
            valid = list(actual) == expected
        else:
            expected = [events.get(0x54b19c), events.get(0x54adf0), events.get(0x54b1d0)]
            valid = list(actual)[2:5] == expected and list(actual)[5:] == [0, 0, 0]
        if not valid: failures.append(dict(case=case, input=values, actual=list(actual), expected=expected))
    report = dict(executable_sha256=original.sha256, cases=20000, failed=len(failures), failures=failures[:10])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
