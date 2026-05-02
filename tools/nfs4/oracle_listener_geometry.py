"""Compare original audio angle lookup, world-space distance and pan."""
import argparse
import ctypes as c
import json
import math
from pathlib import Path
import random
from oracle_handling import Oracle, SUPPORTED_SHA256, CAR, PERFORMANCE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EDX


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable,SUPPORTED_SHA256)
    native=c.CDLL(str(args.bridge.resolve()))
    native.listenerAngle.argtypes=[c.c_int,c.c_int]
    native.listenerAngle.restype=c.c_int
    native.listenerGeometry.argtypes=[c.POINTER(c.c_float),c.c_int,c.POINTER(c.c_int)]
    native.listenerGeometry.restype=None
    rng=random.Random(0x429350)
    failures=[]
    for case in range(10000):
        lateral=rng.randrange(-0x7fffffff,0x80000000)
        forward=rng.randrange(-0x7fffffff,0x80000000)
        if case<9: lateral,forward=[(0,0),(0,1),(1,0),(0,-1),(-1,0),(1,1),(-1,1),(1,-1),(-1,-1)][case]
        original.call(0x54af00,floating=False,registers={UC_X86_REG_EAX:lateral&0xffffffff,UC_X86_REG_EDX:forward&0xffffffff})
        expected=c.c_int(original.cpu.reg_read(UC_X86_REG_EAX)).value
        actual=native.listenerAngle(lateral,forward)
        if actual!=expected: failures.append(dict(kind='angle',case=case,actual=actual,expected=expected))
        angle=rng.uniform(-math.pi,math.pi)
        values=[rng.uniform(-2000,2000) for _ in range(3)]
        values += [math.cos(angle),0,-math.sin(angle), math.sin(angle),0,math.cos(angle)]
        values += [rng.uniform(-2000,2000) for _ in range(3)]
        if case==0: values[9:12]=values[:3]
        data=(c.c_float*12)(*values)
        original.put(CAR,'3f',*data[:3]); original.put(CAR+0xc,'3f',*data[3:6]); original.put(CAR+0x24,'3f',*data[6:9])
        original.put(PERFORMANCE,'3f',*data[9:12])
        mirrored=case%2
        original.put(0x7c4cf4,'i',mirrored)
        original.call(0x4293f0,edx=PERFORMANCE,floating=False)
        distance=c.c_int(original.cpu.reg_read(UC_X86_REG_EAX)).value
        original.call(0x429350,edx=PERFORMANCE,floating=False)
        pan=original.cpu.reg_read(UC_X86_REG_EAX)
        output=(c.c_int*2)()
        native.listenerGeometry(data,mirrored,output)
        if tuple(output)!=(distance,pan): failures.append(dict(kind='geometry',case=case,actual=list(output),expected=[distance,pan]))
    report=dict(executable_sha256=original.sha256,angle_cases=10000,geometry_cases=10000,
                failed=len(failures),failures=failures[:20])
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__=='__main__': raise SystemExit(main())
