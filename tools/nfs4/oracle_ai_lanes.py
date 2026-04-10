"""Compare original lane footprint, traffic-side scoring and target selection."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path); parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.aiLanePolicy.argtypes=[c.POINTER(c.c_float)]+[c.c_float]*3+[c.c_int]*5+[c.POINTER(c.c_int)]*2
    cpp.aiLanePolicy.restype=c.c_float
    original.put(0x64f1a4,'I',CAR+0x3000)
    original.put(0x5ccf50,'80f',0,*[1/(i*.25) for i in range(1,80)])
    rng=random.Random(0x41bb10); failed=0; failures=[]
    for case in range(20000):
        road=(c.c_float*6)(rng.uniform(.25,19),rng.uniform(.25,19),rng.randrange(5),rng.randrange(5),rng.uniform(0,30),rng.uniform(0,30))
        offset,radius,half=[c.c_float(v).value for v in [rng.uniform(-60,60),rng.uniform(.1,4),rng.uniform(.1,3)]]
        opposite,reversed_,side,disabled,avoidance=case%2,(case//2)%2,rng.choice([-1,0,1]),int(case%7==0),rng.choice([-2,-1,0,1,2])
        values=[0 if case%4==0 else rng.randrange(-100,101) for _ in range(45)]
        original.cpu.mem_write(CAR,bytes(0x1000))
        original.put(CAR+0xf8,'I',0); original.put(CAR+0x818,'f',offset)
        original.put(CAR+0x214,'f',radius); original.put(CAR+0x90,'f',half)
        original.put(CAR+0x5a9,'B',opposite*2)
        original.put(CAR+0x3038,'2f',road[0],road[1]); original.put(CAR+0x3044,'2i',int(road[2]),int(road[3]))
        original.put(CAR+0x3030,'2f',road[4],road[5])
        original.put(0x7c4cf0,'i',reversed_); original.put(0x5aceb0,'i',side)
        original.put(0x5ccf34,'i',disabled); original.put(0x5cce6c,'i',avoidance)
        original.put(0x5cce74,'45i',*values)
        original.call(0x41d0d0,floating=False)
        original.call(0x4198e0,floating=False)
        original.call(0x41bb10,floating=False)
        expected=bytes(original.cpu.mem_read(CAR+0x5c4,12))+bytes(original.cpu.mem_read(0x5cce68,4))
        expected+=bytes(original.cpu.mem_read(0x5cce74,180))+bytes(original.cpu.mem_read(CAR+0x808,4))
        scores=(c.c_int*45)(*values); lanes=(c.c_int*4)()
        target=cpp.aiLanePolicy(road,offset,radius,half,opposite,reversed_,side,disabled,avoidance,scores,lanes)
        actual=bytes(lanes)+bytes(scores)+struct.pack('<f',target)
        if actual!=expected:
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,road=list(road),offset=offset,radius=radius,half=half,opposite=opposite,reversed=reversed_,side=side,disabled=disabled,avoidance=avoidance,differences=[i for i in range(len(actual)) if actual[i]!=expected[i]]))
    report=dict(executable_sha256=original.sha256,cases=20000,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__': raise SystemExit(main())
