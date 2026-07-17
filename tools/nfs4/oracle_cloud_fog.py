"""Compare HS cloud fog policy with the original polygon-flag setup."""
import argparse
import ctypes as c
import json
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from oracle import STACK, RETURN
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBP, UC_X86_REG_ESP, UC_X86_REG_EIP


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable,SUPPORTED_SHA256)
    native=c.CDLL(str(args.bridge.resolve()))
    native.cloudFogHS.argtypes=[c.c_int,c.c_bool,c.c_bool]
    native.cloudFogHS.restype=c.c_bool
    failures=[]; cases=0
    for mode in range(3):
        for supported in [0,1,2,-1]:
            for track_fog in [0,1,2,-1]:
                for cloud_type in [1,2]:
                    original.put(0x7c3d30,'i',mode)
                    original.put(0x8287d4,'i',supported)
                    original.put(0x7c8590,'i',track_fog)
                    original.put(0x7c8580,'i',cloud_type)
                    cpu=original.cpu
                    cpu.context_restore(original.initial_registers)
                    cpu.reg_write(UC_X86_REG_EAX,CAR)
                    cpu.reg_write(UC_X86_REG_ESP,STACK)
                    original.put(STACK,'I',RETURN+6)
                    # Includes original 00442760. Stop before geometry setup;
                    # no calls or instructions are replaced.
                    cpu.emu_start(0x4ce1a0,0x4ce1f4,count=100)
                    if cpu.reg_read(UC_X86_REG_EIP)!=0x4ce1f4:
                        raise RuntimeError('Cloud setup did not reach geometry boundary')
                    flags=original.get(cpu.reg_read(UC_X86_REG_EBP)-0x30,'I')
                    effective=cpu.reg_read(UC_X86_REG_EAX)
                    expected=effective!=0 and (flags & 8)==0
                    actual=native.cloudFogHS(mode,supported!=0,track_fog!=0)
                    cases+=1
                    if expected!=actual:
                        failures.append(dict(mode=mode,supported=supported,track_fog=track_fog,
                                             cloud_type=cloud_type,flags=flags,expected=expected,actual=actual))
    report=dict(executable_sha256=original.sha256,cases=cases,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report))
    return bool(failures)


if __name__=='__main__': raise SystemExit(main())
