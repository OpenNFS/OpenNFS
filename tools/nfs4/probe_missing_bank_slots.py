"""Execute original rejection paths for absent, invalid and sparse bank slots.

The bank resolver is the only stub. In-range empty entries execute through
00564154 itself, so this distinguishes sparse-slot errors from allocation errors.
"""
import argparse
import ctypes as c
import json
from pathlib import Path
from oracle_handling import Oracle, SUPPORTED_SHA256, CAR, PERFORMANCE
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EIP, UC_X86_REG_ESP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    resolved = 0

    def resolver(cpu, address, size, user):
        stack = cpu.reg_read(UC_X86_REG_ESP)
        cpu.reg_write(UC_X86_REG_EAX, resolved & 0xffffffff)
        cpu.reg_write(UC_X86_REG_EIP, original.get(stack, 'I'))
        cpu.reg_write(UC_X86_REG_ESP, stack + 4)

    original.cpu.hook_add(UC_HOOK_CODE, resolver, begin=0x563bd0, end=0x563bd0)
    results = []
    for version in (2, 4, 5):
        for count in (0, 1, 10, 127):
            # Loaded banks contain relocated pointers; zero is the sparse-slot
            # representation. No nonempty sample decoder is stubbed here.
            original.cpu.mem_write(PERFORMANCE, bytes(1024))
            original.put(PERFORMANCE + 4, 'B', version)
            original.put(PERFORMANCE + 6, 'H', count)
            original.put(0x9f0038, 'I', PERFORMANCE)
            for resolved in (-1, 0):
                for slot in (-1, 0, count - 1, count, count + 1):
                    original.cpu.mem_write(CAR, bytes(20))
                    original.put(CAR, 'i', slot)
                    original.call(0x54b2ec, floating=False)
                    result = c.c_int(original.cpu.reg_read(UC_X86_REG_EAX)).value
                    results.append(dict(version=version, count=count, resolved=resolved, slot=slot, result=result))
    failures = [case for case in results if case['result'] != -8]
    report = dict(executable_sha256=original.sha256, cases=len(results), failed=len(failures), results=results)
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(dict(cases=len(results), failed=len(failures), failures=failures)))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
