"""Compare original engine RPM-to-sound-curve indexing, including x86 wrapping."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
from oracle_handling import Oracle, SUPPORTED_SHA256, CAR, PERFORMANCE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBP, UC_X86_REG_EIP


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable,SUPPORTED_SHA256)
    native=c.CDLL(str(args.bridge.resolve()))
    native.engineCurveIndex.argtypes=[c.c_int]*4
    native.engineCurveIndex.restype=c.c_int
    native.smoothEngineThrottle.argtypes=[c.c_int,c.c_int]
    native.smoothEngineThrottle.restype=c.c_int
    frame=CAR+0xf000
    original.put(CAR+0x474,'I',PERFORMANCE)
    original.put(frame-0x68,'I',CAR)
    rng=random.Random(0x42d918)
    failed=[]
    for case in range(10000):
        idle=rng.randrange(500,2000)
        redline=rng.randrange(3000,14000)
        rpm=rng.choice([0,idle//2,idle,redline,redline*2,rng.randrange(-0x80000000,0x80000000)])
        alternate=rng.randrange(2)
        original.put(CAR+0x4e0,'i',rpm)
        original.put(PERFORMANCE+0x174,'2i',idle,redline)
        original.cpu.context_restore(original.initial_registers)
        original.cpu.reg_write(UC_X86_REG_EBP,frame)
        original.cpu.reg_write(UC_X86_REG_EAX,130 if alternate else 115)
        original.cpu.emu_start(0x42d918,0x42d9f3,count=1000)
        if original.cpu.reg_read(UC_X86_REG_EIP)!=0x42d9f3:
            raise RuntimeError('Original RPM indexing did not finish')
        expected=original.get(frame-0x18,'i')
        actual=native.engineCurveIndex(rpm,idle,redline,alternate)
        if actual!=expected: failed.append(dict(case=case,expected=expected,actual=actual))
    original.put(CAR+0x1e8,'i',0)
    for current in range(256):
        for requested in range(256):
            original.put(0x5cf040,'i',current)
            original.put(CAR+0x450,'B',requested)
            original.cpu.context_restore(original.initial_registers)
            original.cpu.reg_write(UC_X86_REG_EBP,frame)
            original.cpu.emu_start(0x42d812,0x42d865,count=1000)
            if original.cpu.reg_read(UC_X86_REG_EIP)!=0x42d865:
                raise RuntimeError('Original throttle smoothing did not finish')
            expected=original.get(0x5cf040,'i')
            actual=native.smoothEngineThrottle(current,requested)
            if actual!=expected: failed.append(dict(current=current,requested=requested,expected=expected,actual=actual))
    report=dict(executable_sha256=original.sha256,rpm_cases=10000,throttle_cases=65536,failed=len(failed),failures=failed[:20])
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report))
    return int(bool(failed))


if __name__=='__main__': raise SystemExit(main())
