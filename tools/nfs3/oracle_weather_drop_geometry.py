"""Compare screen-drop quads with 004ddb40, replacing only render allocation."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
from oracle import Oracle, CAR
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ESP, UC_X86_REG_EIP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable)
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
    original.cpu.hook_add(UC_HOOK_CODE, allocate, begin=0x4bbf80, end=0x4bbf80)
    original.put(CAR+4, 'I', 0)
    original.put(0x7a3a58, 'I', 0)
    original.put(0x8ca278, 'I', 1)
    original.put(0x8ca284, 'I', 128)
    for addr, value in [(0x56009c,320),(0x5600a0,240),(0x5600a4,320),(0x5600a8,240),
                        (0x7d34f8,10),(0x7d34fc,0),(0x7d350c,640),(0x7d3504,0),(0x7d3500,480)]:
        original.put(addr, 'f', value)
    rng = random.Random(0x4ddb40)
    failures = []
    for case in range(4000):
        snow = bool(case % 2)
        lifetime = 96 if snow else 16
        data = (c.c_float*5)(rng.uniform(-2,2),rng.uniform(-2,2),rng.randint(1,lifetime),rng.uniform(.1,.3),rng.random())
        original.put(0x8ca22c, 'I', 2 if snow else 1)
        original.put(0x8ca27c, 'I', lifetime)
        original.put(0x8c08c0, 'ffiff', data[0],data[1],int(data[2]),data[3],data[4])
        original.call(0x4ddb40, floating=False)
        output = (c.c_float*20)()
        colour = native.weatherDropQuad(snow,data,output)
        expected = []
        for vertex in range(4):
            addr = arena+32+vertex*32
            expected.extend(struct.unpack('<4f',original.cpu.mem_read(addr,16)))
            expected.append(original.get(addr+20,'B'))
        same = all(struct.pack('<f',a)==struct.pack('<f',b) for a,b in zip(expected,output))
        same &= colour == original.get(arena+48,'I')
        if not same: failures.append(dict(case=case,expected=expected,actual=list(output)))
    report = dict(executable_sha256=original.sha256,cases=4000,failed=len(failures),failures=failures[:4])
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
