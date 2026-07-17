"""Compare original particle transformation, perspective projection and clip flags."""
import argparse
import ctypes as c
import json
import math
from pathlib import Path
import random
import struct
from oracle import Oracle, CAR
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    parser.add_argument('--game',choices=['nfs3','nfs4'],default='nfs3')
    args=parser.parse_args()
    if args.game=='nfs4':
        original=Oracle(args.executable,{'17a0f96c3bcfb94fc72d31a429ef56e14ec028e4a6ed1f692cdd8efc0b762980'})
        routine=0x454100
        viewport=[0x5b0950,0x5b0954,0x680f98,0x680f9c,0x680f94,0x680f78,0x680f7c,0x680f80,0x680f84]
    else:
        original=Oracle(args.executable)
        routine=0x4bf4c0
        viewport=[0x56009c,0x5600a0,0x5600a4,0x5600a8,0x7d34f8,0x7d34fc,0x7d350c,0x7d3504,0x7d3500]
    native=c.CDLL(str(args.bridge.resolve()))
    native.projectWeather.argtypes=[c.POINTER(c.c_float)]*3
    native.projectWeather.restype=None
    rng=random.Random(0x4bf4c0)
    failures=[]
    for case in range(10000):
        basis=[rng.uniform(-1,1) for _ in range(9)]
        translation=[rng.uniform(-100,100) for _ in range(3)]
        point=[rng.uniform(-100,100) for _ in range(3)]
        if case<64:
            basis=[1,0,0,0,1,0,0,0,1]
            translation=[0,0,0]
            point=[rng.choice([-1,0,1]),rng.choice([-1,0,1]),rng.choice([-1,0,1,2,10])]
        parameters=(c.c_float*21)(*basis,*translation,320,-240,320,240,10,0,640,0,480)
        source=(c.c_float*3)(*point)
        original.put(CAR+0x100,'9f',*parameters[:9])
        original.put(CAR+0x200,'3f',*parameters[9:12])
        original.put(CAR+0x300,'3f',*source)
        for address,value in zip(viewport,parameters[12:]): original.put(address,'f',value)
        original.call(routine,edx=CAR+0x300,floating=False,stack_arguments=struct.pack('<I',CAR+0x400),
                      registers={UC_X86_REG_EAX:1,UC_X86_REG_EBX:CAR+0x100,UC_X86_REG_ECX:CAR+0x200})
        expected=bytes(original.cpu.mem_read(CAR+0x400,16))
        flag=bytes(original.cpu.mem_read(CAR+0x414,1))[0]
        output=(c.c_float*5)()
        native.projectWeather(source,parameters,output)
        # NaNs from zero depth are compared as NaNs, without requiring an
        # implementation-specific NaN sign. Finite outputs must match bits.
        expected_values=struct.unpack('<4f',expected)
        same=all((math.isnan(a) and math.isnan(b)) or struct.pack('<f',a)==struct.pack('<f',b)
                 for a,b in zip(expected_values,output[:4]))
        if not same or flag!=output[4]:
            failures.append(dict(case=case,expected=list(expected_values)+[flag],actual=list(output)))
    report=dict(game=args.game,executable_sha256=original.sha256,cases=10000,failed=len(failures),failures=failures[:8])
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(bool(failures))


if __name__=='__main__':
    raise SystemExit(main())
