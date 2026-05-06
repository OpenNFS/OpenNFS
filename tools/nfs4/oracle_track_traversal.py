"""Compare the original 300-entry track sound traversal and loop-stop requests."""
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
    native.trackTraversal.argtypes = [c.POINTER(c.c_short), c.POINTER(c.c_uint), c.POINTER(c.c_int),
                                     c.c_uint, c.c_int, c.c_int, c.POINTER(c.c_int)]
    native.trackTraversal.restype = c.c_int
    visited, stopped, returns = [], [], []

    def boundary(cpu, address, size, user):
        if address == 0x437d00:
            block = (cpu.reg_read(UC_X86_REG_EDX) - CAR - 0x3000) // 32
            visited.extend([block, cpu.reg_read(UC_X86_REG_EBX)])
            cpu.reg_write(UC_X86_REG_EAX, returns[block])
        elif address == 0x42cdf0:
            stopped.append(cpu.reg_read(UC_X86_REG_EAX))
        stack = cpu.reg_read(UC_X86_REG_ESP)
        cpu.reg_write(UC_X86_REG_EIP, original.get(stack, 'I'))
        cpu.reg_write(UC_X86_REG_ESP, stack + 4)

    for address in (0x4338f0, 0x437d00, 0x42cdf0):
        original.cpu.hook_add(UC_HOOK_CODE, boundary, begin=address, end=address)
    original.put(0x655b94, 'I', CAR + 0x2000)
    original.put(CAR + 0x2010, 'i', 0)
    rng = random.Random(0x435180)
    failures = []
    for case in range(5000):
        neighbours = [rng.randrange(16) if rng.randrange(4) == 0 else -1 for _ in range(300)]
        counts = [rng.randrange(4) for _ in range(16)]
        returns[:] = [rng.randrange(2) if case % 3 else 0 for _ in range(16)]
        skip, player = case % 7 == 0, case % 2
        if case % 11 == 0:
            neighbours = [-1] * 299 + [0]  # Valid source after a long sequence of holes.
        if case % 13 == 0:
            counts = [0] * 16
        original.put(CAR, '2i', skip, player)
        for i, block in enumerate(neighbours):
            original.put(0x5e0668 + i * 4, '2h', block, rng.randrange(-32768, 32768))
        for i, count in enumerate(counts):
            original.put(0x5e0b6c + i * 0x5e8, '2I', count, CAR + 0x3000 + i * 32)
        visited.clear()
        stopped.clear()
        original.call(0x435180, floating=False, registers={UC_X86_REG_EAX: CAR})
        actual = (c.c_int * 601)()
        stop = native.trackTraversal((c.c_short * 300)(*neighbours), (c.c_uint * 16)(*counts),
                                     (c.c_int * 16)(*returns), 16, skip, player, actual)
        if visited != list(actual)[1:1 + actual[0] * 2] or stopped != ([] if stop < 0 else [stop]):
            failures.append(dict(case=case, expected=visited[:], actual=list(actual)[:1 + actual[0] * 2], stopped=stopped[:], stop=stop))
    report = dict(executable_sha256=original.sha256, cases=5000, failed=len(failures), failures=failures[:5])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
