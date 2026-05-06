"""Execute original voice initialization and RNG around a controlled allocator."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
from oracle_handling import Oracle, SUPPORTED_SHA256, CAR, PERFORMANCE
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
    native.voiceInitialization.argtypes = [c.POINTER(c.c_int), c.POINTER(c.c_int), c.POINTER(c.c_uint), c.POINTER(c.c_int)]
    native.voiceInitialization.restype = None
    allocation_success = True

    def hook(cpu, address, size, user):
        cleanup = 4
        if address == 0x564b1c:
            original.put(cpu.reg_read(UC_X86_REG_ECX), 'i', 77)
            cpu.reg_write(UC_X86_REG_EAX, 0 if allocation_success else 0xfffffff7)
        elif address == 0x579560:
            cpu.reg_write(UC_X86_REG_EAX, 0)
            cleanup = 28
        stack = cpu.reg_read(UC_X86_REG_ESP)
        cpu.reg_write(UC_X86_REG_EIP, original.get(stack, 'I'))
        cpu.reg_write(UC_X86_REG_ESP, stack + cleanup)

    # The original relocation, initialization arithmetic and all RNG calls run.
    # Rate/volume refresh and final device start are separate validated boundaries.
    for address in (0x564b1c, 0x567cfc, 0x566670, 0x579560):
        original.cpu.hook_add(UC_HOOK_CODE, hook, begin=address, end=address)
    rng = random.Random(0x563dc8)
    failures = []
    for case in range(12000):
        p = [0] * 38
        p[0], p[5], p[8], p[9], p[11], p[27], p[28] = 1, -1, -1, 1, 1, 15, 127
        p[7], p[16], p[10] = rng.randrange(-200, 200), rng.randrange(-65536, 65537), rng.randrange(-1000, 1001)
        p[12], p[14] = rng.randrange(-200, 300), rng.randrange(-200, 300)
        for key in (13, 15, 17): p[key] = rng.choice([0, -1, 1, 127, 1200, 65536, 100000])
        p[30], p[33] = rng.randrange(1, 257), rng.randrange(1, 257)
        for key in (31, 35, 36): p[key] = rng.randrange(2)
        p[37] = rng.choice([0, 1, 2, -1, 127, 255])
        p[25] = CAR + 0x3000
        original.put(p[25], '2i', 100, 127)
        original.put(PERFORMANCE, '38i', *p)
        original.cpu.mem_write(CAR + 0x2000, bytes(152))
        original.cpu.mem_write(CAR, bytes(20))
        inputs = [rng.randrange(-128, 128), rng.randrange(-128, 128), rng.randrange(-128, 128),
                  rng.randrange(-65536, 65537), int(case % 5 != 0)]
        original.put(CAR + 7, 'B', inputs[2] & 255)
        original.put(CAR + 8, '4B', 100, 64, 127, 1)
        original.put(CAR + 12, 'H', 4096)
        original.cpu.mem_write(0x9ef3b8, bytes(100))
        original.put(0x9f033c, 'i', 127)
        words = [rng.getrandbits(32) for _ in range(6)]
        original.put(0x5c3a68, '6I', *words)
        allocation_success = bool(inputs[4])
        original.call(0x563dc8, edx=0, floating=False,
                      registers={UC_X86_REG_EAX: 0, UC_X86_REG_EBX: CAR, UC_X86_REG_ECX: PERFORMANCE},
                      stack_arguments=struct.pack('<I3i', CAR + 0x2000, inputs[0], inputs[1], inputs[3]))
        expected = [original.get(0x9ef3b8 + offset, fmt) for offset, fmt in
                    ((0x2e, 'B'), (0xf, 'b'), (0x5c, 'h'), (0x2c, 'b'), (0x5a, 'h'), (0x3a, 'B'), (0x3b, 'B'))]
        expected_random = [original.get(0x5c3a68 + i * 4, 'I') for i in range(6)]
        state, actual = (c.c_uint * 6)(*words), (c.c_int * 7)()
        native.voiceInitialization((c.c_int * 38)(*p), (c.c_int * 5)(*inputs), state, actual)
        if list(state) != expected_random or (allocation_success and list(actual) != expected):
            failures.append(dict(case=case, properties=p, inputs=inputs, actual=list(actual), expected=expected,
                                 random=list(state), expected_random=expected_random))
            if len(failures) >= 3: break
    report = dict(executable_sha256=original.sha256, cases=case + 1, failed=len(failures), failures=failures)
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
