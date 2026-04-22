"""Compare the original shared music RNG, including carry propagation."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
from oracle_handling import Oracle, SUPPORTED_SHA256
from unicorn.x86_const import UC_X86_REG_EAX


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable,SUPPORTED_SHA256)
    native=c.CDLL(str(args.bridge.resolve()))
    native.nextMusicRandom.argtypes=[c.POINTER(c.c_uint)]
    native.nextMusicRandom.restype=c.c_uint
    rng=random.Random(0x5474d8)
    failed=0
    for case in range(10000):
        values=[rng.getrandbits(32) for _ in range(6)]
        if case<7: values=[0]*(6-case)+[0xffffffff]*case
        original.put(0x5c3a68,'6I',*values)
        original.call(0x5474d8,floating=False)
        actual=(c.c_uint*6)(*values)
        result=native.nextMusicRandom(actual)
        expected=struct.unpack('<6I',original.cpu.mem_read(0x5c3a68,24))
        if tuple(actual)!=expected or result!=original.cpu.reg_read(UC_X86_REG_EAX): failed+=1
    report=dict(executable_sha256=original.sha256,cases=10000,failed=failed)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report))
    return int(failed!=0)


if __name__=='__main__': raise SystemExit(main())
