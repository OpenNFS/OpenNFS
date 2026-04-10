"""Compare original shoulder arbitration, slow-traffic target and profile-follow selection."""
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
    cpp.aiDriverTargets.argtypes=[c.POINTER(c.c_float)]+[c.POINTER(c.c_int)]*2+[c.POINTER(c.c_float)]+[c.POINTER(c.c_int)]*2
    cpp.aiDriverTargets.restype=None
    original.put(0x64f1a4,'I',CAR+0x1000); original.put(0x5cd098,'I',CAR+0x2000)
    original.put(0x5ccf50,'80f',0,*[1/(i*.25) for i in range(1,80)])
    rng=random.Random(0x4118c0); failed=0; failures=[]; followed=0
    for case in range(20000):
        disabled=case%7==0
        p=(c.c_float*5)(rng.choice([0,5,10,rng.uniform(0,20)]),rng.uniform(.25,19),rng.uniform(.25,19),rng.uniform(-40,40),0 if disabled else rng.uniform(-40,40))
        selected=rng.randrange(14)
        g=(c.c_int*9)(int(case%5==0),rng.randrange(8),case%2,rng.randrange(0,800),rng.randrange(14),max(0,min(13,selected+rng.randrange(-1,2))),selected,rng.randrange(4),int(case%6==0))
        original.cpu.mem_write(CAR,bytes(0x1000))
        original.put(CAR+0x5c4,'i',g[5]); original.put(0x5cce68,'i',g[6]); original.put(CAR+0x818,'f',p[3])
        original.put(CAR+0x824,'f',p[0]); original.put(CAR+0xf4,'i',g[3]); original.put(CAR+0x1f4,'i',g[4])
        original.put(CAR+0x5a9,'B',g[8]*2+128); original.put(CAR+0x5aa,'B',(case//2)%2)
        original.put(0x661a74,'i',g[1]); original.put(0x7c4cf0,'i',g[2]); original.put(0x7c4d10,'i',g[7])
        original.put(0x5ccf3c,'i',int(disabled)); original.put(CAR+0x2000,'f',p[4])
        original.put(CAR+0x1038,'2f',p[1],p[2])
        neighbors=[]; cars=[]
        for i in range(3):
            present=rng.randrange(2); distance=rng.randrange(-1,8)
            row=rng.randrange(64); speed=c.c_float(rng.choice([5,rng.uniform(-20,20)])).value
            neighbors += [present,distance]; cars += [row,speed]
            address=CAR+0x3000+i*0x1000
            original.put(0x5cce2c+i*4,'I',address if present else 0); original.put(0x5cce38+i*4,'i',distance)
            original.put(address+0x820,'f',speed); original.put(address+0xf8,'I',row)
        values=[rng.randrange(-20,21) for _ in range(45)]
        if case%3:
            for group in [7,11,1,5,8]:
                a=rng.randrange(-20,21) if case%3==1 else 0
                values[group*3:group*3+3]=[a,-a,0]
        scores=(c.c_int*45)(*values); original.cpu.mem_write(0x5cce74,bytes(scores))
        original.call(0x411ac0,floating=False)
        if g[0]: original.call(0x411890,floating=False)
        original.call(0x412150,floating=False); original.call(0x4118c0,floating=False)
        expected=[original.get(CAR+0x5ec,'I'),int(bool(original.get(CAR+0x5a9,'B')&128))]
        expected_scores=bytes(original.cpu.mem_read(0x5cce74,180))
        output=(c.c_int*2)(); cpp.aiDriverTargets(p,g,(c.c_int*6)(*neighbors),(c.c_float*6)(*cars),scores,output)
        followed+=expected[1]
        if list(output)!=expected or bytes(scores)!=expected_scores:
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,parameters=list(p),context=list(g),expected=expected,actual=list(output)))
    report=dict(executable_sha256=original.sha256,cases=20000,followed=followed,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__': raise SystemExit(main())
