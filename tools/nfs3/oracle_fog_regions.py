"""Run original 00478e10 including its camera-road lookup and compare region interpolation."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle import Oracle,CAR
from unicorn.x86_const import UC_X86_REG_EBX


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable)
    native=c.CDLL(str(args.bridge.resolve()))
    native.fogRegions.argtypes=[c.c_int,c.POINTER(c.c_int),c.c_uint,c.POINTER(c.c_int)]
    rng=random.Random(0x478e10)
    failures=[]
    original.put(CAR+4,'I',0)
    original.put(0x5e10b8,'I',CAR+0x400)
    original.put(CAR+0x400,'I',0)
    original.put(0x55d278,'I',CAR+0x1000)
    def sample(): return [rng.randrange(256) for _ in range(3)]+[rng.randrange(101)]
    for case in range(10000):
        fallback=sample()
        original.put(0x55d26c,'3B',*fallback[2::-1])
        original.put(0x55d270,'i',fallback[3])
        regions=[]
        count=case%5
        for i in range(count):
            start=rng.randrange(0,100)
            centre=start+rng.randrange(0,40)
            end=centre+rng.randrange(0,40)
            values=sample()+sample()+sample()+[start,centre,end]
            regions.extend(values)
            base=CAR+0x1000+i*36
            for j in range(3): original.put(base+j*4,'4B',*values[j*4:j*4+3][::-1],255)
            original.put(base+12,'6i',values[3],values[7],values[11],start,centre,end)
        original.put(0x55d274,'I',count)
        slice=rng.randrange(0,160)
        if count and case%3==0: slice=rng.choice(regions[12:15])
        # Include the original negative cached-slice fallback to actor+84.
        original.put(CAR+0x400+0xec,'i',-1 if case%2 else slice)
        original.put(CAR+0x400+0x84,'i',slice)
        original.call(0x478e10,edx=CAR+0x3000,floating=False,registers={UC_X86_REG_EBX:CAR+0x3004})
        colour=original.get(CAR+0x3000,'I')
        expected=[(colour>>16)&255,(colour>>8)&255,colour&255,original.get(CAR+0x3004,'i')]
        data=(c.c_int*(4+len(regions)))(*(fallback+regions))
        output=(c.c_int*4)()
        native.fogRegions(slice,data,count,output)
        if expected!=list(output):
            if len(failures)<10: failures.append(dict(case=case,slice=slice,expected=expected,actual=list(output)))
    report=dict(cases=10000,failures=failures)
    args.report.write_text(json.dumps(report,indent=2))
    print(json.dumps(report,indent=2))
    return bool(failures)


if __name__=='__main__': raise SystemExit(main())
