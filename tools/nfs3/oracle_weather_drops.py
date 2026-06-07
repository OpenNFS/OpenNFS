"""Compare original screen-attached precipitation-drop allocation without stubs."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
from oracle import Oracle, CAR
from unicorn.x86_const import UC_X86_REG_EAX


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable)
    native=c.CDLL(str(args.bridge.resolve()))
    native.spawnWeatherDrop.argtypes=[c.c_bool,c.c_bool,c.c_uint,c.POINTER(c.c_float),c.POINTER(c.c_float),c.POINTER(c.c_int),c.POINTER(c.c_uint),c.POINTER(c.c_float)]
    native.spawnWeatherDrop.restype=c.c_bool
    rng=random.Random(0x4dd930)
    failures=[]
    for case in range(10000):
        snow,disabled,view=bool(case%2),case%7==0,(case//2)%2
        seed=[rng.getrandbits(32) for _ in range(6)]
        state=(c.c_uint*6)(*seed)
        point=(c.c_float*3)(*[rng.uniform(-100,100) for _ in range(3)])
        transform=(c.c_float*12)(*[rng.uniform(-2,2) for _ in range(9)],*[rng.uniform(-10,10) for _ in range(3)])
        if case%11==0:
            transform=(c.c_float*12)(1,0,0,0,1,0,0,0,1,0,0,0)
            point[2]=0
        lifetimes=(c.c_int*20)(*[rng.choice([0,1,20,-1]) for _ in range(20)])
        if case%5==0: lifetimes=(c.c_int*20)(*([1]*20))
        original.cpu.mem_write(0x8c08c0,bytes(800))
        for i,value in enumerate(lifetimes):original.put(0x8c08c8+view*400+i*20,'i',value)
        original.put(CAR+4,'I',view)
        original.put(CAR+0x38,'3f',*transform[9:12])
        original.put(CAR+0x44,'9f',*transform[:9])
        original.put(0x7d36a0,'i',disabled)
        original.put(0x8ca278,'i',20)
        original.put(0x8ca27c,'i',96 if snow else 16)
        original.put(0x8ca280,'f',.3 if snow else .2)
        original.put(0x5644e0,'6I',*seed)
        original.call(0x4dd930,floating=False,stack_arguments=struct.pack('<3f',*point))
        expected_success=bool(original.cpu.reg_read(UC_X86_REG_EAX))
        expected=[]
        for i in range(20):expected.extend(struct.unpack('<ffiff',original.cpu.mem_read(0x8c08c0+view*400+i*20,20)))
        output=(c.c_float*100)()
        actual=native.spawnWeatherDrop(snow,disabled,view,point,transform,lifetimes,state,output)
        same=all(struct.pack('<f',a)==struct.pack('<f',b) for a,b in zip(expected,output))
        same_state=bytes(state)==bytes(original.cpu.mem_read(0x5644e0,24))
        if actual!=expected_success or not same or not same_state:
            failures.append(dict(case=case,success=actual==expected_success,fields=same,random=same_state))
    report=dict(executable_sha256=original.sha256,cases=10000,failed=len(failures),failures=failures[:8])
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(bool(failures))


if __name__=='__main__':
    raise SystemExit(main())
