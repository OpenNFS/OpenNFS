"""Compare following speed, close-follow request and lane-clearance scores."""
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
    cpp.aiFollowingPolicy.argtypes=[c.POINTER(c.c_float),c.POINTER(c.c_int),c.POINTER(c.c_float)]+[c.POINTER(c.c_int)]*3
    cpp.aiFollowingPolicy.restype=None
    rng=random.Random(0x411470); failed=0; failures=[]
    for case in range(20000):
        speed=c.c_float(rng.uniform(-100,100)).value
        p=(c.c_float*4)(speed,abs(speed),rng.uniform(.1,12),rng.uniform(-100,100))
        initial=list(p)
        context=(c.c_int*6)(rng.randrange(7),rng.randrange(3),rng.randrange(-1,3),rng.randrange(-1,6),int(case%7==0),int(case%5==0))
        addresses=[CAR+0x2000+i*0x1000 for i in range(6)]
        original.cpu.mem_write(CAR,bytes(0x1000))
        original.put(CAR+0x820,'2f',p[0],p[1]); original.put(CAR+0x98,'f',p[2]); original.put(CAR+0x804,'f',p[3])
        original.put(CAR+0x218,'I',CAR+0x1000); original.put(CAR+0x106c,'I',0)
        original.put(0x5abc8c,'2i',context[1],context[0]); original.put(CAR+0x690,'i',context[2])
        original.put(CAR+0x5b0,'I',addresses[context[3]] if context[3]>=0 else 0)
        original.put(CAR+0x834,'i',context[4]); original.put(0x7c4d14,'i',context[5])
        requested=c.c_int(int(case%11==0)); original.put(CAR+0x5a9,'B',requested.value*64)
        cars=[]; neighbors=[]
        for i,address in enumerate(addresses):
            other=c.c_float(rng.uniform(-100,100)).value
            car=[other,abs(other),c.c_float(rng.uniform(.1,12)).value,int(rng.random()<.1),int(rng.random()<.2)]
            cars+=car
            neighbor=[int(rng.random()>.2),rng.randrange(0,16)*(1 if i<3 else -1),rng.randrange(2)]
            neighbors+=neighbor
            original.put(address+0x820,'2f',*car[:2]); original.put(address+0x98,'f',car[2]); original.put(address+0x1f8,'I',car[3]*32+car[4]*2)
            pointerbase,distancebase,centerbase=(0x5cce2c,0x5cce38,0x5cce5c) if i<3 else (0x5cce44,0x5cce50,0x5cce62)
            original.put(pointerbase+(i%3)*4,'I',address if neighbor[0] else 0)
            original.put(distancebase+(i%3)*4,'i',neighbor[1]); original.put(centerbase+(i%3)*2,'H',neighbor[2])
        scores=(c.c_int*45)(*[rng.randrange(-100,101) for _ in range(45)])
        original.cpu.mem_write(0x5cce74,bytes(scores))
        for address in [0x411470,0x411f30,0x411e20]: original.call(address,floating=False)
        expected=bytes(original.cpu.mem_read(CAR+0x804,4))+struct.pack('<i',bool(original.get(CAR+0x5a9,'B')&64))+bytes(original.cpu.mem_read(0x5cce74,180))
        cpp.aiFollowingPolicy(p,context,(c.c_float*30)(*cars),(c.c_int*18)(*neighbors),scores,c.byref(requested))
        actual=struct.pack('<fi',p[3],requested.value)+bytes(scores)
        if actual!=expected:
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,parameters=initial,context=list(context),neighbors=neighbors,expected_speed=struct.unpack('<f',expected[:4])[0],actual_speed=p[3],offsets=[j for j in range(len(actual)) if actual[j]!=expected[j]]))
    report=dict(executable_sha256=original.sha256,cases=20000,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__': raise SystemExit(main())
