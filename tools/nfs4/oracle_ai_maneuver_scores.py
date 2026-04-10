"""Compare original passing and blocking scores with all road and start-gate callees."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from unicorn.x86_const import UC_X86_REG_EAX


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path); parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.aiManeuverScores.argtypes=[c.POINTER(c.c_float),c.c_uint,c.POINTER(c.c_float),c.POINTER(c.c_int),c.POINTER(c.c_float)]+[c.POINTER(c.c_int)]*2
    cpp.aiManeuverScores.restype=None
    original.cpu.mem_map(0x30000000,0x30000); original.put(0x64f1a4,'I',0x30000000)
    rng=random.Random(0x41da90); failed=0; failures=[]; restricted=0
    for case in range(5000):
        count=1600 if case%5==0 else 64
        original.put(0x65a9d0,'I',count)
        p=(c.c_float*5)(rng.choice([0,17.88119888305664,17.881200790405273,rng.uniform(18,200)]),rng.uniform(-100,100),rng.uniform(.2,3),rng.uniform(-100,100),rng.uniform(.1,6))
        g=(c.c_int*12)(rng.randrange(count),rng.choice([0,12,15,16,18]),case%2,(case//2)%2,(case//4)%2,rng.randrange(8),rng.randrange(-100,700),rng.randrange(-2,15),rng.randrange(7),rng.randrange(4),rng.randrange(1,15),rng.randrange(1,15))
        roads=(c.c_float*(count*8))(); packed=bytearray(count*0x54)
        values=[0,0,1,rng.uniform(2,6),rng.uniform(2,6),rng.randrange(1,4),rng.randrange(1,4),65535]
        for row in range(count):
            v=values[:]
            if row==(g[0]+rng.randrange(-25,26))%count and case%3:
                choice=case%4
                if choice==0: v[:3]=[rng.uniform(-1,1),rng.uniform(-1,1),rng.uniform(-1,1)]
                elif choice==1: v[3:5]=[.1,.1]
                elif choice==2: v[5:7]=[0,1]
                else: v[7]=rng.choice([0,1,15,32768,65535,0x5555,0xff7f])
            roads[row*8:row*8+8]=v
            struct.pack_into('<3f',packed,row*0x54+0x18,*v[:3]); struct.pack_into('<2f',packed,row*0x54+0x38,*v[3:5])
            struct.pack_into('<2iI',packed,row*0x54+0x44,*v[5:8])
        original.cpu.mem_write(0x30000000,bytes(packed)); original.cpu.mem_write(CAR,bytes(0x1000))
        original.put(CAR+0xf8,'I',g[0]); original.put(0x7c4ce4,'I',g[1]); original.put(CAR+0x5a9,'B',g[2]*2)
        original.put(0x7c4cf0,'I',g[3]); original.put(CAR+0x834,'I',g[4]); original.put(CAR+0x824,'f',p[0])
        original.put(CAR+0x820,'f',p[1]); original.put(CAR+0x90,'f',p[2]); original.put(0x661a74,'i',g[5])
        original.put(CAR+0xf4,'i',g[6]); original.put(CAR+0x1f4,'i',g[7])
        original.put(CAR+0x804,'f',p[3]); original.put(CAR+0x98,'f',p[4])
        original.put(CAR+0x218,'I',CAR+0x1000); original.put(CAR+0x106c,'I',0)
        original.put(0x5abc90,'i',g[8]); original.put(0x7c4d10,'i',g[9])
        original.put(0x661a64,'i',g[10]); original.put(CAR+0x2a4,'i',g[11])
        cars=[]; neighbors=[]
        for i in range(6):
            address=CAR+0x2000+i*0x1000
            car=[c.c_float(rng.uniform(-100,100)).value,c.c_float(rng.uniform(.1,6)).value,rng.randrange(2)]
            cars+=car
            neighbor=[int(rng.random()>.2),rng.randrange(0,16)*(1 if i<3 else -1),rng.randrange(2)]
            neighbors+=neighbor
            original.put(address+0x820,'f',car[0]); original.put(address+0x98,'f',car[1]); original.put(address+0x1f8,'I',car[2]*4)
            pointerbase,distancebase,centerbase=(0x5cce2c,0x5cce38,0x5cce5c) if i<3 else (0x5cce44,0x5cce50,0x5cce62)
            original.put(pointerbase+(i%3)*4,'I',address if neighbor[0] else 0)
            original.put(distancebase+(i%3)*4,'i',neighbor[1]); original.put(centerbase+(i%3)*2,'H',neighbor[2])
        actual=(c.c_int*45)(*[rng.randrange(-100,101) for _ in range(45)])
        initial=bytes(actual); original.cpu.mem_write(0x5cce74,initial)
        original.call(0x411fe0,floating=False); original.call(0x411720,floating=False)
        expected=bytes(original.cpu.mem_read(0x5cce74,180))
        cpp.aiManeuverScores(roads,count,p,g,(c.c_float*18)(*cars),(c.c_int*18)(*neighbors),actual)
        restricted+=int(expected==initial)
        if bytes(actual)!=expected:
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,parameters=list(p),context=list(g),expected=struct.unpack('<45i',expected),actual=list(actual)))
    report=dict(executable_sha256=original.sha256,cases=5000,unchanged=restricted,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__': raise SystemExit(main())
