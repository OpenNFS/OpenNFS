"""Compare static track-emitter requests and random timing with 00437d00."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_EDX, UC_X86_REG_EIP, UC_X86_REG_ESP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.trackEmitter.argtypes = [c.c_uint, c.c_int, c.c_int, c.c_int, c.c_uint, c.c_int,
                                   c.c_int, c.c_int, c.POINTER(c.c_int)]
    native.trackEmitter.restype = None
    geometry = [0, 0, 0]
    requests, random_calls = [], []

    def boundary(cpu, address, size, user):
        if address == 0x5474d8:
            random_calls.append(address)  # Execute the actual RNG; don't stub it.
            return
        stack = cpu.reg_read(UC_X86_REG_ESP)
        if address == 0x429420:
            original.put(cpu.reg_read(UC_X86_REG_EBX), '2i', *geometry[1:])
            cpu.reg_write(UC_X86_REG_EAX, geometry[0] & 0xffffffff)
            adjustment = 4
        else:
            requests.append([cpu.reg_read(UC_X86_REG_EAX), cpu.reg_read(UC_X86_REG_EDX),
                             original.get(stack + 4, 'i'), original.get(stack + 8, 'i')])
            adjustment = 16
        cpu.reg_write(UC_X86_REG_EIP, original.get(stack, 'I'))
        cpu.reg_write(UC_X86_REG_ESP, stack + adjustment)

    for address in (0x429420, 0x421c10, 0x5474d8):
        original.cpu.hook_add(UC_HOOK_CODE, boundary, begin=address, end=address)
    source = CAR + 0x1000
    original.put(0x655b94, 'I', CAR + 0x2000)
    original.put(CAR + 0x2000, 'i', 16)
    rng = random.Random(0x437d00)
    failures = []
    for case in range(20000):
        kind = rng.choice([0, 1, 1, 2, 65535])
        sound = (kind << 16) | rng.randrange(65536)
        geometry[:] = [rng.choice([0, 4095, 4096, 65536, 100 * 65536, 2147483647, rng.randrange(100000000)]),
                       rng.randrange(-65536, 65537), rng.choice([-65536, -1, 0, 1, 65536])]
        frame = rng.getrandbits(32)
        phase = rng.randrange(-1, 10)
        selected = case % 2
        mirrored = (case // 2) % 2
        original.put(source + 12, 'I', sound)
        original.put(0x686378, 'I', frame)
        original.put(0x5aef44, 'i', phase)
        original.put(0x7c4cf4, 'i', mirrored)
        requests.clear()
        random_calls.clear()
        original.call(0x437d00, edx=source, floating=False,
                      registers={UC_X86_REG_EAX: CAR, UC_X86_REG_EBX: selected})
        expected_selected = original.cpu.reg_read(UC_X86_REG_EAX)
        actual = (c.c_int * 7)()
        native.trackEmitter(sound, *geometry, frame, phase, selected, mirrored, actual)
        expected_requests = [list(actual)[3:]] if actual[0] else []
        if requests != expected_requests or actual[1] != expected_selected or actual[2] != len(random_calls):
            failures.append(dict(case=case, geometry=geometry[:], actual=list(actual), requests=requests[:],
                                 selected=expected_selected, random_calls=len(random_calls)))
    report = dict(executable_sha256=original.sha256, cases=20000, failed=len(failures), failures=failures[:10])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
