"""Execute the full original recovery caller, search, placement and motion reset.

Uses no occupied lanes and no AI notification target. Other focused oracles
exercise search occupancy, retained state and all placement cache fields.
"""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from oracle_query import make_scene


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable',type=Path); ap.add_argument('bridge',type=Path)
    ap.add_argument('--ai',action='store_true')
    ap.add_argument('--report',type=Path,required=True)
    args=ap.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    rows,bounds,polygons,vertices,polygon_memory=make_scene(original)
    cpp=c.CDLL(str(args.bridge.resolve()))
    routine=cpp.recoverAISimulation if args.ai else cpp.recoverSimulation
    routine.argtypes=[c.POINTER(c.c_float)]*5; routine.restype=None
    original.put(0x5ccf50,'80f',0,*[1/(i*.25) for i in range(1,80)])
    original.put(0x661a60,'I',0); original.put(0x5e05b0,'I',0)
    original.put(0x5cd098,'I',CAR+0x2800); original.put(0x5ccf3c,'I',0)
    original.put(0x676148,'3f',0,0,0); original.put(0x67612c,'f',1.5)
    original.put(0x676128,'i',0); original.put(0x5c3a30,'3f',0,0,0)
    original.put(0x7c4cfc,'I',0); original.put(0x8b1bcc,'i',0)
    rng=random.Random(0x448e60); failures=[]; failed=placed_count=0
    identity=[1,0,0,0,1,0,0,0,1]
    for case in range(3000):
        row=rng.randrange(24); reverse=rng.randrange(2); opposite=rng.randrange(2)
        data=(c.c_float*30)(row,reverse,int(case%11!=0),rng.choice([.75,.75000006,1,-1]),
            rng.choice([-2,0,.99999994,1]),0,rng.choice([-2,0,.99999994,1]),
            rng.choice([0,1,14]),rng.choice([0,5,6]),rng.choice([0,.59999996,.6]),
            rng.uniform(.5,2),rng.uniform(.2,1),rng.uniform(1,3),1,2,3,
            rng.randrange(10),rng.randrange(24),rng.randrange(5),rng.randrange(3),
            rng.uniform(-10,10),opposite,int(case%3!=0),rng.randrange(4),
            int(case%7!=0),int(case%11==0)*32,int(case%13==0),rng.choice([2,3]),
            int(case%3==0),int(case%5==0))
        original.cpu.mem_write(CAR,bytes(0x1000))
        def put(offset,fmt,*values): original.put(CAR+offset,fmt,*values)
        put(4,'B',int(data[2])); put(8,'3f',2,3,row*10); put(0x14,'3f',*data[13:16])
        put(0x34,'9f',*identity); put(0x58,'3f',*data[4:7]); put(0x7c,'3f',0,data[3],0)
        put(0x90,'3f',*data[10:13]); put(0xa0,'I',int(data[23])); put(0xa4,'9f',*identity)
        put(0xdc,'f',data[9]); put(0xf0,'i',int(data[17])); put(0xf8,'2I',row,row//8)
        put(0x1a4,'H',int(data[8])); put(0x1d8,'I',int(data[7])); put(0x2a8,'I',int(data[16]))
        put(0x1fc,'2i',int(data[18]),int(data[19])); put(0x218,'I',CAR+0x1000)
        put(0x1014,'I',17); put(0x554,'I',0 if opposite else 1)
        original.put(0x7c4cf0,'I',reverse); original.put(0x7c4bf4,'I',2); original.put(0x689fbc,'I',17)
        for r in range(24):
            put(0x3000+r*0x54+0xc,'9f',0,1,0,0,0,1,1,0,0)
            put(0x3000+r*0x54+0x38,'2f',2,2)
            put(0x3000+r*0x54+0x44,'3I',1,1,65535 if data[22] else 0)
            put(0x2800+r*4,'f',data[20])
        flags=33 if case%2 else 1
        for p in range(96):
            put(0x7000+p*24+8,'B',flags); polygons[p*23+22]=flags
        if args.ai:
            original.put(0x853b58,'I',int(data[24])); original.put(0x7c4bf4,'I',int(data[27]))
            put(0x470,'i',int(data[25])); put(0x46f,'B',int(data[26]))
            put(0x1f8,'I',(1 if data[28] else 0)|(0x20 if data[29] else 0))
            put(0x5b4,'I',CAR+0x2400); put(0x2400,'I',2)
            put(0x5b0,'I',CAR+0x9000 if data[29] else 0)
            put(0x91f8,'I',1); put(0x95b4,'I',CAR+0x2400)
        original.call(0x448fc0 if args.ai else 0x448e60,floating=False,instruction_limit=2000000)
        def floats(offset,n): return list(struct.unpack('<'+str(n)+'f',original.cpu.mem_read(CAR+offset,4*n)))
        expected=floats(8,3)+floats(0x14,3)+floats(0x58,3)+floats(0x34,9)+floats(0x7c,3)
        expected += [original.get(CAR+0xdc)]
        expected += [original.get(CAR+offset,fmt) for offset,fmt in [(0x1cc,'i'),(0x1d0,'i'),(0x453,'B'),
            (0x2a8,'I'),(0xf8,'I'),(0x5c4,'i'),(0xf0,'i'),(0x1fc,'i'),(0x200,'i'),(0xf4,'i'),(0x1a4,'H')]]
        placed=original.get(CAR+0x1cc,'i')==64; expected.append(int(placed)); placed_count+=placed
        if args.ai: expected.append(original.get(CAR+0x470,'i'))
        out=(c.c_float*len(expected))(); routine(data,rows,bounds,polygons,out)
        if struct.pack('<'+str(len(expected))+'f',*expected)!=bytes(out):
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,inputs=list(data),differences=[
                dict(index=i,expected=a,actual=b) for i,(a,b) in enumerate(zip(expected,out))
                if struct.pack('<f',a)!=struct.pack('<f',b)]))
    report=dict(executable_sha256=original.sha256,ai=args.ai,cases=3000,placed=placed_count,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__': raise SystemExit(main())
