"""Exhaustively compare the original fixed-angle trigonometric functions."""
import argparse
import ctypes as c
import json
from pathlib import Path
from oracle import Oracle
from unicorn.x86_const import UC_X86_REG_EAX


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable)
    native = c.CDLL(str(args.bridge.resolve()))
    failures = []
    cases = 0
    for name, address in [('fixedSine',0x4f2380),('fixedCosine',0x4f23f0)]:
        function = getattr(native,name)
        function.argtypes = [c.c_uint]
        function.restype = c.c_int
        for angle in list(range(65536)) + [0xffffffff,0x80000000,0x12345678,0x7fffffff]:
            original.call(address, floating=False, registers={UC_X86_REG_EAX: angle})
            expected = c.c_int(original.cpu.reg_read(UC_X86_REG_EAX)).value
            actual = function(angle)
            cases += 1
            if actual != expected: failures.append(dict(function=name, angle=angle, expected=expected, actual=actual))
    report = dict(executable_sha256=original.sha256,cases=cases,failed=len(failures),failures=failures[:8])
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
