"""Compare original body initialization: mass, box radius and shape-specific inertia."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable',type=Path); ap.add_argument('bridge',type=Path); ap.add_argument('--report',type=Path,required=True)
    args=ap.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve())); cpp.prepareCollisionBody.argtypes=[c.POINTER(c.c_float)]; cpp.prepareCollisionBody.restype=None
    rng=random.Random(0x4f4a20); failed=0; failures=[]
    for case in range(10000):
        values=[0 if case%17==0 else rng.uniform(100,3000)]+[rng.uniform(.05,4) for _ in range(3)]+[case%4,rng.uniform(.1,1)]+[0]*6
        d=(c.c_float*12)(*values)
        original.call(0x4f4a20,edx=0xffffffff,floating=False,stack_arguments=struct.pack('<4fIIf',*d[:4],int(d[4]),0,d[5]))
        expected=[original.get(CAR+o) for o in [0x20,0x24,0x64,0x68,0x6c,0x9c]]
        cpp.prepareCollisionBody(d); actual=list(d[6:12])
        if struct.pack('<6f',*expected)!=struct.pack('<6f',*actual):
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,inputs=values,expected=expected,actual=actual))
    report=dict(executable_sha256=original.sha256,cases=10000,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2)); return int(failed!=0)

if __name__=='__main__': raise SystemExit(main())
