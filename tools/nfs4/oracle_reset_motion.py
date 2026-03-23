"""Execute original recovery reset and compare the represented physical/race state.

AI notification is exercised with a null AI pointer, not stubbed. Unsupported
presentation/spike-effect fields and the second cooldown are not compared here.
"""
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
    args = ap.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.resetRecoveryMotion.argtypes = [c.c_void_p, c.c_float, c.c_float, c.c_int, c.c_int]
    cpp.resetRecoveryMotion.restype = None
    original.put(0x64f1a4, 'I', CAR+0x3000)
    original.put(0x5ccf50, '80f', 0, *[1/(i*.25) for i in range(1,80)])
    original.put(0x676128, 'i', 0)
    original.put(0x5c3a30, '3f', 0, 0, 0)
    rng = random.Random(0x448680)
    failures = []
    failed = 0
    fields = [(0x58,12),(0x428,12),(0x470,4),(0x5c4,4),(0x1a4,3),(0x1a8,40),
              (0x91c,16),(0x970,4),(0xf0,12),(0x1fc,8),(0x44e,2),(0x453,1),
              (0x2cc,28),(0x434,24),(0x4e4,4),(0x500,4),(0x510,8),
              (0x14,12),(0x4e0,4),(0x452,1),(0x458,2),(0x558,40)]
    for case in range(5000):
        car = bytearray(rng.randbytes(0x1000))
        rowCount = 24
        row = rng.randrange(rowCount)
        reverse = rng.randrange(2)
        widths = [c.c_float(rng.uniform(.25,19)).value for _ in range(2)]
        def put(offset, fmt, *values): struct.pack_into('<'+fmt,car,offset,*values)
        put(0xf8,'i',row); put(0xf0,'i',rng.randrange(rowCount))
        put(0x1e8,'i',0); put(0x5b4,'I',0)
        put(0x1a0,'f',rng.uniform(-50,50))
        put(0x1fc,'2i',rng.randrange(-1,100),rng.randrange(5))
        original.put(CAR+0x3000+row*0x54+0x38,'2f',*widths)
        original.put(0x65a9d0,'i',rowCount); original.put(0x7c4cf0,'i',reverse)
        original.cpu.mem_write(CAR,bytes(car))
        original.call(0x448680,floating=False)
        expected = bytes(original.cpu.mem_read(CAR,len(car)))
        actual = c.create_string_buffer(bytes(car))
        cpp.resetRecoveryMotion(actual,*widths,rowCount,reverse)
        differences = [hex(o) for o,n in fields if expected[o:o+n] != actual.raw[o:o+n]]
        if differences:
            failed += 1
            if len(failures)<10: failures.append(dict(case=case,differences=differences))
    report = dict(executable_sha256=original.sha256,cases=5000,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__ == '__main__': raise SystemExit(main())
