"""Compare the ordered High Stakes two-body contact sample search."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from unicorn.x86_const import UC_X86_REG_EAX
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable',type=Path); ap.add_argument('bridge',type=Path); ap.add_argument('--report',type=Path,required=True)
    args=ap.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve())); cpp.bodyPairContact.argtypes=[c.POINTER(c.c_float)]; cpp.bodyPairContact.restype=None
    rng=random.Random(0x45bc80); failed=0; failures=[]; kinds=[0]*5
    for case in range(16000):
        values=[]
        for body in range(2): values += [rng.uniform(-10,10) for _ in range(3)]+[rng.uniform(-1,1) for _ in range(9)]+[rng.uniform(.1,3) for _ in range(3)]
        values += [rng.uniform(-4,4) for _ in range(18)]+[rng.uniform(-6,6) for _ in range(6)]+[rng.uniform(-1,1) for _ in range(9)]+[0]
        d=(c.c_float*64)(*values)
        for body in range(2):
            base=CAR+body*0x1000; v=d[body*15:body*15+15]
            original.put(base+8,'3f',*v[:3]); original.put(base+0x34,'9f',*v[3:12]); original.put(base+0x90,'3f',*v[12:15])
        original.put(0x6813f4,'9f',*d[30:39])
        # The reverse-direction matrix is stored transposed by the executable.
        m=d[39:48]; original.put(0x681418,'9f',*[m[i] for i in [0,3,6,1,4,7,2,5,8]])
        original.put(0x68143c,'6f',*d[48:54]); original.put(0x6813c4,'3f',*d[54:57]); original.put(0x681454,'6f',*d[57:63])
        original.call(0x45bc80,edx=CAR+0x1000,floating=False)
        kind=original.cpu.reg_read(UC_X86_REG_EAX); kinds[kind]+=1
        expected=list(struct.unpack('<3f',original.cpu.mem_read(0x6813c4,12)))+list(struct.unpack('<6f',original.cpu.mem_read(0x681454,24)))+[kind]
        cpp.bodyPairContact(d); actual=list(d[54:64])
        if struct.pack('<10f',*expected)!=struct.pack('<10f',*actual):
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,inputs=values,expected=expected,actual=actual))
    report=dict(executable_sha256=original.sha256,cases=16000,kinds=kinds,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2)); return int(failed!=0)

if __name__=='__main__': raise SystemExit(main())
