"""Compare the original animated-object sampler, including interpolation and matrix conversion."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable',type=Path); ap.add_argument('bridge',type=Path)
    ap.add_argument('--report',type=Path,required=True)
    args=ap.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.sampleAnimation.argtypes=[c.POINTER(c.c_int),c.c_uint,c.c_uint,c.c_int,c.c_int,c.POINTER(c.c_float)]
    cpp.sampleAnimation.restype=c.c_int
    rng=random.Random(0x41ec50); failed=0; failures=[]
    for case in range(10000):
        count=rng.randrange(2,25); delay=rng.choice([0,1,2,6,24,400,401,65535]); tick=rng.randrange(10000); one_shot=case%2
        frames=[]
        original.put(CAR,'HHHH',0,0,count,delay)
        for frame in range(count):
            values=[rng.randrange(-2000000000,2000000000) for _ in range(3)]+[rng.randrange(-32768,32768) for _ in range(4)]
            frames+=values; original.put(CAR+8+20*frame,'3i4h',*values)
        out=(c.c_float*12)(*[rng.uniform(-10,10) for _ in range(12)])
        original.put(CAR+0x2000,'12f',*out)
        original.call(0x41ec50,edx=2 if one_shot else 1,floating=False,
            registers={UC_X86_REG_EBX:tick,UC_X86_REG_ECX:CAR+0x2000},stack_arguments=struct.pack('<I',CAR+0x200c))
        expected=bytes(original.cpu.mem_read(CAR+0x2000,48)); expected_result=original.cpu.reg_read(UC_X86_REG_EAX)
        result=cpp.sampleAnimation((c.c_int*len(frames))(*frames),count,delay,tick,one_shot,out)
        if expected!=bytes(out) or result!=expected_result:
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,delay=delay,tick=tick,one_shot=one_shot,
                expected=list(struct.unpack('<12f',expected)),actual=list(out),expected_result=expected_result,result=result))
    report=dict(executable_sha256=original.sha256,cases=10000,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__': raise SystemExit(main())
