"""Differentially execute the complete High Stakes powertrain, including its callees."""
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
    cpp.powertrain.argtypes=[c.POINTER(c.c_float)]; cpp.powertrain.restype=c.c_float
    tune=CAR+0x2800
    original.put(CAR+0x474,'I',PERFORMANCE); original.put(CAR+0x218,'I',tune)
    original.put(0x7C4D24,'I',1); original.put(CAR+0x1E8,'I',0)
    original.put(0x853B64,'I',0); original.put(0x853B5C,'I',1)
    original.put(0x7C4BF4,'I',0)
    rng=random.Random(0x4FFA20)
    failures=[]; failed=0
    state_offsets=[(0x453,'B'),(0x452,'B'),(0x454,'B'),(0x458,'H'),(0x4e0,'i'),(0x4e4,'i'),(0x4e8,'i'),(0x45c,'i'),(0x455,'B'),(0x57c,'f')]
    for case in range(12000):
        count=rng.randrange(4,9); automatic=rng.randrange(2)
        speed=rng.uniform(-60,140)
        v=[rng.randrange(count),rng.randrange(count),rng.randrange(2),rng.choice([0,0,0,0,1,10]),rng.randrange(0,15000),3,2,rng.randrange(385),rng.randrange(2),rng.random(),
           count,rng.randrange(5000,10000),rng.randrange(1,20),rng.uniform(30,110),speed,rng.random(),rng.uniform(-1,1),
           rng.randrange(500,1500),rng.choice([0,1,8]),rng.randrange(5),automatic,0 if automatic else rng.randrange(2),rng.random()<.1,rng.random()<.03,
           rng.randrange(2),rng.randrange(2),rng.randrange(count),rng.randrange(129),rng.randrange(129),rng.randrange(3),rng.randrange(3),speed,rng.uniform(.000001,.0001),rng.random(),rng.uniform(0,2),rng.random()]
        ratios=[-150,0,150,110,80,60,45,35]
        v+=ratios+[1/x if x else 0 for x in ratios]+[-.02,0,.02,.015,.01,.008,.006,.004]
        v+=[rng.randrange(-400,800) for _ in range(16)]+[rng.uniform(50,500) for _ in range(21)]
        d=(c.c_float*97)(*v)
        def put(base,offset,fmt,index):
            original.put(base+offset,fmt,d[index] if fmt=='f' else int(d[index]))
        for i,(offset,fmt) in enumerate(state_offsets): put(CAR,offset,fmt,i)
        for offset,fmt,i in [(0xc,'i',10),(0x178,'i',11),(0x14,'i',12),(0x17c,'f',13),(0x174,'i',17),(0x254,'i',18),(0x208,'f',35)]: put(PERFORMANCE,offset,fmt,i)
        for offset,fmt,i in [(0x4f4,'f',14),(0x550,'f',15),(0x500,'f',16),(0x1a4,'H',22),(0x46f,'B',23),(0x44e,'B',26),(0x450,'B',27),(0x451,'B',28),(0xe0,'i',29),(0x43c,'f',31),(0x4d8,'f',32),(0x578,'f',33)]: put(CAR,offset,fmt,i)
        original.put(CAR+0x1f8,'I',0 if d[24] else 0x20)
        original.put(0x7c4cd4,'i',int(d[19])); original.put(0x7c4d84,'i',automatic)
        original.put(0x7c4bec,'i',0 if d[21] else 2)
        put(tune,0x20,'i',25); put(tune,0x10,'i',30); put(tune,0x50,'f',34)
        for base,offset,fmt,start,end in [(PERFORMANCE,0x98,'8f',36,44),(CAR,0x498,'8f',44,52),(CAR,0x4b8,'8f',52,60),(PERFORMANCE,0x18,'8i',60,68),(PERFORMANCE,0x38,'8i',68,76),(PERFORMANCE,0x118,'21f',76,97)]:
            original.put(base+offset,fmt,*[int(x) if fmt.endswith('i') else x for x in d[start:end]])
        expected_force=original.call(0x4ffa20)
        expected=[original.get(CAR+offset,fmt) for offset,fmt in state_offsets]+[expected_force]
        actual_force=cpp.powertrain(d)
        actual=list(d[:10])+[actual_force]
        if struct.pack('<11f',*expected)!=struct.pack('<11f',*actual):
            failed+=1
            if len(failures)<12: failures.append(dict(case=case,inputs=v,expected=expected,actual=actual))
    report=dict(executable_sha256=original.sha256,cases=12000,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(failed!=0)

if __name__=='__main__':
    raise SystemExit(main())
