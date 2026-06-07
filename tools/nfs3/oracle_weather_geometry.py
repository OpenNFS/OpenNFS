"""Compare visible rain/snow geometry, supplying projection and allocation only."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
from oracle import Oracle, CAR
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ESI, UC_X86_REG_ESP, UC_X86_REG_EIP


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable)
    native=c.CDLL(str(args.bridge.resolve()))
    native.weatherGeometry.argtypes=[c.c_bool,c.POINTER(c.c_float),c.POINTER(c.c_float),c.POINTER(c.c_float)]
    native.weatherGeometry.restype=None
    arena=CAR+0x4000
    def hook(cpu,address,size,data):
        stack=cpu.reg_read(UC_X86_REG_ESP)
        target=struct.unpack('<I',cpu.mem_read(stack,4))[0]
        extra=0
        if address==0x4bbe40:
            cpu.mem_write(cpu.reg_read(UC_X86_REG_EAX),struct.pack('<I',arena))
            cpu.reg_write(UC_X86_REG_EAX,1)
        elif address==0x4bf4c0: extra=4
        cpu.reg_write(UC_X86_REG_ESP,stack+4+extra)
        cpu.reg_write(UC_X86_REG_EIP,target)
    for address in [0x4bbe40,0x4bbde0,0x4bbe70,0x4bf4c0]:
        original.cpu.hook_add(UC_HOOK_CODE,hook,begin=address,end=address)
    original.put(CAR+4,'I',0)
    original.put(0x7a3a58,'I',0)
    for a,v in [(0x7d34f8,10),(0x7d34fc,0),(0x7d350c,640),(0x7d3504,0),(0x7d3500,480)]:original.put(a,'f',v)
    rng=random.Random(0x4de700)
    failures=[]
    for case in range(2000):
        snow=bool(case%2)
        depth=rng.uniform(3,20 if snow else 25)
        point=(c.c_float*4)(rng.uniform(0,640),rng.uniform(0,480),depth,1/depth)
        previous=(c.c_float*3)(rng.uniform(-100,740),rng.uniform(-100,580),case%3!=0)
        original.put(0x8ba4c0,'4f',*point)
        original.put(0x8ba4d4,'B',0)
        original.put(0x8c0be8,'ffBB',previous[0],previous[1],0,int(previous[2]))
        original.put(0x8ca238,'I',200 if snow else 126)
        original.put(0x8ca230,'f',6 if snow else 3)
        original.put(0x8ca24c,'i',20 if snow else 25)
        original.put(0x8ca250,'f',1/(20 if snow else 25))
        original.cpu.mem_write(arena,bytes(256))
        original.call(0x4de070 if snow else 0x4de700,edx=1,floating=False,
                      registers={UC_X86_REG_EBX:CAR+0x200,UC_X86_REG_ESI:CAR+0x300})
        output=(c.c_float*20)()
        native.weatherGeometry(snow,point,previous,output)
        expected=[]
        for vertex in range(4 if snow else 3):
            addr=arena+32+vertex*32
            expected.extend(struct.unpack('<4f',original.cpu.mem_read(addr,16)))
            expected.append(bytes(original.cpu.mem_read(addr+20,1))[0])
        same=all(struct.pack('<f',a)==struct.pack('<f',b) for a,b in zip(expected,output))
        if not snow:
            x,y,_,valid=struct.unpack('<ffBB',original.cpu.mem_read(0x8c0be8,10))
            same &= tuple(previous)==(x,y,valid)
        if not same:failures.append(dict(case=case,snow=snow,expected=expected,actual=list(output)[:len(expected)]))
    report=dict(executable_sha256=original.sha256,cases=2000,failed=len(failures),supplied='projected points and render arena; depth >=3 excludes screen-drop allocation/respawn',failures=failures[:4])
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(bool(failures))


if __name__=='__main__':
    raise SystemExit(main())
