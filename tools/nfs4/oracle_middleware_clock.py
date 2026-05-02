"""Compare original eacsnd.dll mix-span scheduling, including counter rollover."""
import argparse
import ctypes as c
import json
from pathlib import Path
from oracle_handling import Oracle, CAR
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EIP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('dll', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.dll, {'b23b61b85b3ad6b1d3f449e13a882585c254f271367bce5f932402163c9a358b'})
    native = c.CDLL(str(args.bridge.resolve()))
    native.middlewareClock.argtypes = [c.c_uint, c.c_uint, c.POINTER(c.c_uint)]
    native.middlewareClock.restype = None
    # Replace only the envelope callback; stop before the mix-buffer code.
    original.cpu.mem_write(CAR, b'\xc3')
    original.put(0x40a950, 'I', CAR)
    original.cpu.hook_add(UC_HOOK_CODE, lambda cpu, address, size, user: cpu.reg_write(UC_X86_REG_EIP, 0x20000006),
                         begin=0x402955, end=0x402955)
    failures = []
    rates = [11025, 16000, 22050, 32000, 44100]
    count = 30004
    for rate in rates:
        actual = (c.c_uint * count)()
        native.middlewareClock(rate, count, actual)
        original.put(0x40a93c, 'I', rate)
        original.put(0x40a924, '2I', 0, 0)
        for tick in range(count):
            original.call(0x40299b, floating=False)
            expected = original.get(0x40a920, 'I')
            if actual[tick] != expected:
                failures.append(dict(rate=rate, tick=tick, actual=actual[tick], expected=expected))
    report = dict(dll_sha256=original.sha256, cases=count * len(rates), failed=len(failures), failures=failures[:10])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
