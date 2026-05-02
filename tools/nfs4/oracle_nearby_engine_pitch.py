"""Check the normal-race engine pitch branch through original nearby dispatch."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
from oracle_handling import Oracle, CAR, PERFORMANCE, SUPPORTED_SHA256
from oracle import RETURN
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_EIP, UC_X86_REG_ESP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.nearbyEnginePitch.argtypes = [c.c_int, c.c_int]
    native.nearbyEnginePitch.restype = c.c_int
    observed = []

    def boundary(cpu, address, size, user):
        if address == 0x42dbc0:
            observed.append(c.c_int(cpu.reg_read(UC_X86_REG_EBX)).value)
            cpu.reg_write(UC_X86_REG_EIP, RETURN + 6)
        else:
            cpu.reg_write(UC_X86_REG_EAX, 65536 if address == 0x427520 else 0)
            stack = cpu.reg_read(UC_X86_REG_ESP)
            cpu.reg_write(UC_X86_REG_EIP, original.get(stack, 'I'))
            cpu.reg_write(UC_X86_REG_ESP, stack + 4)

    for address in (0x427520, 0x429350, 0x42dbc0):
        original.cpu.hook_add(UC_HOOK_CODE, boundary, begin=address, end=address)
    selection = CAR + 0x2000
    original.put(selection, '5I', CAR, 10, 100, 0, 0)
    original.put(CAR + 0x474, 'I', PERFORMANCE)
    original.put(CAR + 0x1f8, 'B', 0)
    original.put(0x5ae5e0, 'I', 0)
    original.put(0x7c4bec, 'i', 0)
    original.put(0x853b5c, 'i', 1000)
    original.put(0x853b64, 'i', 0)
    rng = random.Random(0x428d53)
    failures = []
    for case in range(20000):
        rpm = rng.choice([0, 800, 1000, 8000, 16000, rng.randrange(-2147483648, 2147483648)])
        redline = rng.randrange(1000, 16001)
        original.put(CAR + 0x4e0, 'i', rpm)
        original.put(PERFORMANCE + 0x178, 'i', redline)
        observed.clear()
        original.call(0x428c40, edx=selection, floating=False, registers={UC_X86_REG_EAX: 0})
        actual = native.nearbyEnginePitch(rpm, redline)
        if observed != [actual]:
            failures.append(dict(case=case, rpm=rpm, redline=redline, original=observed[:], actual=actual))
    report = dict(executable_sha256=original.sha256, cases=20000, failed=len(failures), failures=failures[:10])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
