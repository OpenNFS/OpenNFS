"""Compare HS visible rain/snow geometry with supplied projection and render arena."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ESI, UC_X86_REG_ESP, UC_X86_REG_EIP


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable,SUPPORTED_SHA256)
    native=c.CDLL(str(args.bridge.resolve()))
    native.weatherGeometry.argtypes=[c.c_bool,c.POINTER(c.c_float),c.POINTER(c.c_float),c.POINTER(c.c_float)]
    native.weatherGeometry.restype=None
    arena=CAR+0x4000
    def hook(cpu,address,size,data):
        stack=cpu.reg_read(UC_X86_REG_ESP)
        target=struct.unpack('<I',cpu.mem_read(stack,4))[0]
        cpu.reg_write(UC_X86_REG_ESP,stack+4)
        cpu.reg_write(UC_X86_REG_EIP,target)
    original.cpu.hook_add(UC_HOOK_CODE,hook,begin=0x454100,end=0x454100)
    original.put(CAR+4,'I',0)
    for a,v in [(0x680f94,10),(0x680f78,0),(0x680f7c,640),(0x680f80,0),(0x680f84,480)]:original.put(a,'f',v)
    rng=random.Random(0x4de700)
    failures=[]
    for case in range(2000):
        snow=bool(case%2)
        depth=rng.uniform(3,20 if snow else 25)
        point=(c.c_float*4)(rng.uniform(0,640),rng.uniform(0,480),depth,1/depth)
        previous=(c.c_float*3)(rng.uniform(-100,740),rng.uniform(-100,580),case%3!=0)
        original.put(0x8bb248,'4f',*point)
        original.put(0x8bb25c,'B',0)
        original.put(0x8b1c48,'ffBB',previous[0],previous[1],0,int(previous[2]))
        original.put(0x8b1bd8,'I',200 if snow else 126)
        original.put(0x8b1bd0,'f',6 if snow else 3)
        original.put(0x8b1bec,'f',20 if snow else 25)
        original.put(0x8b1bf0,'f',1/(20 if snow else 25))
        original.cpu.mem_write(arena,bytes(256))
        original.put(0x828fd0,'I',arena); original.put(0x828fd4,'I',4096); original.put(0x828fd8,'I',arena)
        original.call(0x543ba0 if snow else 0x544280,edx=1,floating=False,
                      registers={UC_X86_REG_EBX:CAR+0x200,UC_X86_REG_ESI:CAR+0x300})
        output=(c.c_float*20)()
        native.weatherGeometry(snow,point,previous,output)
        expected=[]
        for vertex in range(4 if snow else 3):
            addr=arena+64+vertex*32
            expected.extend(struct.unpack('<4f',original.cpu.mem_read(addr,16)))
            expected.append(bytes(original.cpu.mem_read(addr+20,1))[0])
        same=all(struct.pack('<f',a)==struct.pack('<f',b) for a,b in zip(expected,output))
        if not snow:
            x,y,_,valid=struct.unpack('<ffBB',original.cpu.mem_read(0x8b1c48,10))
            same &= tuple(previous)==(x,y,valid)
        if not same:failures.append(dict(case=case,snow=snow,expected=expected,actual=list(output)[:len(expected)]))
    report=dict(executable_sha256=original.sha256,cases=2000,failed=len(failures),supplied='projected points and render arena; depth >=3 excludes screen-drop allocation/respawn',failures=failures[:4])
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(bool(failures))


if __name__=='__main__':
    raise SystemExit(main())
