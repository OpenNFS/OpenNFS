"""Compare original lane quantization and reversed availability-bit lookup."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from unicorn.x86_const import UC_X86_REG_EAX


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path);parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args();original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.roadLane.argtypes=[c.c_float]*3;cpp.roadLane.restype=c.c_int
    cpp.roadLaneAvailable.argtypes=[c.c_uint,c.c_int];cpp.roadLaneAvailable.restype=c.c_int
    cpp.roadLaneOffset.argtypes=[c.POINTER(c.c_float)];cpp.roadLaneOffset.restype=c.c_float
    original.put(0x64f1a4,'I',CAR)
    original.put(0x5ccf50,'80f',0,*[1/(i*.25) for i in range(1,80)])
    rng=random.Random(0x41cce0);failed=0;failures=[]
    for case in range(10000):
        widths=[c.c_float(rng.uniform(0,19.8)).value for _ in range(2)]
        offset=c.c_float(rng.uniform(-100,100)).value
        if case%4==0:
            widths=[rng.randrange(80)*.25 for _ in range(2)]
            offset=rng.choice([-1,1])*widths[case%2]*rng.choice([0,.5,1,1.5,2,2.5,6.5])
        original.put(CAR+0x38,'2f',*widths)
        original.call(0x41cce0,floating=False,registers={UC_X86_REG_EAX:0},stack_arguments=struct.pack('<f',offset))
        expected=original.cpu.reg_read(UC_X86_REG_EAX)
        actual=cpp.roadLane(*widths,offset)
        mask=rng.randrange(65536);lane=rng.randrange(-30,31)
        original.put(CAR+0x4c,'I',mask)
        original.call(0x41cc00,edx=lane,floating=False,registers={UC_X86_REG_EAX:0})
        expected_available=bool(original.cpu.reg_read(UC_X86_REG_EAX))
        actual_available=bool(cpp.roadLaneAvailable(mask,lane))
        lane=rng.randrange(16)
        offset_data=(c.c_float*8)(*widths,rng.randrange(7),rng.randrange(7),rng.uniform(0,60),rng.uniform(0,60),lane,rng.choice([0,2,5]))
        original.put(CAR+0x44,'2i',int(offset_data[2]),int(offset_data[3]))
        original.put(CAR+0x30,'2f',*offset_data[4:6])
        original.call(0x41e0d0,registers={UC_X86_REG_EAX:lane},stack_arguments=struct.pack('<f',offset_data[7]))
        expected_offset=original.get(0x20000100)
        actual_offset=cpp.roadLaneOffset(offset_data)
        if expected!=actual or expected_available!=actual_available or struct.pack('<f',expected_offset)!=struct.pack('<f',actual_offset):
            failed+=1
            if len(failures)<5:failures.append(dict(case=case,widths=widths,offset=offset,expected=expected,actual=actual,
                mask=mask,lane=lane,expected_available=expected_available,actual_available=actual_available,
                offset_data=list(offset_data),expected_offset=expected_offset,actual_offset=actual_offset))
    report=dict(executable_sha256=original.sha256,cases=10000,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__':raise SystemExit(main())
