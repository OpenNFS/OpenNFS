"""Compare original nearby-car sound controls, stubbing only voice dispatch."""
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
    native.nearbyVoice.argtypes = [c.c_int] * 6 + [c.POINTER(c.c_int)]
    native.nearbyVoice.restype = None
    dispatched = []
    def dispatch(cpu, address, size, user):
        if address == 0x42ce90:
            dispatched[:] = [c.c_int(cpu.reg_read(UC_X86_REG_ECX)).value, c.c_int(cpu.reg_read(UC_X86_REG_EBX)).value]
        else:
            dispatched[:] = [0, None]
        stack = cpu.reg_read(UC_X86_REG_ESP)
        cpu.reg_write(UC_X86_REG_EIP, original.get(stack, 'I'))
        cpu.reg_write(UC_X86_REG_ESP, stack + (8 if address == 0x42ce90 else 4))
    for address in (0x42ce90, 0x42cdf0):
        original.cpu.hook_add(UC_HOOK_CODE, dispatch, begin=address, end=address)
    original.put(0x5aebf4, 'i', 1)
    original.put(0x5cf1f4, 'i', 1)
    rng = random.Random(0x42dbc0)
    failures = []
    for case in range(20000):
        sound_type = rng.choice([0, 1, 74])
        distance = rng.choice([0, 350, 351, 352, 624, 625, 626, 5624, 5625, 9999, 10000, rng.randrange(16000)])
        pitch = rng.randrange(-128, 256)
        doppler = rng.randrange(-200000, 200001)
        speed = rng.choice([-2147483648, 0, rng.randrange(-5000000, 5000001)])
        alternate = case % 2
        original.put(0x7c4be4, 'i', alternate)
        dispatched.clear()
        original.call(0x42dbc0, edx=sound_type, floating=False,
                      registers={UC_X86_REG_EAX: 0, UC_X86_REG_EBX: pitch & 0xffffffff, UC_X86_REG_ECX: doppler & 0xffffffff},
                      stack_arguments=struct.pack('<iii', distance, 0, speed))
        actual = (c.c_int * 3)()
        native.nearbyVoice(sound_type, distance, pitch, doppler, speed, alternate, actual)
        expected_blend = original.get(0x5cefd8, 'i')
        if not dispatched or actual[0] != dispatched[0] or (dispatched[1] is not None and actual[1] != dispatched[1]) or actual[2] != expected_blend:
            failures.append(dict(case=case, actual=list(actual), dispatched=dispatched[:], speed_blend=expected_blend))
    report = dict(executable_sha256=original.sha256, cases=20000, failed=len(failures), failures=failures[:10])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
