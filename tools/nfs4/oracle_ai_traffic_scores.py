"""Execute original closing-traffic and adjacent-lane score contributors."""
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
    cpp.aiTrafficScores.argtypes=[c.c_float]*2+[c.POINTER(c.c_float),c.POINTER(c.c_int),c.POINTER(c.c_int)]
    cpp.aiTrafficScores.restype=None
    rng=random.Random(0x41a950); failed=0; failures=[]
    for case in range(20000):
        own=c.c_float(rng.choice([-100,-1,0,1,100,rng.uniform(-120,120)])).value
        desired=c.c_float(rng.uniform(-120,120)).value
        speeds=(c.c_float*3)(*[rng.choice([0,own,own+1,own-1,abs(desired)-3,abs(desired)-.1,rng.uniform(-120,120)]) for _ in range(3)])
        neighbors=[]
        original.cpu.mem_write(CAR,bytes(0x1000))
        original.put(CAR+0x820,'f',own); original.put(CAR+0x804,'f',desired)
        for lane in range(3):
            present=rng.randrange(2); distance=rng.choice([0,1,2,5,6,9,10,11,rng.randrange(50)]); centered=rng.randrange(2)
            neighbors += [present,distance,centered]
            address=CAR+0x2000+lane*0x1000
            original.put(address+0x820,'f',speeds[lane])
            original.put(0x5cce2c+lane*4,'I',address if present else 0)
            original.put(0x5cce38+lane*4,'i',distance); original.put(0x5cce5c+lane*2,'H',centered)
        values=[rng.randrange(-100,101) for _ in range(45)]
        original.put(0x5cce74,'45i',*values)
        original.call(0x41a950,floating=False)
        original.call(0x41ab40,floating=False)
        expected=bytes(original.cpu.mem_read(0x5cce74,180))
        scores=(c.c_int*45)(*values)
        cpp.aiTrafficScores(own,desired,speeds,(c.c_int*9)(*neighbors),scores)
        if bytes(scores)!=expected:
            failed+=1
            if len(failures)<5:
                wanted=struct.unpack('<45i',expected)
                failures.append(dict(case=case,own=own,desired=desired,speeds=list(speeds),neighbors=neighbors,differences=[dict(index=i,expected=a,actual=b) for i,(a,b) in enumerate(zip(wanted,scores)) if a!=b]))
    report=dict(executable_sha256=original.sha256,cases=20000,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__': raise SystemExit(main())
