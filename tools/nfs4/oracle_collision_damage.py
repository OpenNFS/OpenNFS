"""Compare complete original collision damage with synthetic front/rear engine metadata."""
import argparse
import ctypes as c
import json
import math
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable',type=Path); ap.add_argument('bridge',type=Path)
    ap.add_argument('--report',type=Path,required=True)
    ap.add_argument('--cases',type=int,default=10000)
    args=ap.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.collisionDamage.argtypes=[c.c_void_p,c.c_int,c.c_int]; cpp.collisionDamage.restype=None
    original.put(0x68a15c,'I',0); original.put(0x68a094,'I',CAR+0x2000)
    rng=random.Random(0x449b30); failed=modified=0; failures=[]
    for case in range(args.cases):
        car=bytearray(0x1000)
        def put(offset,fmt,*values): struct.pack_into('<'+fmt,car,offset,*values)
        mode=rng.choice([0,0,2,1,3]); rear=rng.randrange(3)
        original.put(0x7c4cd4,'i',mode); original.put(CAR+0x23b9,'B',rear)
        original.put(CAR+0x1010,'2i',0,0)
        put(0x218,'I',CAR+0x1000); put(0x1cc,'i',int(case%13==0))
        put(0x1f8,'I',int(case%11==0)); put(0x2ac,'i',rng.randrange(6))
        impact=rng.uniform(-10,200) if case%3 else rng.choice([0,5,5.0000005,10,10.000001,50,10000])
        put(0x1ac,'f',impact)
        flags=rng.choice([0,0x10000,0x20000,0x60000,0x10020000])|rng.choice([0,1,9,11,14])
        put(0x1c8,'I',flags)
        yaw,pitch,roll=[rng.uniform(-3,3) for _ in range(3)]
        cy,sy,cp,sp,cr,sr=math.cos(yaw),math.sin(yaw),math.cos(pitch),math.sin(pitch),math.cos(roll),math.sin(roll)
        basis=[cy*cr+sy*sp*sr,cp*sr,-sy*cr+cy*sp*sr,-cy*sr+sy*sp*cr,cp*cr,sy*sr+cy*sp*cr,sy*cp,-sp,cy*cp]
        if case%4==0: basis=[1,0,0,0,1,0,0,0,1]
        put(0x34,'9f',*basis)
        position=[rng.uniform(-10,10) for _ in range(3)]
        put(8,'3f',*position)
        point=[rng.uniform(-5,5),rng.uniform(-3,3),rng.uniform(-5,5)]
        impulse=[rng.uniform(-10,10) for _ in range(3)]
        if case%23==0: impulse=[0,0,0]
        def world(v): return [sum(v[j]*basis[j*3+i] for j in range(3)) for i in range(3)]
        put(0x1bc,'3f',*[a+b for a,b in zip(position,world(point))])
        put(0x1b0,'3f',*world(impulse))
        put(0x558,'10f',*[rng.choice([0,0,rng.random(),1]) for _ in range(10)])
        original.cpu.mem_write(CAR,bytes(car)); original.call(0x449b30,floating=False)
        expected=bytes(original.cpu.mem_read(CAR,len(car)))
        actual=c.create_string_buffer(bytes(car)); cpp.collisionDamage(actual,mode,rear)
        modified+=expected!=car
        if expected!=actual.raw[:len(car)]:
            failed+=1
            if len(failures)<10:
                failures.append(dict(case=case,impact=impact,flags=hex(flags),rear=rear,
                    expected=list(struct.unpack_from('<10f',expected,0x558)),actual=list(struct.unpack_from('<10f',actual.raw,0x558))))
    report=dict(executable_sha256=original.sha256,cases=args.cases,modified=modified,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__': raise SystemExit(main())
