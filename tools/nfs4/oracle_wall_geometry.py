"""Compare original wall boundary masks, edge normals and height eligibility."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable',type=Path); ap.add_argument('bridge',type=Path); ap.add_argument('--report',type=Path,required=True)
    args=ap.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve())); cpp.wallGeometry.argtypes=[c.POINTER(c.c_float)]; cpp.wallGeometry.restype=None
    rng=random.Random(0x45cde0); failed=0; failures=[]
    old=CAR+0x1000; new=CAR+0x1100; vertices=CAR+0x2000; point=CAR+0x2100; out=CAR+0x2200
    for case in range(12000):
        values=[rng.uniform(-10,10) for _ in range(15)]+[rng.randrange(256),rng.choice([0,0,0,2,8]),rng.choice([0,0,0,2,8]),rng.randrange(2),rng.randrange(2),rng.uniform(-12,12),rng.randrange(2),rng.choice([0,1,1,1]),rng.choice([0,1,2,4,8,15])]+[0]*5
        d=(c.c_float*29)(*values)
        original.put(vertices,'12f',*d[:12]); original.put(point,'3f',*d[12:15])
        for contact in [old,new]:
            original.put(contact+0x14,'4I',*[vertices+i*12 for i in range(4)])
            original.put(contact+0x44,'I',CAR+0x3000)
        original.put(old+0x40,'I',CAR+0x3100)
        original.put(new+0x40,'I',(CAR+0x3100 if d[18] else CAR+0x3200))
        original.put(old+0x4c,'I',int(d[16])); original.put(new+0x4c,'I',int(d[17]))
        original.call(0x4393e0,edx=old,floating=False,registers={UC_X86_REG_EAX:point,UC_X86_REG_EBX:new})
        expected=[original.cpu.reg_read(UC_X86_REG_EAX)]
        if not d[22]: original.put(new+0x40,'I',0)
        original.put(CAR+0xc,'f',d[20]); original.put(CAR+0x1a4,'H',int(d[21])); original.put(CAR+0xfc,'I',0)
        original.put(new+4,'I',1); original.put(0x5e0b7c,'8i',*([1 if d[19] else -1]+[-1]*7))
        original.put(CAR+0x3008,'B',int(d[15]))
        original.call(0x45cde0,edx=new,floating=False); expected.append(original.cpu.reg_read(UC_X86_REG_EAX))
        original.call(0x45ccf0,edx=out,floating=False,registers={UC_X86_REG_EAX:int(d[23]),UC_X86_REG_EBX:old})
        expected+=list(struct.unpack('<3f',original.cpu.mem_read(out,12)))
        cpp.wallGeometry(d); actual=list(d[24:29])
        if struct.pack('<5f',*expected)!=struct.pack('<5f',*actual):
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,inputs=values,expected=expected,actual=actual))
    report=dict(cases=12000,executable_sha256=original.sha256,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2)); return int(failed!=0)

if __name__=='__main__': raise SystemExit(main())
