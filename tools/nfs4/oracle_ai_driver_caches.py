"""Compare the original active-car cache update, stopping before lap and ranking work."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EIP
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from oracle import RETURN


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path); parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.aiDriverCaches.argtypes=[c.POINTER(c.c_ubyte),c.POINTER(c.c_float)]; cpp.aiDriverCaches.restype=None
    original.put(0x64f1a4,'I',CAR+0x3000); original.put(0x661a60,'I',1); original.put(0x661a88,'I',CAR)
    original.put(0x5ccf50,'80f',0,*[1/(i*.25) for i in range(1,80)])
    original.cpu.hook_add(UC_HOOK_CODE,lambda cpu,address,size,data: (cpu.reg_write(UC_X86_REG_EIP,RETURN+6),cpu.emu_stop()),begin=0x44e28e,end=0x44e28e)
    rng=random.Random(0x44e150); failed=0; failures=[]
    for case in range(10000):
        raw=bytearray(0x900); raw[4]=1
        def put(offset,values): struct.pack_into('<'+str(len(values))+'f',raw,offset,*values)
        put(8,[rng.uniform(-100,100) for _ in range(6)])
        put(0x90,[rng.uniform(.1,5) for _ in range(3)])
        for offset in [0x34,0xa4,0x148]: put(offset,[rng.uniform(-1,1) for _ in range(9)])
        if case%20==0: put(0x160,[rng.choice([-1,0,1]),0,rng.choice([-1,0,1])])
        road=(c.c_float*9)(*[rng.uniform(-100,100) for _ in range(3)],*[rng.uniform(-1,1) for _ in range(3)],rng.uniform(.25,19),rng.uniform(.25,19),case%2)
        original.cpu.mem_write(CAR,bytes(raw)); original.put(CAR+0x3000,'3f',*road[:3]); original.put(CAR+0x3018,'3f',*road[3:6])
        original.put(CAR+0x3038,'2f',*road[6:8]); original.put(0x7c4cf0,'i',int(road[8]))
        original.call(0x44e150,floating=False)
        expected=bytes(original.cpu.mem_read(CAR,len(raw)))
        actual=(c.c_ubyte*len(raw)).from_buffer_copy(raw); cpp.aiDriverCaches(actual,road)
        if bytes(actual)!=expected:
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,offsets=[hex(i) for i in range(len(raw)) if actual[i]!=expected[i]],expected_heading=struct.unpack_from('<i',expected,0x208)[0],actual_heading=struct.unpack_from('<i',actual,0x208)[0]))
    report=dict(executable_sha256=original.sha256,cases=10000,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__': raise SystemExit(main())
