"""Compare original automatic shifts and manual gear limiting without sound playback."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, PERFORMANCE, SUPPORTED_SHA256


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path); parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.shiftGear.argtypes=[c.POINTER(c.c_float),c.c_int]; cpp.shiftGear.restype=None
    original.put(CAR+0x474,'I',PERFORMANCE)
    # Original non-local-car sound gate; no executable calls are stubbed.
    original.put(0x7C4BEC,'I',2); original.put(0x7C4D24,'I',1); original.put(CAR+0x1E8,'I',0)
    rng=random.Random(0x4FE130)
    failures,failed=[],[0,0]
    shifts=0
    for case in range(12000):
        count=rng.randrange(4,9)
        ratios=[-150,0,150,110,80,60,45,35]
        values=[rng.randrange(count),rng.randrange(count),rng.randrange(2),rng.randrange(30),count,rng.randrange(5000,10000),rng.randrange(1,30),rng.uniform(20,100),rng.uniform(-30,130),rng.random(),rng.uniform(-.2,.2)]
        if case<1000:
            values[9]=[.9,.90000004,.8999999][case%3]
            values[10]=[.05,.049999997,.050000004,.1,.099999994,.10000001][case%6]
        values+=ratios+[1/v if v else 0 for v in ratios]
        for automatic in [0,1]:
            data=(c.c_float*27)(*values)
            original.put(CAR+0x452,'3B',int(data[1]),int(data[0]),int(data[2]))
            original.put(CAR+0x458,'H',int(data[3])); original.put(PERFORMANCE+0xC,'i',count)
            original.put(PERFORMANCE+0x178,'i',int(data[5])); original.put(PERFORMANCE+0x14,'i',int(data[6]))
            original.put(PERFORMANCE+0x17C,'f',data[7]); original.put(CAR+0x4F4,'f',data[8]); original.put(CAR+0x43C,'f',data[8])
            original.put(CAR+0x550,'f',data[9]); original.put(CAR+0x500,'f',data[10])
            original.put(PERFORMANCE+0x98,'8f',*data[11:19]); original.put(CAR+0x498,'8f',*data[19:27])
            original.call(0x4FE130 if automatic else 0x4FE7A0,floating=False)
            expected=[original.get(CAR+0x453,'B'),original.get(CAR+0x452,'B'),original.get(CAR+0x454,'B'),original.get(CAR+0x458,'H')]
            shifts+=automatic and expected[0]!=data[0]
            cpp.shiftGear(data,automatic)
            actual=list(data[:4])
            if expected!=actual:
                failed[automatic]+=1
                if len(failures)<10: failures.append(dict(case=case,automatic=automatic,inputs=values,expected=expected,actual=actual))
    report=dict(executable_sha256=original.sha256,cases_per_mode=12000,automatic_shifts=shifts,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(any(failed))


if __name__=='__main__':
    raise SystemExit(main())
