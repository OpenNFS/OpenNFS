"""Compare the original four-row racing-line preference, including profile lookup."""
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
    cpp.aiPreferredLane.argtypes=[c.POINTER(c.c_int)]*2+[c.POINTER(c.c_ubyte),c.POINTER(c.c_int)]
    cpp.aiPreferredLane.restype=None
    original.put(0x64f1a4,'I',CAR+0x4000); original.put(0x65a9d0,'I',64)
    original.put(0x5cd094,'I',CAR+0x3000)
    rng=random.Random(0x411b30); failed=0; failures=[]
    for case in range(10000):
        p=(c.c_int*11)(rng.randrange(64),rng.randrange(-2,10),rng.randrange(14),rng.randrange(3),rng.randrange(3),rng.randrange(3),rng.randrange(7),int(case%7==0),case%2,rng.choice([0,4,512,516]),int(case%5==0))
        widths=(c.c_int*128)(*[rng.randrange(1,5) for _ in range(128)])
        lanes=(c.c_ubyte*64)(*[rng.randrange(256) for _ in range(64)])
        target=(p[0]+(-4 if p[8] else 4))%64
        # Avoid the original player's nonterminating malformed-profile case.
        if p[9]&4 and not p[9]&512 and lanes[target]>>4:
            lanes[target]=(rng.randrange(7-widths[target*2],16)<<4)|(lanes[target]&15)
        original.cpu.mem_write(CAR,bytes(0x1000))
        original.put(CAR+0xf8,'I',p[0]); original.put(CAR+0xf4,'i',p[1]); original.put(CAR+0x5c4,'i',p[2])
        original.put(CAR+0x218,'I',CAR+0x1000); original.put(CAR+0x106c,'I',0)
        original.put(0x5abc88,'i',p[3]); original.put(0x7c4d1c,'2i',p[4],p[5]); original.put(0x5abc90,'i',p[6])
        original.put(CAR+0x5a9,'B',p[7]*2); original.put(0x7c4cf0,'I',p[8]); original.put(CAR+0x1f8,'I',p[9])
        original.put(0x5ccf3c,'I',p[10]); original.cpu.mem_write(CAR+0x3000,bytes(lanes))
        for row in range(64): original.put(CAR+0x4000+row*0x54+0x44,'2i',widths[row*2],widths[row*2+1])
        scores=(c.c_int*45)(*[rng.randrange(-100,101) for _ in range(45)])
        original.cpu.mem_write(0x5cce74,bytes(scores)); original.call(0x411b30,floating=False)
        expected=bytes(original.cpu.mem_read(0x5cce74,180))
        cpp.aiPreferredLane(p,widths,lanes,scores)
        if bytes(scores)!=expected:
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,parameters=list(p),expected=struct.unpack('<45i',expected),actual=list(scores)))
    report=dict(executable_sha256=original.sha256,cases=10000,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__': raise SystemExit(main())
