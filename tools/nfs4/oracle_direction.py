"""Compare High Stakes reverse/neutral/drive assistance with the original code."""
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
    cpp.drivingDirection.argtypes=[c.POINTER(c.c_float)]; cpp.drivingDirection.restype=None
    tune=CAR+0x2800
    original.put(CAR+0x474,'I',PERFORMANCE); original.put(CAR+0x218,'I',tune)
    original.put(CAR+0x1e8,'I',0)
    rng=random.Random(0x4fe800)
    failures=[]; failed=0; transitions={}
    offsets=[(0x44c,'B'),(0x44d,'B'),(0x44e,'B'),(0x453,'B'),(0x450,'B'),(0x451,'B'),(0x44f,'B'),(0x434,'f'),(0x438,'f'),(0x43c,'f')]
    for case in range(16000):
        gear=rng.randrange(8) if case%4==0 else rng.randrange(3)
        v=[rng.choice([0,7,8,128,129,255]),rng.choice([0,128,129,255]),gear if case%4 else rng.randrange(8),gear,
           rng.choice([0,0,0,1,128]),rng.randrange(256),rng.randrange(2)]
        v += [rng.uniform(-.6,.6) for _ in range(3)]
        if case%3==0: v[7:10]=[0,0,rng.choice([0,.49999997,.5,.50000006])]
        v += [case%17!=0,case%19!=0,case%23==0,case%29!=0,rng.choice([59,60,61,1000]),0,rng.choice([799,800,849,850,851]),800]
        d=(c.c_float*18)(*v)
        for i,(offset,fmt) in enumerate(offsets): original.put(CAR+offset,fmt,d[i] if fmt=='f' else int(d[i]))
        original.put(tune+0x38,'i',int(d[10])); original.put(0x7c4d84,'i',int(d[11])); original.put(CAR+0x46f,'B',int(d[12]))
        original.put(0x853b58,'i',int(d[13])); original.put(0x853b5c,'i',int(d[14])); original.put(0x853b64,'i',int(d[15]))
        original.put(CAR+0x4e0,'i',int(d[16])); original.put(PERFORMANCE+0x174,'i',int(d[17]))
        original.call(0x4fe800,floating=False)
        expected=[original.get(CAR+offset,fmt) for offset,fmt in offsets]
        cpp.drivingDirection(d); actual=list(d[:10])
        if expected[2]!=v[2]:
            key=f'{gear}->{int(expected[2])}'; transitions[key]=transitions.get(key,0)+1
        if struct.pack('<10f',*expected)!=struct.pack('<10f',*actual):
            failed+=1
            if len(failures)<12: failures.append(dict(case=case,inputs=v,expected=expected,actual=actual))
    report=dict(executable_sha256=original.sha256,cases=16000,transitions=transitions,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(failed!=0)

if __name__=='__main__':
    raise SystemExit(main())
