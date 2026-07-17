"""Compare HS weather shelter, including original camera lookups, without stubs."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from unicorn.x86_const import UC_X86_REG_EAX


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable,SUPPORTED_SHA256)
    native=c.CDLL(str(args.bridge.resolve()))
    native.weatherShelterHS.argtypes=[c.POINTER(c.c_float),c.POINTER(c.c_float),c.POINTER(c.c_ubyte),
                                     c.c_int,c.c_int,c.c_bool,c.c_bool]
    native.weatherShelterHS.restype=c.c_bool
    rng=random.Random(0x439b00)
    road_address=CAR+0x4000
    original.put(0x64f1a4,'I',road_address)
    failures=[]
    for case in range(12000):
        count=rng.randrange(3,129); row=rng.randrange(count)
        reverse=bool(case%2); view=case%2
        camera=(c.c_float*6)(*[rng.uniform(-1000,1000) for _ in range(3)],
                             *[rng.uniform(-1,1) for _ in range(3)])
        if case%7==0:
            for i in range(3,6): camera[i]=0
        roads=(c.c_float*(count*9))()
        flags=(c.c_ubyte*(count*2))()
        for i in range(count):
            values=[rng.uniform(-1000,1000) for _ in range(3)]+[rng.uniform(-1,1) for _ in range(6)]
            if case%5==0: values[:3]=camera[:3] # Exact side boundary.
            roads[i*9:i*9+9]=values
            flags[i*2:i*2+2]=[rng.choice([0,1,2,3,255]) for _ in range(2)]
            original.put(road_address+i*84,'3f',*roads[i*9:i*9+3])
            original.put(road_address+i*84+24,'6f',*roads[i*9+3:i*9+9])
            original.put(road_address+i*84+80,'2B',*flags[i*2:i*2+2])
        # Both camera slots, preferred/fallback pointers, followed actors,
        # negative cached rows, null polygon pointers and cover bit 0x20.
        actor=CAR+0x400; followed=CAR+0x800; polygon=CAR+0xc00
        original.put(CAR+4,'I',view)
        original.put(CAR+8,'3f',*camera[:3]); original.put(CAR+0x2c,'3f',*camera[3:])
        original.put(0x661958+view*4,'I',actor if case%3 else 0)
        original.put(0x661950+view*4,'I',actor)
        original.put(actor,'I',19 if case%4==0 else 0)
        original.put(actor+0x170,'I',0)
        original.put(0x660df0+view*4,'I',followed)
        polygon_present=case%3!=0
        polygon_flags=rng.choice([0,0x20,0x40,0xff])
        original.put(polygon+8,'B',polygon_flags)
        for target in [actor,followed]:
            original.put(target+0xc8,'i',row if case%2 else -1)
            original.put(target+0x78,'i',row)
            original.put(target+0xbc,'I',polygon if polygon_present else 0)
        original.put(0x65a9d0,'i',count); original.put(0x7c4cf0,'i',reverse)
        original.call(0x439b00,floating=False)
        expected=bool(original.cpu.reg_read(UC_X86_REG_EAX))
        actual=native.weatherShelterHS(camera,roads,flags,row,count,reverse,polygon_present and bool(polygon_flags&0x20))
        if expected!=actual:
            failures.append(dict(case=case,row=row,count=count,reverse=reverse,expected=expected,actual=actual))
    report=dict(executable_sha256=original.sha256,cases=12000,failed=len(failures),failures=failures[:8])
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return bool(failures)


if __name__=='__main__': raise SystemExit(main())
