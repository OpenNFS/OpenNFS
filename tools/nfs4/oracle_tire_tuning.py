"""Compare original tire-tuning calculations across all weather and race gates."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable',type=Path); ap.add_argument('bridge',type=Path)
    ap.add_argument('--report',type=Path,required=True)
    args=ap.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.tireGripLoss.argtypes=[c.c_float,c.c_int,c.c_int]; cpp.tireGripLoss.restype=c.c_float
    cpp.maximumTireSlip.argtypes=[c.c_float,c.c_int]; cpp.maximumTireSlip.restype=c.c_float
    rng=random.Random(0x500750); failed=0; failures=[]
    for case in range(10000):
        tune=c.c_float(rng.uniform(-1,4)).value; weather=case%3
        mode=case%5; players=(case//5)%4; enabled=players<2 and mode not in (1,2)
        original.put(0x7c4bec,'i',players); original.put(0x7c4bf4,'i',mode)
        original.put(CAR,'f',tune)
        expected=[original.call(0x500750,edx=weather)]
        original.put(CAR,'f',tune)
        expected.append(original.call(0x500860))
        actual=[cpp.tireGripLoss(tune,weather,enabled),cpp.maximumTireSlip(tune,enabled)]
        if struct.pack('<2f',*expected)!=struct.pack('<2f',*actual):
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,expected=expected,actual=actual))
    report=dict(executable_sha256=original.sha256,cases=10000,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__': raise SystemExit(main())
