"""Compare the original ordered recovery search up to the body-placement call.

All candidate queries execute normally. Execution stops at 0x004f4590 and
compares its row, local offset and direction; body placement is a separate stage.
"""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle,CAR,SUPPORTED_SHA256
from oracle_query import make_scene
from oracle import STACK,RETURN
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_EDX,UC_X86_REG_ESP,UC_X86_REG_FPCW,UC_X86_REG_EIP


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path);parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args();original=Oracle(args.executable,SUPPORTED_SHA256)
    rows,bounds,polygons,vertices,polygon_memory=make_scene(original)
    cpp=c.CDLL(str(args.bridge.resolve()));cpp.resetSearch.argtypes=[c.POINTER(c.c_float)]*5;cpp.resetSearch.restype=None
    original.put(0x5ccf50,'80f',0,*[1/(i*.25) for i in range(1,80)])
    original.put(0x661a60,'I',3);original.put(0x5e05b0,'I',0)
    original.put(0x5cd098,'I',CAR+0x2800)
    original.put(CAR+0x218,'I',CAR+0x1000);original.put(CAR+0x1014,'I',17)
    fallback=[False]
    def placement(cpu,address,size,user):cpu.emu_stop()
    def mark_fallback(cpu,address,size,user):fallback[0]=True
    original.cpu.hook_add(UC_HOOK_CODE,placement,begin=0x4f4590,end=0x4f4590)
    original.cpu.hook_add(UC_HOOK_CODE,mark_fallback,begin=0x448e30,end=0x448e30)
    rng=random.Random(0x448c20);failed=fallbacks=0;failures=[]
    for case in range(3000):
        row=rng.randrange(24);reverse=rng.randrange(2)
        special=case%3==0;model_matches=case%4!=0;flip=case%2==0
        reverse_placement=reverse ^ (special and model_matches and flip)
        fallback_offset=c.c_float(rng.uniform(-10,10)).value
        fallback_disabled=case%4==0
        values=[row,reverse,reverse_placement,0,rng.uniform(-3,3),rng.uniform(-12,12),0 if fallback_disabled else fallback_offset,0]
        values += [value for i in range(3) for value in [rng.choice([0,23,row,(row+1)%24,rng.randrange(24)]),rng.randrange(14),rng.randrange(2),int(i==0 and case%2==0)]]
        data=(c.c_float*20)(*values);lanes=(c.c_float*120)()
        for r in range(24):
            metadata=[rng.uniform(2,6),rng.uniform(2,6),rng.randrange(6),rng.randrange(6),rng.choice([65535,rng.randrange(65536)]) if case%5 else 0]
            lanes[r*5:r*5+5]=metadata
            original.put(CAR+0x3000+r*0x54+0xc,'9f',0,1,0,0,0,1,1,0,0)
            original.put(CAR+0x3000+r*0x54+0x38,'2f',*lanes[r*5:r*5+2])
            original.put(CAR+0x3000+r*0x54+0x44,'3I',*[int(v) for v in lanes[r*5+2:r*5+5]])
            original.put(CAR+0x2800+r*4,'f',fallback_offset)
        for p in range(96):
            flags=rng.choice([1,1,1,0,14,65,129,33]);normal_y=rng.choice([32767,32767,26214,26215,20000])
            original.put(CAR+0x7000+p*24+8,'B',flags);original.put(CAR+0x7000+p*24+14,'h',normal_y)
            polygons[p*23+13]=normal_y/32768;polygons[p*23+22]=flags
        for i in range(3):
            address=CAR if data[11+i*4] else CAR+0x9000+i*0x1000
            original.put(0x661a88+i*4,'I',address)
            original.put(address+0xf8,'I',int(data[8+i*4]));original.put(address+0x5c4,'i',int(data[9+i*4]));original.put(address+4,'B',int(data[10+i*4]))
        original.put(0x676148,'3f',*data[3:6]);original.put(0x7c4cf0,'I',reverse)
        original.put(0x7c4bf4,'I',2 if special else 0);original.put(0x689fbc,'I',17 if model_matches else 18)
        original.put(CAR+0x554,'I',0 if flip else 1);original.put(0x5ccf3c,'I',int(fallback_disabled))
        original.cpu.context_restore(original.initial_registers)
        for register,value in [(UC_X86_REG_EAX,CAR),(UC_X86_REG_EDX,row),(UC_X86_REG_ESP,STACK),(UC_X86_REG_FPCW,0x7f)]:original.cpu.reg_write(register,value)
        original.put(STACK,'I',RETURN+6);fallback[0]=False
        original.cpu.emu_start(0x448c20,RETURN+6,count=2000000)
        if original.cpu.reg_read(UC_X86_REG_EIP)!=0x4f4590:raise RuntimeError('Search did not reach placement boundary')
        expected=[original.cpu.reg_read(UC_X86_REG_EDX),original.cpu.reg_read(UC_X86_REG_ECX)]
        expected+=list(struct.unpack('<3f',original.cpu.mem_read(original.cpu.reg_read(UC_X86_REG_EBX),12)))+[fallback[0]]
        cpp.resetSearch(data,rows,bounds,polygons,lanes)
        actual=[data[0],data[2],*data[3:6],data[7]];fallbacks+=fallback[0]
        if struct.pack('<6f',*expected)!=struct.pack('<6f',*actual):
            failed+=1
            if len(failures)<5:failures.append(dict(case=case,inputs=values,expected=expected,actual=actual))
    report=dict(executable_sha256=original.sha256,cases=3000,fallbacks=fallbacks,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__':raise SystemExit(main())
