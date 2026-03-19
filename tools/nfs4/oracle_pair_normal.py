"""Compare High Stakes edge/corner contact-normal refinement."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from unicorn.x86_const import UC_X86_REG_EBX
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable',type=Path); ap.add_argument('bridge',type=Path); ap.add_argument('--report',type=Path,required=True)
    args=ap.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve())); cpp.bodyPairNormal.argtypes=[c.POINTER(c.c_float)]; cpp.bodyPairNormal.restype=None
    rng=random.Random(0x45c320); failed=0; failures=[]; branches=[0,0]
    for case in range(12000):
        values=[]
        for body in range(2):
            speed=5 if case%2 else 50
            values += [rng.uniform(-speed,speed) for _ in range(3)]+[rng.uniform(-1,1) for _ in range(9)]+[rng.uniform(.1,3) for _ in range(3)]
        values += [rng.uniform(-3,3) for _ in range(3)]+[case%2 if case%4<2 else 1-case%2]+[0]*3
        # Boundary/tie cases exercise strict threshold and axis tie precedence.
        if case%10==0:
            values[:3]=[0,0,0]; values[15:18]=[15,0,0]
            values[3:12]=values[18:27]=[1,0,0,0,1,0,0,0,1]
            values[12:15]=values[27:30]=[1,1,1]; values[30:33]=[0,0,0]
        d=(c.c_float*37)(*values)
        branches[int(max(abs(d[i]-d[15+i]) for i in range(3))>15)]+=1
        for body in range(2):
            base=CAR+body*0x1000; v=d[body*15:body*15+15]
            original.put(base+0x14,'3f',*v[:3]); original.put(base+0x34,'9f',*v[3:12]); original.put(base+0x90,'3f',*v[12:15])
        original.put(0x6813c4,'3f',*d[30:33])
        original.call(0x45c320,edx=CAR+0x1000,floating=False,registers={UC_X86_REG_EBX:int(d[33])})
        expected=list(struct.unpack('<3f',original.cpu.mem_read(0x681454,12)))
        cpp.bodyPairNormal(d); actual=list(d[34:37])
        if struct.pack('<3f',*expected)!=struct.pack('<3f',*actual):
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,inputs=values,expected=expected,actual=actual))
    report=dict(executable_sha256=original.sha256,cases=12000,branches=branches,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2)); return int(failed!=0)

if __name__=='__main__': raise SystemExit(main())
