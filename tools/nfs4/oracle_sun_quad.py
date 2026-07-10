"""Compare the original sun quad up to its projection call (004cceab)."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from oracle import STACK, RETURN, SUPPORTED_SHA256 as NFS3_SHA256
from unicorn.x86_const import UC_X86_REG_EAX,UC_X86_REG_EDX,UC_X86_REG_ESP,UC_X86_REG_FPCW


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    parser.add_argument('--nfs3',action='store_true')
    args=parser.parse_args()
    original=Oracle(args.executable,NFS3_SHA256 if args.nfs3 else SUPPORTED_SHA256)
    enabled,position,radius,rotates,entry,stop=(0x55d27c,0x55d280,0x55d298,0x55d29c,0x479ed0,0x47a085) if args.nfs3 else \
        (0x7c8a78,0x7c8a7c,0x7c8a94,0x7c8a98,0x4cccf0,0x4cceab)
    native=c.CDLL(str(args.bridge.resolve()))
    native.sunQuad.argtypes=[c.POINTER(c.c_float),c.POINTER(c.c_float),c.c_bool]
    native.sunQuad.restype=c.c_bool
    rng=random.Random(0x4cccf0)
    failures=[]
    maximum_error=0.
    for case in range(4000):
        inputs=(c.c_float*7)(rng.uniform(-3000,3000),rng.uniform(-3000,3000),rng.uniform(10,3000),
                             rng.uniform(-3000,3000),rng.uniform(-3000,3000),rng.uniform(10,3000),rng.uniform(1,1000))
        original.put(CAR+0x44,'9f',1,0,0,0,1,0,0,0,1)
        original.put(enabled,'I',1)
        original.put(position,'6f',*inputs[:6])
        original.put(radius,'f',inputs[6])
        original.put(rotates,'I',case%2)
        original.cpu.context_restore(original.initial_registers)
        original.cpu.reg_write(UC_X86_REG_EAX,CAR)
        original.cpu.reg_write(UC_X86_REG_ESP,STACK)
        original.cpu.reg_write(UC_X86_REG_FPCW,0x7f)
        original.put(STACK,'I',RETURN+6)
        original.cpu.emu_start(entry,stop,count=10000)
        pointer=original.cpu.reg_read(UC_X86_REG_EDX)
        expected=struct.unpack('<12f',original.cpu.mem_read(pointer,48))
        output=(c.c_float*12)()
        assert native.sunQuad(inputs,output,bool(case%2))
        error=max(abs(a-b) for a,b in zip(expected,output))
        maximum_error=max(maximum_error,error)
        if error>.002: failures.append(dict(case=case,error=error))
    report=dict(cases=4000,maximum_position_error=maximum_error,failures=failures)
    args.report.write_text(json.dumps(report,indent=2))
    print(json.dumps(report,indent=2))
    return bool(failures)


if __name__=='__main__': raise SystemExit(main())
