"""Compare the High Stakes collision impulse against original x86 execution."""
import argparse
import ctypes as c
import json
import math
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256, f32
from unicorn.x86_const import UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EAX


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.impulse.argtypes = [c.POINTER(c.c_float)]
    cpp.impulse.restype = None
    cpp.pointContact.argtypes = [c.POINTER(c.c_float)]
    cpp.pointContact.restype = None
    cpp.bodyPlane.argtypes = [c.POINTER(c.c_float)]
    cpp.bodyPlane.restype = None
    rng = random.Random(0x45AB20)
    failures = []
    failed = 0
    for case in range(5000):
        angle = rng.uniform(-math.pi, math.pi)
        s, co = math.sin(angle), math.cos(angle)
        values = [rng.uniform(-100,100) for _ in range(3)] + [rng.uniform(-2,2) for _ in range(3)]
        values += [co,0,-s,0,1,0,s,0,co]
        values += [rng.uniform(-100000,100000) for _ in range(3)]
        values += [rng.uniform(-3,3) for _ in range(3)] if case % 10 else [0,0,0]
        mass = f32(rng.uniform(500,2500))
        values += [mass, f32(1/mass)] + [rng.uniform(100,5000) for _ in range(3)]
        values += [rng.uniform(.1,1.5), rng.uniform(.1,1)]
        if case < 3:
            values[15:18] = [mass * [0,.9999,1.0001][case],0,0]
        data = (c.c_float * 29)(*values)
        for index, offset, count in [(0,0x14,3),(3,0x58,3),(6,0x34,9),(21,0x20,2),(23,0x64,3)]:
            original.put(CAR+offset, str(count)+'f', *data[index:index+count])
        result = original.call(0x45AB20, stack_arguments=struct.pack('<8f', *data[15:21], data[26], data[27]))
        expected = list(struct.unpack('<3f',original.cpu.mem_read(CAR+0x14,12)))
        expected += list(struct.unpack('<3f',original.cpu.mem_read(CAR+0x58,12))) + [result]
        cpp.impulse(data)
        actual = list(data[:6]) + [data[28]]
        if struct.pack('<7f',*expected) != struct.pack('<7f',*actual):
            failed += 1
            if len(failures) < 10: failures.append(dict(case=case,inputs=values,expected=expected,actual=actual))
    point_failed, plane_failed = 0, 0
    for case in range(10000):
        body_plane = case >= 5000
        values = [rng.uniform(-100,100) for _ in range(6)] + [rng.uniform(-1,1) for _ in range(3)]
        # An orthogonal yaw/roll frame exercises non-diagonal inertia transforms.
        yaw, roll = rng.uniform(-3,3), rng.uniform(-3,3)
        s, co, sr, cr = math.sin(yaw), math.cos(yaw), math.sin(roll), math.cos(roll)
        values += [co*cr,sr,-s*cr,-co*sr,cr,s*sr,s,0,co]
        values += [values[i] + rng.uniform(-2,2) for i in range(3)]
        values += [values[18+i] + rng.uniform(-.2,.2) for i in range(3)]
        normal = [rng.uniform(-1,1) for _ in range(3)]
        length = math.sqrt(sum(v*v for v in normal))
        values += [v/length for v in normal]
        mass = f32(rng.uniform(500,2500))
        values += [mass, f32(1/mass)] + [rng.uniform(100,5000) for _ in range(3)]
        values += [rng.uniform(.1,1), rng.uniform(.1,1)]
        data = (c.c_float * 43)(*values)
        if body_plane:
            data[18:21] = [rng.uniform(.1,3) for _ in range(3)]
            data[21:24] = [data[i] + rng.uniform(-3,3) for i in range(3)]
            data[39], data[40], data[41], data[42] = rng.randrange(4),rng.randrange(2),rng.uniform(-1,1),rng.uniform(-.1,.1)
        for index,offset,count in [(0,8,3),(3,0x14,3),(6,0x58,3),(9,0x34,9),
                                   (27,0x20,2),(29,0x64,3),(32,0x28,1)]:
            original.put(CAR+offset,str(count)+'f',*data[index:index+count])
        original.put(CAR+0x1AC,'f',0)
        original.put(CAR+0x1B0,'3f',0,0,0)
        for index,offset in [(18,0x2000),(21,0x2010),(24,0x2020)]:
            original.put(CAR+offset,'3f',*data[index:index+3])
        if body_plane:
            original.put(CAR+0x90,'3f',*data[18:21])
            original.put(CAR+0xA0,'i',int(data[39]))
            original.put(CAR+0x1A4,'H',int(data[40]))
            original.put(CAR+0x80,'f',data[41])
            original.call(0x45BA50,edx=CAR+0x2020,floating=False,
                registers={UC_X86_REG_EBX:CAR+0x2010},stack_arguments=struct.pack('<2f',data[42],data[33]))
        else:
            original.call(0x45B200,edx=CAR+0x2000,floating=False,
                registers={UC_X86_REG_EBX:CAR+0x2020,UC_X86_REG_ECX:CAR+0x2010},
                stack_arguments=struct.pack('<f',data[33]))
        expected = list(struct.unpack('<6f',original.cpu.mem_read(CAR+8,24)))
        expected += list(struct.unpack('<3f',original.cpu.mem_read(CAR+0x58,12)))
        expected += [original.get(CAR+0x1AC),original.cpu.reg_read(UC_X86_REG_EAX)]
        expected += list(struct.unpack('<3f',original.cpu.mem_read(CAR+0x1B0,12)))
        (cpp.bodyPlane if body_plane else cpp.pointContact)(data)
        actual = list(data[:9]) + list(data[34:39])
        if struct.pack('<14f',*expected) != struct.pack('<14f',*actual):
            if body_plane: plane_failed += 1
            else: point_failed += 1
            if len(failures) < 10: failures.append(dict(routine='plane' if body_plane else 'point',case=case,inputs=values,expected=expected,actual=actual))
    report = dict(executable_sha256=original.sha256, cases=5000, failed=failed,
                  point_cases=5000, point_failed=point_failed, plane_cases=5000, plane_failed=plane_failed, failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(bool(failed or point_failed or plane_failed))


if __name__ == '__main__':
    raise SystemExit(main())
