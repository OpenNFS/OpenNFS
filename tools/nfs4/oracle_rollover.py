"""Compare rollover countdown and damping up to the original reset-search boundary.

Execution stops at 0x00448e60 if requested. No reset callee is stubbed or claimed
validated by this oracle; the caller's decision and pre-call state are compared.
"""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from oracle import STACK, RETURN
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ESP, UC_X86_REG_FPCW, UC_X86_REG_EIP


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.rolloverRecovery.argtypes=[c.POINTER(c.c_float)]
    cpp.rolloverRecovery.restype=c.c_int
    reached=[False]
    def reset_boundary(cpu,address,size,user):
        reached[0]=True
        cpu.emu_stop()
    original.cpu.hook_add(UC_HOOK_CODE,reset_boundary,begin=0x448e60,end=0x448e60)
    original.put(0x676120,'2i',700,175)
    rng=random.Random(0x449160)
    failures=[]; failed=requests=0
    for case in range(10000):
        values=[rng.choice([-1,0,1,2,3,8,9,10,12,175,700])]
        values += [rng.uniform(-4,4) for _ in range(3)]
        values += [rng.choice([-.0,.0,.1,.5,.75,.9,1,rng.uniform(-1,1)]),rng.uniform(-2,7)]
        values += [rng.uniform(-.8,.8),rng.uniform(0,2)]
        values += [rng.randrange(2),rng.randrange(2),rng.choice([0,1,14,3]),rng.choice([0,1,14,3])]
        values += [rng.choice([0,0,0,1,50]),rng.choice([0,200,201,255])]
        values += [rng.randrange(2) for _ in range(4)]
        data=(c.c_float*18)(*values)
        original.put(CAR+0x900,'i',int(data[0]))
        original.put(CAR+0x58,'3f',*data[1:4])
        original.put(CAR+0x80,'f',data[4]);original.put(CAR+0xdc,'f',data[5])
        original.put(CAR+0x18,'f',data[6]);original.put(CAR+0x19c,'f',data[7])
        flags=(4 if data[8] else 0)|(0x200 if data[14] else 0)|(0x10 if data[15] else 0)|(2 if data[16] else 0)
        original.put(CAR+0x1f8,'I',flags)
        original.put(CAR+0x138,'I',CAR+0x2000 if data[9] else 0)
        original.put(CAR+0x13c,'I',CAR+0x2100)
        original.put(CAR+0x2108,'B',int(data[10]))
        original.put(CAR+0x1d8,'I',int(data[11]))
        original.put(CAR+0x1a4,'H',int(data[12]));original.put(CAR+0x44c,'B',int(data[13]))
        original.put(CAR+0x800,'I',1);original.put(CAR+0x5a8,'B',1)
        original.put(0x7c4ccc,'I',int(data[17]))
        original.cpu.context_restore(original.initial_registers)
        original.cpu.reg_write(UC_X86_REG_EAX,CAR)
        original.cpu.reg_write(UC_X86_REG_ESP,STACK)
        original.cpu.reg_write(UC_X86_REG_FPCW,0x007f)
        original.put(STACK,'I',RETURN+6)
        reached[0]=False
        original.cpu.emu_start(0x449160,RETURN+6,count=100000)
        if original.cpu.reg_read(UC_X86_REG_EIP) not in [0x448e60,RETURN+6]:
            raise RuntimeError('Original countdown did not return or reach reset boundary')
        expected=[original.get(CAR+0x900,'i')]+list(struct.unpack('<3f',original.cpu.mem_read(CAR+0x58,12)))
        requested=cpp.rolloverRecovery(data)
        requests+=reached[0]
        if requested!=reached[0] or struct.pack('<4f',*expected)!=bytes(data)[:16]:
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,inputs=values,expected=expected,actual=list(data[:4]),expected_reset=reached[0],actual_reset=requested))
    report=dict(executable_sha256=original.sha256,cases=10000,reset_requests=requests,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__':raise SystemExit(main())
