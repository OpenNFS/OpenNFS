"""Compare the original CAN-selection basic block with the native selector.

Executes 00423439..0042349d directly, with no patched instructions or stubbed
calls. This block reads the race context and writes camera+0x114. It has no RNG.
"""
import argparse
import ctypes as c
import json
from pathlib import Path

from oracle import Oracle, CAR
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EIP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("bridge", type=Path)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable)
    native = c.CDLL(str(args.bridge.resolve()))
    native.selectRaceIntro.argtypes = [c.c_uint, c.c_uint, c.c_bool, c.c_ubyte]
    native.selectRaceIntro.restype = c.c_uint
    failures, count = [], 0
    for race in range(4):
        for session in range(6):
            for reverse in (False, True):
                for flags in range(256):
                    original.cpu.context_restore(original.initial_registers)
                    original.cpu.reg_write(UC_X86_REG_EAX, CAR)
                    original.put(0x6fd3b8, "I", race)
                    original.put(0x6fd3b0, "I", session)
                    original.put(0x6fd4c0, "I", int(reverse))
                    original.put(0x55eb2e, "B", flags)
                    original.put(CAR + 0x114, "I", 0xffffffff)
                    original.cpu.emu_start(0x423439, 0x42349d, count=100)
                    if original.cpu.reg_read(UC_X86_REG_EIP) != 0x42349d:
                        raise RuntimeError("Selection did not reach its expected exit")
                    expected = original.get(CAR + 0x114, "I")
                    actual = native.selectRaceIntro(race, session, reverse, flags)
                    count += 1
                    if expected != actual:
                        failures.append(dict(race=race, session=session, reverse=reverse,
                                             flags=flags, expected=expected, actual=actual))
    report = dict(executable_sha256=original.sha256, cases=count, failures=failures)
    args.report.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))
    if failures:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
