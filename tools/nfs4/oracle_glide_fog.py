"""Execute HS Glide state 14 through table generation, stopping at upload."""
import argparse
import ctypes as c
import json
from pathlib import Path
from oracle_handling import Oracle, CAR
from oracle import STACK, RETURN
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_EIP, UC_X86_REG_FPCW


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('driver',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.driver,{'77b7d9d18f1b57a28ea848a06c7e4b14a6f186d61d5565c183ebc328810bf895'})
    native=c.CDLL(str(args.bridge.resolve()))
    native.glideFogHS.argtypes=[c.c_int,c.POINTER(c.c_ubyte)]; native.glideFogHS.restype=None
    original.cpu.hook_add(UC_HOOK_CODE,lambda cpu,address,size,data: cpu.emu_stop(),begin=0x600028b0,end=0x600028b0)
    ranges=list(range(0,28001,5))+[4094,4095,4096,4097]
    failures=[]
    for distance in ranges:
        original.put(0x60017bdc,'I',4 if distance%2 else 0) # Explicit/default exponential mode.
        cpu=original.cpu
        cpu.context_restore(original.initial_registers)
        cpu.reg_write(UC_X86_REG_ESP,STACK); cpu.reg_write(UC_X86_REG_FPCW,0x7f)
        original.put(STACK,'3I',RETURN+6,14,distance)
        cpu.emu_start(0x60002950,RETURN+6,count=100000)
        if cpu.reg_read(UC_X86_REG_EIP)!=0x600028b0: raise RuntimeError('Did not reach table upload')
        pointer=original.get(cpu.reg_read(UC_X86_REG_ESP)+4,'I')
        expected=list(cpu.mem_read(pointer,64))
        output=(c.c_ubyte*64)(); native.glideFogHS(distance,output)
        if expected!=list(output): failures.append(dict(range=distance,expected=expected,actual=list(output)))
    report=dict(driver_sha256=original.sha256,tables=len(ranges),entries=len(ranges)*64,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps({**report,'failures':failures[:3]}))
    return bool(failures)


if __name__=='__main__': raise SystemExit(main())
