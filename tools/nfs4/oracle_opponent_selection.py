"""Compare opponent filtering and balanced choice with unmodified HS routines."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.eligibleOpponent.argtypes = [c.c_int, c.c_int, c.c_uint] + [c.c_int]*5
    cpp.selectOpponent.argtypes = [c.POINTER(c.c_ubyte), c.c_uint, c.c_ubyte]
    cpp.selectOpponent.restype = c.c_uint
    rng = random.Random(0x474540)
    for index in range(50):
        original.put(0x68a094+index*4, 'I', CAR)
    cases = 12000
    for _ in range(cases):
        index = rng.randrange(50)
        serial = rng.choice([-1,0,49,50,255])
        flags = rng.randrange(65536)
        mode, players = rng.randrange(5), rng.randrange(3)
        first, second, traffic = [rng.choice([index,-1,rng.randrange(50)]) for _ in range(3)]
        original.put(CAR+0x31c, 'i', serial)
        original.put(CAR+0x378, 'I', flags)
        for address, value in [(0x7c4bf4,mode),(0x7c4bec,players),(0x7c4b40,first),
                               (0x7c4b94,second),(0x689fbc,traffic)]:
            original.put(address,'i',value)
        original.call(0x474540, floating=False, registers={UC_X86_REG_EAX:index})
        expected = original.cpu.reg_read(UC_X86_REG_EAX)
        actual = cpp.eligibleOpponent(index,serial,flags,mode,players,first,second,traffic)
        if expected != actual:
            raise AssertionError((index,serial,flags,mode,players,first,second,traffic,expected,actual))
    choices = 4000
    for case in range(choices):
        count = rng.randint(1,50)
        uses = [rng.randrange(8) for _ in range(count)] if case % 10 else [255]*count
        seed, offset, category = rng.randrange(256), rng.randrange(256), rng.randrange(3)
        random_byte = original.get(0x5b9ac8+(seed+offset)%256,'B')
        original.put(0x7c4bf0,'i',seed)
        address = 0x741d88+category*256
        original.cpu.mem_write(address,bytes(uses))
        original.call(0x4c2cc0,edx=offset,floating=False,
                      registers={UC_X86_REG_EAX:category,UC_X86_REG_EBX:count},instruction_limit=1000000)
        expected = original.cpu.reg_read(UC_X86_REG_EAX)
        native = (c.c_ubyte*count)(*uses)
        actual = cpp.selectOpponent(native,count,random_byte)
        if actual != expected or bytes(native) != bytes(original.cpu.mem_read(address,count)):
            raise AssertionError((case,expected,actual))
    report = dict(eligibility_cases=cases,selection_cases=choices,mismatches=0,
                  executable_sha256=original.sha256,stubs=[])
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report))


if __name__ == '__main__':
    main()
