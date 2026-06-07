"""Compare 00420d60 with only the camera's cached road-row lookup supplied."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
from oracle import Oracle, CAR
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ESP, UC_X86_REG_EIP


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable)
    native=c.CDLL(str(args.bridge.resolve()))
    native.weatherShelter.argtypes=[c.POINTER(c.c_float),c.POINTER(c.c_int),c.POINTER(c.c_byte),c.POINTER(c.c_ubyte),c.c_int,c.c_int,c.c_bool]
    native.weatherShelter.restype=c.c_bool
    row=0
    def lookup(cpu,address,size,data):
        stack=cpu.reg_read(UC_X86_REG_ESP)
        target=struct.unpack('<I',cpu.mem_read(stack,4))[0]
        cpu.reg_write(UC_X86_REG_EAX,row)
        cpu.reg_write(UC_X86_REG_ESP,stack+4)
        cpu.reg_write(UC_X86_REG_EIP,target)
    original.cpu.hook_add(UC_HOOK_CODE,lookup,begin=0x4217e0,end=0x4217e0)
    roads=CAR+0x4000
    original.put(0x5dd948,'I',roads)
    rng=random.Random(0x420d60)
    failures=[]
    for case in range(12000):
        count=rng.randint(3,128)
        row=rng.randrange(count)
        reverse=bool(case%2)
        camera=(c.c_float*6)(*[rng.uniform(-1000,1000) for _ in range(3)],*[rng.uniform(-1,1) for _ in range(3)])
        centre=(c.c_int*3)(*[rng.randint(-65536000,65536000) for _ in range(3)])
        directions=(c.c_byte*6)(*[rng.randint(-128,127) for _ in range(6)])
        if case%7==0:
            for i in range(3): camera[i]=centre[i]/65536
        if case%11==0:
            for i in range(3,6): camera[i]=0
        flags=(c.c_ubyte*count)(*[rng.choice([0,2,0x20,0x22,0x12,0x21,rng.randrange(256)]) for _ in range(count)])
        original.put(CAR+8,'3f',*camera[:3])
        original.put(CAR+0x2c,'3f',*camera[3:])
        original.put(0x5dd940,'I',count)
        original.put(0x6fd4c0,'I',reverse)
        for i in range(count): original.put(roads+i*36+14,'B',flags[i])
        original.put(roads+row*36,'3i',*centre)
        original.put(roads+row*36+24,'3b',*directions[:3])
        original.put(roads+row*36+20,'3b',*directions[3:])
        original.call(0x420d60,floating=False)
        expected=bool(original.cpu.reg_read(UC_X86_REG_EAX))
        actual=native.weatherShelter(camera,centre,directions,flags,row,count,reverse)
        if expected!=actual: failures.append(dict(case=case,expected=expected,actual=actual,row=row,reverse=reverse))
    report=dict(executable_sha256=original.sha256,cases=12000,failed=len(failures),failures=failures[:6])
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(bool(failures))


if __name__=='__main__':
    raise SystemExit(main())
