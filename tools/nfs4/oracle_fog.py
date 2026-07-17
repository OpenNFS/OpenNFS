"""Compare High Stakes fog regions, camera lookup and distance commands."""
import argparse
import ctypes as c
import json
import random
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256, f32
from oracle import STACK, RETURN
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_EDX, UC_X86_REG_ESP, UC_X86_REG_EIP, UC_X86_REG_FPCW


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable,SUPPORTED_SHA256)
    native=c.CDLL(str(args.bridge.resolve()))
    native.fogRegionsHS.argtypes=[c.c_int,c.POINTER(c.c_int),c.c_uint,c.POINTER(c.c_int)]
    native.fogRegionsHS.restype=None
    native.fogRangeHS.argtypes=[c.c_int]; native.fogRangeHS.restype=c.c_int
    native.skyFog.argtypes=[c.c_int,c.c_float,c.c_float,c.POINTER(c.c_int)]; native.skyFog.restype=None
    rng=random.Random(0x4ca350)
    failures=[]
    original.put(CAR+4,'I',0)
    def sample(): return [rng.randrange(256) for _ in range(3)]+[rng.randrange(101)]
    for case in range(10000):
        slice=rng.randrange(200)
        fallback=sample()
        original.put(0x7c85ec,'3B',*fallback[2::-1]); original.put(0x7c85f0,'i',fallback[3])
        # Exercise both camera pointers, followed-actor indirection, and the
        # negative cached-road fallback through original 0043adc0 (no stubs).
        actor=CAR+0x400
        original.put(0x661958,'I',actor if case%2 else 0)
        original.put(0x661950,'I',actor)
        original.put(actor,'I',19 if case%3==0 else 0)
        original.put(actor+0x170,'I',0)
        original.put(0x660df0,'I',CAR+0x800)
        for target in [actor,CAR+0x800]:
            original.put(target+0xc8,'i',slice if case%2 else -1)
            original.put(target+0x78,'i',slice)
        records=[]
        count=case%6
        for i in range(count):
            start=rng.randrange(100); centre=start+rng.randrange(40); end=centre+rng.randrange(40)
            values=sample()+sample()+sample()+[start,centre,end]
            if (case+i)%3==0: values[3]=values[7]=values[11]=0
            records.extend(values)
            address=0x7c85f8+i*36
            for j in range(3):
                original.put(address+j*4,'4B',*values[j*4:j*4+3][::-1],255)
                original.put(address+12+j*4,'i',values[j*4+3])
            original.put(address+24,'3i',start,centre,end)
        original.put(0x7c85f4,'i',count)
        original.call(0x4ca350,edx=CAR+0x3000,floating=False,registers={UC_X86_REG_EBX:CAR+0x3004})
        packed=original.get(CAR+0x3000,'I')
        expected=[(packed>>16)&255,(packed>>8)&255,packed&255,original.get(CAR+0x3004,'i')]
        data=(c.c_int*(4+len(records)))(*(fallback+records)); output=(c.c_int*4)()
        native.fogRegionsHS(slice,data,count,output)
        if expected!=list(output): failures.append(dict(routine='regions',case=case,expected=expected,actual=list(output)))
    original.cpu.hook_add(UC_HOOK_CODE,lambda cpu,address,size,data: cpu.emu_stop(),begin=0x469170,end=0x469170)
    for case in range(10000):
        density=rng.choice([0,0,rng.randrange(-100,201)])
        original.put(0x8287d0,'I',1)
        cpu=original.cpu
        cpu.context_restore(original.initial_registers)
        cpu.reg_write(UC_X86_REG_ESP,STACK); cpu.reg_write(UC_X86_REG_EAX,density & 0xffffffff)
        original.put(STACK,'I',RETURN+6)
        cpu.emu_start(0x4bfb30,RETURN+6,count=100)
        if cpu.reg_read(UC_X86_REG_EIP)!=0x469170: raise RuntimeError('Missing world fog command')
        expected=cpu.reg_read(UC_X86_REG_EDX)
        if native.fogRangeHS(density)!=expected: failures.append(dict(routine='range',density=density,expected=expected))
        radius=f32(rng.uniform(100,9000)); amount=f32(rng.uniform(0,1))
        original.put(0x7c8518,'f',radius); original.put(0x7c85e8,'f',amount)
        cpu.context_restore(original.initial_registers)
        cpu.reg_write(UC_X86_REG_ESP,STACK); cpu.reg_write(UC_X86_REG_FPCW,0x7f)
        cpu.emu_start(0x4cd4a0,0x4cd4cd,count=100)
        if cpu.reg_read(UC_X86_REG_EIP)!=0x4cd4cd: raise RuntimeError('Missing sky scale boundary')
        scale=original.get(STACK-32,'i')
        cpu.context_restore(original.initial_registers)
        cpu.reg_write(UC_X86_REG_ESP,STACK); cpu.reg_write(UC_X86_REG_EAX,density & 0xffffffff); cpu.reg_write(UC_X86_REG_EDX,scale)
        original.put(STACK,'I',RETURN+6)
        cpu.emu_start(0x4bfbb0,RETURN+6,count=100)
        if cpu.reg_read(UC_X86_REG_EIP)!=0x469170: raise RuntimeError('Missing sky fog command')
        output=(c.c_int*2)(); native.skyFog(density,radius,amount,output)
        expected=[scale,cpu.reg_read(UC_X86_REG_EDX)]
        if expected!=list(output): failures.append(dict(routine='sky',case=case,expected=expected,actual=list(output)))
    report=dict(executable_sha256=original.sha256,region_cases=10000,range_cases=10000,sky_cases=10000,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps({**report,'failures':failures[:10]}))
    return bool(failures)


if __name__=='__main__': raise SystemExit(main())
