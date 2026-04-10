"""Compare original surrounding-vehicle observations without replacing any code."""
import argparse
import ctypes as c
import json
import random
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path); parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.aiTrafficObservation.argtypes=[c.POINTER(c.c_int)]+[c.c_uint]*3+[c.c_float]+[c.c_int]*2+[c.POINTER(c.c_int)]
    cpp.aiTrafficObservation.restype=None
    rng=random.Random(0x4199f0); failed=0; failures=[]
    for case in range(20000):
        count=rng.randrange(1,13); self=rng.randrange(count); rows=rng.randrange(24,301)
        own_row=rng.randrange(rows); lane=rng.randrange(14)
        speed=c.c_float(rng.choice([0,10,20,100,rng.uniform(0,300)])).value
        opposite,reversed_=case%2,(case//2)%2
        vehicles=[]; addresses=[]
        for i in range(count):
            center=max(0,min(13,lane+rng.randrange(-2,3)))
            left=max(0,center-rng.randrange(3)); right=min(13,center+rng.randrange(3))
            row=(own_row+rng.choice([-rows//2,rows//2,-11,-10,-3,-1,0,1,3,10,11,rng.randrange(rows)]))%rows
            vehicle=[row,center,left,right,int(rng.random()>.2),rng.randrange(2)]
            if i==self: vehicle=[own_row,lane,lane,lane,1,0]
            vehicles+=vehicle
            address=CAR if i==self else CAR+0x2000+i*0x800
            addresses.append(address)
            original.cpu.mem_write(address,bytes(0x800))
            original.put(address+0xf8,'I',vehicle[0]); original.put(address+0x5c4,'3i',*vehicle[1:4])
            original.put(address+4,'B',vehicle[4]); original.put(address+0x1f8,'I',vehicle[5]*0x20)
        original.put(CAR+0x1e8,'i',self); original.put(CAR+0x824,'f',speed)
        original.put(CAR+0x5a9,'B',opposite*2)
        original.put(0x65a9d0,'I',rows); original.put(0x7c4cf0,'I',reversed_)
        original.put(0x661a60,'I',count); original.put(0x661a88,str(count)+'I',*addresses)
        original.cpu.mem_write(0x5cce2c,bytes(0x48))
        original.call(0x4199f0,floating=False)
        expected=[]
        for pointer_base,distance_base,center_base in [(0x5cce2c,0x5cce38,0x5cce5c),(0x5cce44,0x5cce50,0x5cce62)]:
            for i in range(3):
                pointer=original.get(pointer_base+i*4,'I')
                expected += [addresses.index(pointer) if pointer else -1,original.get(distance_base+i*4,'i'),original.get(center_base+i*2,'H')]
        # Re-run with no observed cars to read the original search sentinel,
        # including cases where neighbors replaced all three distances above.
        priority=original.get(0x5cce70,'i')
        original.put(0x661a60,'I',0)
        original.call(0x4199f0,floating=False)
        expected += [original.get(0x5cce38,'i'),priority]
        actual=(c.c_int*20)()
        cpp.aiTrafficObservation((c.c_int*len(vehicles))(*vehicles),count,self,rows,speed,opposite,reversed_,actual)
        if list(actual)!=expected:
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,speed=speed,rows=rows,self=self,vehicles=vehicles,expected=expected,actual=list(actual)))
    report=dict(executable_sha256=original.sha256,cases=20000,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__': raise SystemExit(main())
