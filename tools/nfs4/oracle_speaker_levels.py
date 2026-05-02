"""Compare stereo speaker levels with the original High Stakes middleware."""
import argparse
import ctypes as c
import json
from pathlib import Path
from oracle_handling import Oracle, SUPPORTED_SHA256, CAR
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.speakerLevels.argtypes = [c.c_int, c.c_int, c.POINTER(c.c_int)]
    native.speakerLevels.restype = None
    failures = []
    cases = [(pan, (pan * 73) % 128) for pan in range(65536)]
    cases += [(angle * 64, volume) for angle in range(1024) for volume in range(-128, 128)]
    for pan, volume in cases:
        original.call(0x586a40, edx=volume, floating=False,
                      registers={UC_X86_REG_EAX: pan, UC_X86_REG_EBX: CAR, UC_X86_REG_ECX: CAR + 4})
        expected = (original.get(CAR, 'i'), original.get(CAR + 4, 'i'))
        actual = (c.c_int * 2)()
        native.speakerLevels(pan, volume, actual)
        if tuple(actual) != expected:
            failures.append(dict(pan=pan, volume=volume, actual=list(actual), expected=expected))
    report = dict(executable_sha256=original.sha256, cases=len(cases), failed=len(failures), failures=failures[:20])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
