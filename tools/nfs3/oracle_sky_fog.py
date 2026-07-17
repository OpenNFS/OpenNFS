"""Compare NFS3's sky fog scale and scaled driver range before external dispatch."""
import argparse
import ctypes as c
import json
import random
from pathlib import Path
from oracle import Oracle, CAR, STACK, RETURN, f32
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EDX, UC_X86_REG_EDI, UC_X86_REG_ESP, UC_X86_REG_EIP, UC_X86_REG_FPCW


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable,{'07e987193ebeb4b30ac3912f90d8b98f2a34b37632dbad232ecfcea12fdb7c0a'})
    native=c.CDLL(str(args.bridge.resolve()))
    native.skyFog.argtypes=[c.c_int,c.c_float,c.c_float,c.POINTER(c.c_int)]
    native.skyFog.restype=None
    rng=random.Random(0x47a880)
    cases=[(d,1500.,f32(p*.01)) for d in [0,5,50,100] for p in range(1,101)]
    cases += [(rng.randrange(-100,201),f32(rng.uniform(100,9000)),f32(rng.uniform(.01,1))) for _ in range(10000)]
    original.cpu.hook_add(UC_HOOK_CODE,lambda cpu,address,size,data: cpu.emu_stop(),begin=0x431900,end=0x431900)
    failures=[]
    for density,radius,amount in cases:
        cpu=original.cpu
        cpu.context_restore(original.initial_registers)
        cpu.reg_write(UC_X86_REG_ESP,STACK)
        cpu.reg_write(UC_X86_REG_EAX,CAR)
        cpu.reg_write(UC_X86_REG_FPCW,0x7f)
        original.put(0x55d268,'f',amount)
        original.put(0x55d1c8,'f',radius)
        cpu.emu_start(0x47a880,0x47a8ae,count=100)
        if cpu.reg_read(UC_X86_REG_EIP)!=0x47a8ae: raise RuntimeError('Sky scale did not reach boundary')
        scale=cpu.reg_read(UC_X86_REG_EDI)
        cpu.context_restore(original.initial_registers)
        cpu.reg_write(UC_X86_REG_ESP,STACK)
        cpu.reg_write(UC_X86_REG_EAX,density & 0xffffffff)
        cpu.reg_write(UC_X86_REG_EDX,scale)
        original.put(STACK,'I',RETURN+6)
        original.put(0x7a3a64,'I',1)
        cpu.emu_start(0x470b20,RETURN+6,count=100)
        if cpu.reg_read(UC_X86_REG_EIP)!=0x431900: raise RuntimeError('Scaled fog did not reach driver boundary')
        expected=[scale,cpu.reg_read(UC_X86_REG_EDX)]
        output=(c.c_int*2)()
        native.skyFog(density,radius,amount,output)
        if expected!=list(output): failures.append(dict(input=[density,radius,amount],expected=expected,actual=list(output)))
    report=dict(executable_sha256=original.sha256,cases=len(cases),failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report))
    return bool(failures)


if __name__=='__main__': raise SystemExit(main())
