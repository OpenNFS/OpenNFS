"""Compare complete vehicle buffers after original mirrored-AI motion (0040fa70).

The original cache-clear and cache-initialization helpers execute unchanged.
No floating-point approximation or executable code stub is used.
"""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.mirrorSimulation.argtypes=[c.c_void_p,c.c_void_p,c.c_int]
    cpp.mirrorSimulation.restype=None
    rng=random.Random(0x40fa70)
    failures=[]
    failed=0
    counts={'missing':0,'followed':0,'self':0}
    for case in range(5000):
        car=bytearray(rng.randbytes(0x1000))
        target=bytearray(rng.randbytes(0x1000))
        kind=0 if case%11==0 else 2 if case%13==0 else 1
        counts[{0:'missing',1:'followed',2:'self'}[kind]]+=1
        struct.pack_into('<I',car,0x5b0,0 if kind==0 else CAR if kind==2 else CAR+0x9000)
        for buf in [car,target]: struct.pack_into('<I',buf,0xf8,rng.randrange(2048))
        original.cpu.mem_write(CAR,bytes(car))
        original.cpu.mem_write(CAR+0x9000,bytes(target))
        original.call(0x40fa70,floating=False)
        actual=c.create_string_buffer(bytes(car)); followed=c.create_string_buffer(bytes(target))
        cpp.mirrorSimulation(actual,followed,kind)
        expected=bytes(original.cpu.mem_read(CAR,len(car)))
        expected_target=bytes(original.cpu.mem_read(CAR+0x9000,len(target)))
        if actual.raw[:len(car)]!=expected or followed.raw[:len(target)]!=expected_target:
            failed+=1
            if len(failures)<5:
                failures.append(dict(case=case,target_kind=kind,offsets=[hex(i) for i in range(len(car)) if expected[i]!=actual.raw[i]]))
    report=dict(executable_sha256=original.sha256,cases=5000,counts=counts,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__': raise SystemExit(main())
