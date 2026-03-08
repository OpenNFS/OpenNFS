"""Compare original ceiling collision and all four body shapes' road clearance."""
import argparse
import ctypes as c
import json
import math
import random
import struct
from pathlib import Path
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
    cpp.ceilingAndClearance.argtypes = [c.POINTER(c.c_float)]
    cpp.ceilingAndClearance.restype = None
    cpp.hasCeiling.argtypes = [c.POINTER(c.c_float),c.c_uint,c.c_uint,c.c_int]
    cpp.hasCeiling.restype = c.c_int
    rng = random.Random(0x4F5FD0)
    failures, failed, presence_failed = [], 0, 0
    original.put(0x65A9CC,'I',CAR+0x2400)
    original.put(0x64F1A4,'I',CAR+0x2500)
    original.put(CAR+0x2550,'2B',2,2)
    for case in range(6000):
        roll = rng.uniform(-3,3)
        sine, cosine = math.sin(roll), math.cos(roll)
        data = (c.c_float*49)()
        data[0:9] = [rng.uniform(-5,5),rng.uniform(0,10),rng.uniform(-5,5)] + [rng.uniform(-20,20) for _ in range(3)] + [rng.uniform(-3,3) for _ in range(3)]
        data[9:18] = [cosine,sine,0,-sine,cosine,0,0,0,1]
        data[18:30] = [1,.5,2,0,0,0,0,1,0,sine,cosine,0]
        data[30:42] = [1200,1800,900,1200,1/1200,.75,case%4,case%2,0,rng.uniform(1,8),int(case%5!=0),2 if case%7==0 else 0]
        data[42:48] = [0,0,0,0,1,0]
        for index,offset,count in [(0,8,3),(3,0x14,3),(6,0x58,3),(9,0x34,9),(18,0x90,3),
                                   (21,0xC8,3),(24,0xB0,3),(27,0x7C,3),(30,0x64,3),(33,0x20,3),(38,0xD8,1)]:
            original.put(CAR+offset,str(count)+'f',*data[index:index+count])
        original.put(CAR+0xA0,'I',int(data[36]))
        original.put(CAR+0x1A4,'H',int(data[37]))
        original.put(CAR+0x1CC,'I',0)
        original.put(CAR+0x2400,'f',data[39])
        original.cpu.mem_write(CAR+0xF8,bytes(0x50))
        original.put(CAR+0xF8+0x44,'I',CAR+0x2600)
        original.put(CAR+0x2608,'B',0x20)
        original.call(0x4F5FD0,floating=False)
        expected = list(struct.unpack('<6f',original.cpu.mem_read(CAR+8,24)))
        expected += list(struct.unpack('<3f',original.cpu.mem_read(CAR+0x58,12)))
        original.put(CAR+0xF8+0x40,'I',CAR+0x2700 if data[40] else 0)
        original.put(CAR+0xF8+0x4C,'I',int(data[41]))
        original.put(CAR+0xF8+0x14,'I',CAR+0x2800)
        original.put(CAR+0x2800,'3f',*data[42:45])
        original.put(CAR+0xF8+0x24,'3f',*data[45:48])
        expected += [original.call(0x4F3FC0)]
        cpp.ceilingAndClearance(data)
        actual = list(data[:9])+[data[48]]
        if struct.pack('<10f',*expected) != struct.pack('<10f',*actual):
            failed += 1
            if len(failures)<10: failures.append(dict(case=case,expected=expected,actual=actual))
        presence = (c.c_float*9)(*[rng.uniform(-10,10) for _ in range(9)])
        if case%5==0: presence[:3]=presence[3:6]
        left, right, polygon = rng.randrange(4),rng.randrange(4),rng.randrange(2)
        original.put(CAR+8,'3f',*presence[:3])
        original.put(CAR+0x2500,'3f',*presence[3:6])
        original.put(CAR+0x2524,'3f',*presence[6:9])
        original.put(CAR+0x2550,'2B',left,right)
        original.put(CAR+0x2608,'B',0x20 if polygon else 0)
        original.call(0x439AB0,edx=0,floating=False,registers={UC_X86_REG_EAX:CAR+8,UC_X86_REG_EBX:CAR+0xF8})
        expected_presence = original.cpu.reg_read(UC_X86_REG_EAX)
        if cpp.hasCeiling(presence,left,right,polygon) != expected_presence:
            presence_failed += 1
        # The next collision case deliberately has a ceiling on both sides.
        original.put(CAR+0x2550,'2B',2,2)
    report = dict(executable_sha256=original.sha256,cases=6000,failed=failed,presence_failed=presence_failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(failed != 0 or presence_failed != 0)


if __name__ == '__main__':
    raise SystemExit(main())
