"""Compare the original clean-takeoff rotation callback without stubbing callees."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.takeoffRotation.argtypes = [c.POINTER(c.c_float)]
    cpp.takeoffRotation.restype = None
    # Stock initializer 0x00445380 supplies these four runtime coefficients.
    original.put(0x676108, '4I', 0x3f800000, 0xbd23d70a, 0x3e19999a, 0xbb67ff58)
    rng = random.Random(0x44dc60)
    failures = []
    failed = changed = 0
    for case in range(10000):
        values = [rng.uniform(-3,3) for _ in range(6)]
        values += [rng.uniform(-1,1) for _ in range(9)]
        values += [rng.uniform(-40,40) for _ in range(3)]
        values += [rng.uniform(-1,1) for _ in range(3)]
        values += [rng.uniform(-20,20) for _ in range(3)]
        values += [case % 5 != 0, 0 if case % 7 else rng.uniform(-5,5), case % 2]
        data = (c.c_float*27)(*values)
        for start, offset, count in [(0,0x58,3),(3,0x440,3),(6,0x34,9),(15,0x14,3),(18,0xb0,3),(21,0x428,3)]:
            original.put(CAR+offset, str(count)+'f', *data[start:start+count])
        original.put(CAR+0x1a6,'B',int(data[24]))
        original.put(CAR+0x1ac,'f',data[25])
        original.put(CAR+0x1f8,'I',4 if data[26] else 0)
        before = bytes(data)[:24]
        original.call(0x44dc60,floating=False)
        expected = bytes(original.cpu.mem_read(CAR+0x58,12))+bytes(original.cpu.mem_read(CAR+0x440,12))
        cpp.takeoffRotation(data)
        changed += expected != before
        if expected != bytes(data)[:24]:
            failed += 1
            if len(failures)<5:
                failures.append(dict(case=case,inputs=values,expected=list(struct.unpack('<6f',expected)),actual=list(data[:6])))
    report = dict(executable_sha256=original.sha256,cases=10000,changed=changed,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(failed != 0)


if __name__ == '__main__':
    raise SystemExit(main())
