"""Compare original stable-priority queue insertion and executable callback order."""
import argparse
import ctypes as c
import json
import random
from pathlib import Path
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EBX
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable',type=Path); ap.add_argument('bridge',type=Path); ap.add_argument('--report',type=Path,required=True)
    args=ap.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve())); cpp.scheduleTrace.argtypes=[c.POINTER(c.c_int),c.c_uint,c.c_uint,c.POINTER(c.c_uint)]; cpp.scheduleTrace.restype=c.c_uint
    rng=random.Random(0x519300); failed=0; failures=[]; tick=0; expected=[]
    # Observe the real position callback; no executable instruction is replaced.
    def observe(cpu,address,size,user): expected.append((tick<<16)|((cpu.reg_read(UC_X86_REG_EAX)-CAR)//32))
    hook=original.cpu.hook_add(UC_HOOK_CODE,observe,begin=0x4f6850,end=0x4f6850)
    for case in range(1000):
        expected=[]; count=rng.randrange(1,65); ticks=8
        queues=[CAR+0x4000,CAR+0x5000]
        for queue in queues:
            original.put(queue,'2I',65,0)
            for i in range(65): original.put(queue+8+i*16,'4I',0x7ffe,0,0,0)
        registrations=[]
        for i in range(count):
            rate=rng.randrange(2); priority=rng.choice([6,21,25,30,30,30,40,50,100]); identity=-1 if i%17==0 else i
            registrations.extend([rate,priority,identity])
            original.put(CAR+i*32+4,'B',0) # Inactive body; still execute the original callback.
            original.call(0x519300,edx=0 if identity<0 else 0x4f6850,floating=False,
                registers={UC_X86_REG_EAX:queues[rate],UC_X86_REG_ECX:priority,UC_X86_REG_EBX:CAR+i*32})
        for tick in range(ticks):
            # Queue selection/order comes from 0x0051bbe0, 0x0051bd42..0x0051bd74.
            for rate in ([0,1] if tick%2==0 else [1]):
                original.call(0x5194f0,floating=False,registers={UC_X86_REG_EAX:queues[rate]})
        data=(c.c_int*len(registrations))(*registrations); trace=(c.c_uint*(count*ticks))()
        written=cpp.scheduleTrace(data,count,ticks,trace); actual=list(trace[:written])
        if actual!=expected:
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,registrations=registrations,expected=expected,actual=actual))
    original.cpu.hook_del(hook)
    report=dict(executable_sha256=original.sha256,cases=1000,ticks_per_case=8,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2)); return int(failed!=0)

if __name__=='__main__': raise SystemExit(main())
