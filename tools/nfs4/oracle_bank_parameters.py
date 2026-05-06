"""Compare original variant parameter resets, inheritance and parse-time RNG."""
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
    native.bankParameters.argtypes = [c.POINTER(c.c_int), c.c_int, c.c_int, c.POINTER(c.c_uint), c.POINTER(c.c_int)]
    native.bankParameters.restype = None
    captured = []

    def hook(cpu, address, size, user):
        stack = cpu.reg_read(UC_X86_REG_ESP)
        cleanup = 4
        if address == 0x563dc8:
            p = cpu.reg_read(UC_X86_REG_ECX)
            values = [original.get(p + i * 4, 'i') for i in range(38)]
            # These four words are not initialized by the original initializer
            # and are not used by the recovered playback controls.
            for key in (20, 22, 24, 26): values[key] = 0
            if values[25] == 0x5c61fc: values[25] = 0  # host default-envelope sentinel
            values.append(original.get(stack + 16, 'i'))
            index = len(captured)
            captured.append(values)
            original.put(0x9ef3b8 + index * 100, 'i', 32 + index)
            original.put(0x9ef3b8 + index * 100 + 12, 'B', 1)
            cpu.reg_write(UC_X86_REG_EAX, 32 + index)
            cleanup = 20
        cpu.reg_write(UC_X86_REG_EIP, original.get(stack, 'I'))
        cpu.reg_write(UC_X86_REG_ESP, stack + cleanup)

    for address in (0x563dc8, 0x54b904, 0x54b91c):
        original.cpu.hook_add(UC_HOOK_CODE, hook, begin=address, end=address)
    rng = random.Random(0x563c28)
    failures = []
    variants_checked = 0
    for case in range(4000):
        count = rng.randrange(1, 17)
        events, encoded = [], bytearray(b'PT\0\0')
        for variant in range(count):
            # Leave range filters at their defaults so every parameter snapshot
            # reaches the controlled allocator. Include repeated detune writes.
            for _ in range(rng.randrange(18)):
                key = rng.choice([0, 5, 6, 7, 8, 9, 10, 12, 13, 14, 15, 16, 17, 19, 27, 28, 30, 31, 33, 35, 36, 36, 37])
                value = rng.choice([0, -1, 1, 127, 65536, rng.randrange(-100000, 100001)])
                events += [variant, key, value]
                encoded += bytes([key, 4]) + struct.pack('>i', value)
            encoded += bytes([0xfe if variant + 1 < count else 0xff])
        original.cpu.mem_write(PERFORMANCE, bytes(encoded))
        original.cpu.mem_write(CAR, bytes(20))
        original.put(CAR + 5, '2B', 60, 127)
        original.cpu.mem_write(0x9ef3b8, bytes(3200))
        original.put(0x5c6204, 'B', 0)
        words = [rng.getrandbits(32) for _ in range(6)]
        original.put(0x5c3a68, '6I', *words)
        captured.clear()
        original.call(0x564154, edx=CAR, floating=False, registers={UC_X86_REG_EAX: PERFORMANCE})
        state, output = (c.c_uint * 6)(*words), (c.c_int * (count * 39))()
        native.bankParameters((c.c_int * len(events))(*events), len(events) // 3, count, state, output)
        expected = [value for variant in captured for value in variant]
        expected_random = [original.get(0x5c3a68 + i * 4, 'I') for i in range(6)]
        variants_checked += len(captured)
        if list(output) != expected or list(state) != expected_random:
            failures.append(dict(case=case, events=events, actual=list(output), expected=expected,
                                 random=list(state), expected_random=expected_random))
            if len(failures) >= 2: break
    report = dict(executable_sha256=original.sha256, cases=case + 1, variants=variants_checked, failed=len(failures), failures=failures)
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
