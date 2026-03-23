"""Compare the complete original handling reset, including untouched car bytes."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable', type=Path)
    ap.add_argument('bridge', type=Path)
    ap.add_argument('--report', type=Path, required=True)
    ap.add_argument('--cases', type=int, default=5000)
    args = ap.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.resetVehicleHandling.argtypes = [c.c_void_p]
    cpp.resetVehicleHandling.restype = None
    rng = random.Random(0x4ff580)
    failures = []
    failed = 0
    for case in range(args.cases):
        car = bytearray(rng.randbytes(0x1000))
        # The routine reads the player's transmission setting even though the
        # following reset is identical for manual and automatic transmissions.
        player = rng.randrange(8)
        struct.pack_into('<I', car, 0x1e8, player)
        original.put(0x7c4d84 + player * 112, 'I', rng.randrange(2))
        car = bytes(car)
        original.cpu.mem_write(CAR, car)
        original.call(0x4ff580, floating=False)
        expected = bytes(original.cpu.mem_read(CAR, len(car)))
        actual = c.create_string_buffer(car)
        cpp.resetVehicleHandling(actual)
        if actual.raw[:len(car)] != expected:
            failed += 1
            if len(failures) < 10:
                failures.append(dict(case=case, offsets=[hex(i) for i, (a, b) in
                    enumerate(zip(actual.raw, expected)) if a != b]))
    report = dict(executable_sha256=original.sha256, cases=args.cases,
                  failed=failed, failures=failures)
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))
    return int(failed != 0)


if __name__ == '__main__':
    raise SystemExit(main())
