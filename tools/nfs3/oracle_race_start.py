"""Compare the countdown prefix of 004c48d0 and its sound/material events.

Stop at the post-countdown reset, before scheduled callbacks. Two external sinks (audio and font material) are
intercepted, with their arguments recorded; their internals are not validated.
"""
import argparse
import ctypes as c
import json
from pathlib import Path
from oracle import Oracle, RETURN
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EDX, UC_X86_REG_ESP, UC_X86_REG_EIP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("bridge", type=Path)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable)
    native = c.CDLL(str(args.bridge.resolve()))
    native.raceStart.argtypes = [c.c_int] + [c.POINTER(c.c_int)] * 3 + [c.POINTER(c.c_uint)]
    native.raceStart.restype = None
    events = dict(sound=-1, colour=0)

    def sink(cpu, address, size, user):
        if address == 0x430CD0:
            cpu.reg_write(UC_X86_REG_EIP, RETURN + 6)
            return
        if address == 0x4182B0:
            events["sound"] = cpu.reg_read(UC_X86_REG_EDX)
            pop = 8  # Return address plus the original stack argument.
        else:
            events["colour"] = cpu.reg_read(UC_X86_REG_EAX)
            pop = 4
        stack = cpu.reg_read(UC_X86_REG_ESP)
        cpu.reg_write(UC_X86_REG_EIP, original.get(stack, "I"))
        cpu.reg_write(UC_X86_REG_ESP, stack + pop)

    for address in [0x430CD0, 0x4182B0, 0x477170]:
        original.cpu.hook_add(UC_HOOK_CODE, sink, begin=address, end=address)
    failures, count = [], 0
    for tick in range(600):
        for initial_signal in range(5):
            for initial_running in range(2):
                original.put(0x7D3684, "i", tick)
                original.put(0x7D3680, "i", initial_running)
                original.put(0x552858, "B", initial_signal)
                events.update(sound=-1, colour=0)
                original.call(0x4C48D0, floating=False)
                signal, running, sound, colour = c.c_int(initial_signal), c.c_int(initial_running), c.c_int(-1), c.c_uint()
                native.raceStart(tick, signal, running, sound, colour)
                actual = [signal.value, running.value, sound.value, colour.value]
                expected = [original.get(0x552858, "B"), original.get(0x7D3680, "i"), events["sound"], events["colour"]]
                count += 1
                if actual != expected:
                    failures.append(dict(tick=tick, signal=initial_signal, running=initial_running, expected=expected, actual=actual))
    report = dict(executable_sha256=original.sha256, cases=count, intercepted_sinks=["audio", "font material"], failures=failures)
    args.report.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))
    if failures:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
