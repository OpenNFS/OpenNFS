"""Compare screen-drop quads with 004ddb40, replacing only render allocation."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ESP, UC_X86_REG_EIP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable,SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.weatherDropQuad.argtypes = [c.c_bool, c.POINTER(c.c_float), c.POINTER(c.c_float)]
    native.weatherDropQuad.restype = c.c_uint
    arena = CAR + 0x4000
    def allocate(cpu, address, size, data):
        stack = cpu.reg_read(UC_X86_REG_ESP)
        target = struct.unpack('<I', cpu.mem_read(stack, 4))[0]
        cpu.mem_write(cpu.reg_read(UC_X86_REG_EAX), struct.pack('<I', arena))
        cpu.reg_write(UC_X86_REG_EAX, 1)
        cpu.reg_write(UC_X86_REG_ESP, stack + 4)
        cpu.reg_write(UC_X86_REG_EIP, target)
    original.cpu.hook_add(UC_HOOK_CODE, allocate, begin=0x510b60, end=0x510b60)
    original.put(CAR+4, 'I', 0)
    original.put(0x8b1c18, 'I', 1)
    original.put(0x8b1c24, 'I', 128)
    for addr, value in [(0x5b0950,320),(0x5b0954,240),(0x680f98,320),(0x680f9c,240),
                        (0x680f94,10),(0x680f78,0),(0x680f7c,640),(0x680f80,0),(0x680f84,480)]:
        original.put(addr, 'f', value)
    rng = random.Random(0x543640)
    failures = []
    for case in range(4000):
        snow = bool(case % 2)
        lifetime = 96 if snow else 16
        data = (c.c_float*5)(rng.uniform(-2,2),rng.uniform(-2,2),rng.randint(1,lifetime),rng.uniform(.1,.3),rng.random())
        original.put(0x8b1bcc, 'I', 2 if snow else 1)
        original.put(0x8b1c1c, 'I', lifetime)
        original.put(0x8c1648, 'ffiff', data[0],data[1],int(data[2]),data[3],data[4])
        original.call(0x543640, floating=False)
        output = (c.c_float*20)()
        colour = native.weatherDropQuad(snow,data,output)
        expected = []
        for vertex in range(4):
            addr = arena+64+vertex*32
            expected.extend(struct.unpack('<4f',original.cpu.mem_read(addr,16)))
            expected.append(original.get(addr+20,'B'))
        same = all(struct.pack('<f',a)==struct.pack('<f',b) for a,b in zip(expected,output))
        same &= colour == original.get(arena+80,'I')
        if not same: failures.append(dict(case=case,expected=expected,actual=list(output)))
    report = dict(executable_sha256=original.sha256,cases=4000,failed=len(failures),failures=failures[:4])
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
