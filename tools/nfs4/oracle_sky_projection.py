"""Compare horizon strip geometry with the original High Stakes executable."""
import argparse
import ctypes as c
import json
import math
from pathlib import Path
import random
import struct
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable,SUPPORTED_SHA256)
    native=c.CDLL(str(args.bridge.resolve()))
    native.projectHorizon.argtypes=[c.POINTER(c.c_float),c.POINTER(c.c_float)]
    native.projectHorizon.restype=None
    # These vectors are initialized in the executable image, not substituted
    # implementations of the original routines called by 004ca730.
    assert struct.unpack('<3f',original.cpu.mem_read(0x5ba2d8,12))==(0,1,0)
    assert struct.unpack('<3f',original.cpu.mem_read(0x5ba2e4,12))==(0,0,1)
    rng=random.Random(0x4ca730)
    failures=[]
    failed=0
    maximum_position_error=maximum_phase_error=0
    for case in range(10000):
        yaw=rng.uniform(-math.pi,math.pi)
        pitch=rng.uniform(-1.5,1.5)
        inputs=(c.c_float*7)(math.sin(yaw)*math.cos(pitch),math.sin(pitch),
                             math.cos(yaw)*math.cos(pitch),rng.uniform(100,4000),
                             rng.uniform(-2,2),rng.uniform(-2000,500),rng.uniform(1,2000))
        original.put(CAR+0x14,'9f',1,0,0,0,1,0,*inputs[:3])
        original.put(0x7c8518,'f',inputs[3])
        original.put(0x7c857c,'f',inputs[4])
        original.call(0x4ca730,floating=False,
                      stack_arguments=struct.pack('<ffII',inputs[5],inputs[6],CAR+0x3000,CAR+0x4000))
        expected=struct.unpack('<9f',original.cpu.mem_read(CAR+0x3000,36))+(original.get(CAR+0x4000),)
        actual=(c.c_float*10)()
        native.projectHorizon(inputs,actual)
        position_error=max(abs(expected[i]-actual[i]) for i in range(9))
        phase_error=abs(expected[9]-actual[9])
        phase_error=min(phase_error,abs(1-phase_error))
        maximum_position_error=max(maximum_position_error,position_error)
        maximum_phase_error=max(maximum_phase_error,phase_error)
        # Rendering tolerance, not a bit-exact physics claim: the original x87
        # trig and normalization differ from host libm/SSE rounding.
        if position_error>inputs[3]*0.000002 or phase_error>0.000001:
            failed+=1
            if len(failures)<8:
                failures.append(dict(case=case,inputs=list(inputs),expected=expected,actual=list(actual)))
    report=dict(executable_sha256=original.sha256,cases=10000,failed=failed,
                maximum_position_error=maximum_position_error,maximum_phase_error=maximum_phase_error,
                failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__':
    raise SystemExit(main())
