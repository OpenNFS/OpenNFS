"""Compare the complete original engine listener/control preparation routine."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
from oracle_handling import Oracle, SUPPORTED_SHA256, CAR
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable,SUPPORTED_SHA256)
    native=c.CDLL(str(args.bridge.resolve()))
    native.engineListener.argtypes=[c.c_int]*9+[c.POINTER(c.c_int)]
    native.engineListener.restype=None
    rng=random.Random(0x42f190)
    failed=[]
    for case in range(10000):
        volume=rng.randrange(128)
        index=rng.randrange(512)
        throttle=rng.randrange(128)
        distance=rng.choice([0,1,31,32,rng.randrange(-0x80000000,0x80000000)])
        rate=rng.randrange(-0x80000000,0x80000000)
        pan=rng.randrange(-65536,65536)
        direction=rng.randrange(-0x80000000,0x80000000)
        split,player=rng.randrange(2),rng.randrange(2)
        original.put(0x5cf390,'2I',CAR,CAR)
        original.put(0x7c4bec,'i',split)
        original.call(0x42f190,floating=False,stack_arguments=struct.pack('<4i',rate,pan,direction,player),
                      registers={UC_X86_REG_EAX:volume,UC_X86_REG_EDX:index,UC_X86_REG_EBX:throttle,
                                 UC_X86_REG_ECX:distance&0xffffffff})
        expected=tuple(original.get(CAR+offset,fmt) for offset,fmt in
                       [(4,'i'),(8,'i'),(0x16,'H'),(0xc,'H'),(0x10,'H'),(0xe,'h'),(0x12,'B')])
        actual=(c.c_int*7)()
        native.engineListener(volume,index,throttle,distance,rate,pan,direction,split,player,actual)
        if tuple(actual)!=expected: failed.append(dict(case=case,actual=list(actual),expected=expected))
    report=dict(executable_sha256=original.sha256,cases=10000,failed=len(failed),failures=failed[:20])
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report))
    return int(bool(failed))


if __name__=='__main__': raise SystemExit(main())
