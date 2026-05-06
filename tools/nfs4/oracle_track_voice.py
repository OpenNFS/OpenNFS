"""Compare original track voice routing, suppression and shared RNG consumption."""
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
    native.trackVoice.argtypes = [c.POINTER(c.c_int), c.POINTER(c.c_uint), c.POINTER(c.c_int)]
    native.trackVoice.restype = None
    requests = []

    def dispatch(cpu, address, size, user):
        stack = cpu.reg_read(UC_X86_REG_ESP)
        requests.append([c.c_int(cpu.reg_read(reg)).value for reg in
                         (UC_X86_REG_EAX, UC_X86_REG_EDX, UC_X86_REG_EBX, UC_X86_REG_ECX)] +
                        [original.get(stack + 4, 'i')])
        cpu.reg_write(UC_X86_REG_EIP, original.get(stack, 'I'))
        cpu.reg_write(UC_X86_REG_ESP, stack + 8)

    original.cpu.hook_add(UC_HOOK_CODE, dispatch, begin=0x42ce90, end=0x42ce90)
    rng = random.Random(0x421c10)
    failures = []
    for case in range(20000):
        inputs = [rng.randrange(18, 22), rng.choice([0, 1, 4, 4, 74]), rng.randrange(-128, 256),
                  rng.randrange(-200000, 200001), rng.randrange(-100, 300), rng.randrange(65536),
                  rng.choice([0, 0, 1, 32]), case % 2, case % 7 == 0, rng.choice([0, 3, 10, 10, 18])]
        state = [rng.getrandbits(32) for _ in range(6)]
        original.put(0x5c3a68, '6I', *state)
        original.put(0x5cefdc, 'i', inputs[8])
        original.put(0x7c4bec, 'i', inputs[7])
        original.put(0x7c4ce4, 'i', inputs[9])
        requests.clear()
        original.call(0x421c10, edx=inputs[1], floating=False,
                      registers={UC_X86_REG_EAX: inputs[0], UC_X86_REG_EBX: inputs[2] & 0xffffffff,
                                 UC_X86_REG_ECX: inputs[3] & 0xffffffff},
                      stack_arguments=struct.pack('<iii', inputs[4], inputs[5], inputs[6]))
        actual = (c.c_int * 6)()
        actual_state = (c.c_uint * 6)(*state)
        native.trackVoice((c.c_int * 10)(*inputs), actual_state, actual)
        expected_state = [original.get(0x5c3a68 + i * 4, 'I') for i in range(6)]
        if requests != ([list(actual)[1:]] if actual[0] else []) or list(actual_state) != expected_state:
            failures.append(dict(case=case, inputs=inputs, requests=requests[:], actual=list(actual),
                                 expected_state=expected_state, actual_state=list(actual_state)))
    report = dict(executable_sha256=original.sha256, cases=20000, failed=len(failures), failures=failures[:10])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
