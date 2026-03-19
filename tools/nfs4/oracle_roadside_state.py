"""Compare physical breakable-object decisions, including the exhausted animation pool."""
import argparse
import ctypes as c
import json
import random
from pathlib import Path
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable',type=Path); ap.add_argument('bridge',type=Path); ap.add_argument('--report',type=Path,required=True)
    args=ap.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve())); cpp.roadsideDecision.argtypes=[c.POINTER(c.c_float)]; cpp.roadsideDecision.restype=None
    obj=CAR+0x3000; block=CAR+0x4000
    original.put(CAR+0x134,'I',block); original.put(block+0x5ac,'I',obj); original.put(obj+14,'H',0)
    # Execute the real allocator with every slot occupied, rather than stubbing it.
    for slot in range(256): original.put(0x5cd0bc+slot*24,'I',1)
    animation=[]
    def observe(cpu,address,size,user): animation.append(cpu.reg_read(UC_X86_REG_EAX))
    original.cpu.hook_add(UC_HOOK_CODE,observe,begin=0x41e9f0,end=0x41e9f0)
    rng=random.Random(0x437ed0); failures=[]; failed=0; requests=[0,0,0,0]
    for case in range(10000):
        values=[rng.uniform(-40,40),rng.uniform(-10,10),rng.uniform(-40,40),rng.randrange(256),rng.randrange(2),rng.randrange(2),0,0]
        if case%4==0:
            values[0]=rng.choice([10.499999,10.5,10.500001,11,24.499999,24.5,24.500001,25,0]); values[2]=0; values[3]=2; values[5]=0
        d=(c.c_float*8)(*values)
        original.put(CAR+0x14,'3f',*d[:3]); original.put(CAR+0x1f8,'I',2 if d[4] else 0)
        original.put(obj+19,'B',int(d[3])); original.put(0x64f3c8,'b',-2 if d[5] else -1)
        animation.clear(); original.call(0x437ed0,edx=0,floating=False,instruction_limit=100000)
        response=original.cpu.reg_read(UC_X86_REG_EAX); response=-1 if response==0xffffffff else response
        expected=[int(original.get(0x64f3c8,'b')!=-1),response,animation[0] if animation else 0]
        requests[expected[2]]+=1
        cpp.roadsideDecision(d); actual=list(d[5:8])
        if expected!=actual:
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,inputs=values,expected=expected,actual=actual))
    report=dict(cases=10000,executable_sha256=original.sha256,requests=requests,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2)); return int(failed!=0)

if __name__=='__main__': raise SystemExit(main())
