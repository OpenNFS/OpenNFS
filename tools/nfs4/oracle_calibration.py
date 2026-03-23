"""Compare derived gearing and drag against the complete original CARP initializer.

Uses stock tuning; no calls are stubbed. Transmission selection is exercised by
installing distinct manual and automatic tables in the original performance data.
"""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, PERFORMANCE, SUPPORTED_SHA256


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable',type=Path); ap.add_argument('bridge',type=Path)
    ap.add_argument('--report',type=Path,required=True)
    args=ap.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.calibratePowertrain.argtypes=[c.POINTER(c.c_float)]; cpp.calibratePowertrain.restype=None
    rng=random.Random(0x4fcad0); failed=0; failures=[]
    tune=CAR+0x3000
    for case in range(10000):
        count=rng.randrange(4,9); speed=rng.uniform(30,100)
        ratios=[rng.uniform(10,100) for _ in range(8)]; ratios[1]=0
        ratios[count-1]=rng.uniform(3000,9500)/speed
        efficiency=[rng.uniform(.4,1) for _ in range(8)]
        torque=[rng.uniform(50,600) for _ in range(21)]
        tuned=case%2==0; automatic=case%3==0
        d=(c.c_float*68)(count,rng.randrange(5000,9500),rng.uniform(600,2500),speed,tuned,1,
                           *ratios,*efficiency,*torque,*([0]*25))
        original.cpu.mem_write(CAR,bytes(0x4000))
        original.put(CAR+0x474,'I',PERFORMANCE); original.put(CAR+0x218,'I',tune)
        original.put(tune+0x14,'i',-1)
        original.put(tune+0x3c,'7f',1,0,1,1,1,1,1)
        original.put(0x7c4bf4,'i',0 if tuned else 1); original.put(0x7c4bec,'i',0)
        original.put(0x7c4cc8,'i',0); original.put(0x7c4d30,'I',0)
        original.put(0x7c4d84,'i',int(automatic))
        original.put(PERFORMANCE+8,'f',d[2]); original.put(PERFORMANCE+0xc,'2i',count,count)
        original.put(PERFORMANCE+0x174,'2i',800,int(d[1]))
        original.put(PERFORMANCE+0x17c,'f',d[3])
        original.put(PERFORMANCE+0x98,'8f',*([1]*8 if automatic else d[6:14]))
        original.put(PERFORMANCE+0xb8,'8f',*d[6:14])
        original.put(PERFORMANCE+0xd8,'8f',*([1]*8 if automatic else d[14:22]))
        original.put(PERFORMANCE+0xf8,'8f',*d[14:22])
        original.put(PERFORMANCE+0x118,'21f',*d[22:43])
        original.call(0x4fcad0,floating=False)
        expected=[original.get(CAR+base+4*g) for base in (0x498,0x4b8,0x478) for g in range(count)]
        expected.append(original.get(CAR+0x4d8))
        cpp.calibratePowertrain(d)
        actual=[d[base+g] for base in (43,51,59) for g in range(count)]+[d[67]]
        if struct.pack('<%df'%len(expected),*expected)!=struct.pack('<%df'%len(actual),*actual):
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,expected=expected,actual=actual))
    report=dict(executable_sha256=original.sha256,cases=10000,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__': raise SystemExit(main())
