"""Compare the original complete landing response, including suspension and settling."""
import argparse
import ctypes as c
import json
import math
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, PERFORMANCE, SUPPORTED_SHA256
from oracle_query import make_scene


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    rows, bounds, polygons, _, _ = make_scene(original)
    # Original Watcom single-thread data accessor (0x00560afc), not a code stub.
    # The vehicle-settled callback consumes the CRT random seed at thread+0x0c.
    original.put(0x9EED3C, 'I', CAR + 0x2C00)
    original.put(CAR + 0x2C0C, 'I', 1)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.landing.argtypes = [c.POINTER(c.c_float)] * 4 + [c.POINTER(c.c_uint32)]
    cpp.landing.restype = None
    rng = random.Random(0x4F5B20)
    failures, failed, settled = [], 0, 0
    for case in range(6000):
        roll = rng.uniform(-.1, .1) if case % 2 else rng.uniform(-3, 3)
        sine, cosine = math.sin(roll), math.cos(roll)
        basis = [cosine,sine,0,-sine,cosine,0,0,0,1]
        data = (c.c_float * 78)()
        data[0:9] = [rng.uniform(-19,19),rng.uniform(.1,1.5),rng.uniform(10,450),
                     rng.uniform(-10,10),rng.uniform(-10,1),rng.uniform(0,60)] + [rng.uniform(-.5,.5) for _ in range(3)]
        data[9:18] = basis
        data[18:27] = [1,0,0,0,1,0,0,0,1]
        data[27:36] = [1,.5,2,1200,1800,900,sine,cosine,0]
        data[36:48] = [1200,1/1200,.75,1,rng.uniform(-.2,.5),50,case%4,7,0,-1,.87,.5]
        vehicle, has_performance, tuning, support = [rng.randrange(2) for _ in range(4)]
        data[50:60] = [vehicle,has_performance,tuning,support,rng.uniform(0,2),rng.uniform(.2,2)] + [rng.uniform(0,1) for _ in range(4)]
        data[60:64] = [rng.randrange(1,100),rng.uniform(-2,2),rng.uniform(-2,2),rng.uniform(0,10)]
        # Assign the remaining event fields separately; nonzero initial state
        # catches accidental resets when there is no new collision.
        data[64:70] = [rng.uniform(-10,10) for _ in range(6)]
        data[70:74] = [42,123,case%8,0]
        data[74:78] = [rng.uniform(-.01,.01),rng.randrange(40),rng.uniform(-.01,.01),rng.randrange(40)]
        seed = c.c_uint32(rng.randrange(1 << 32))
        original.put(CAR+0x2C0C,'I',seed.value)
        original.put(CAR+0x91C,'fifi',data[74],int(data[75]),data[76],int(data[77]))
        for index,offset,count in [(0,8,3),(3,0x14,3),(6,0x58,3),(9,0x34,9),(18,0xA4,9),
                                   (27,0x90,3),(30,0x64,3),(33,0x7C,3),(36,0x20,3),(40,0xDC,1),
                                   (56,0x558,4),(61,0x510,2),(63,0x1AC,1),(64,0x1BC,3),(67,0x1B0,3)]:
            original.put(CAR+offset,str(count)+'f',*data[index:index+count])
        original.put(CAR+6,'B',vehicle)
        original.put(CAR+0xA0,'I',int(data[42]))
        original.put(CAR+0x1A4,'H',int(data[60]))
        original.put(CAR+0x1C8,'I',int(data[70])); original.put(CAR+0x1A8,'I',int(data[71]))
        original.put(CAR+0x1D8,'I',int(data[72]))
        original.put(0x5BFC80+int(data[72])*4,'f',data[39])
        original.put(CAR+0x474,'I',PERFORMANCE if has_performance else 0)
        original.put(PERFORMANCE+0x298,'f',data[54])
        original.put(CAR+0x218,'I',CAR+0x2800); original.put(CAR+0x284C,'f',data[55])
        original.put(0x7C4BEC,'I',0 if tuning else 2); original.put(0x7C4BF4,'I',0)
        original.put(0x7C4CCC,'I',1); original.put(CAR+0x1F8,'I',2 if support else 0)
        original.put(0x676138,'f',data[47])
        original.cpu.mem_write(CAR+0xF8,bytes(0x50)); original.put(CAR+0xF8,'2I',7,0)
        original.call(0x4F5B20,edx=CAR+0xB0,floating=False)
        expected = list(struct.unpack('<6f',original.cpu.mem_read(CAR+8,24)))
        expected += list(struct.unpack('<3f',original.cpu.mem_read(CAR+0x58,12))) + [original.get(CAR+0xDC)]
        expected += [original.get(CAR+0x1A4,'H'),original.get(CAR+0x510),original.get(CAR+0x514),original.get(CAR+0x1AC)]
        expected += list(struct.unpack('<3f',original.cpu.mem_read(CAR+0x1BC,12)))
        expected += list(struct.unpack('<3f',original.cpu.mem_read(CAR+0x1B0,12)))
        expected += [original.get(CAR+0x1C8,'I'),original.get(CAR+0x1A8,'I')]
        expected += [original.get(CAR+0x91C),original.get(CAR+0x920,'i'),original.get(CAR+0x924),original.get(CAR+0x928,'i')]
        inputs = list(data)
        cpp.landing(data,rows,bounds,polygons,seed)
        actual = list(data[:9])+[data[40]]+list(data[60:72])+list(data[74:78])
        settled += expected[10] == 0
        if struct.pack('<26f',*actual) != struct.pack('<26f',*expected) or seed.value != original.get(CAR+0x2C0C,'I'):
            failed += 1
            if len(failures)<10: failures.append(dict(case=case,inputs=inputs,expected=expected,actual=actual))
    report = dict(executable_sha256=original.sha256,cases=6000,settled=settled,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(bool(failed))


if __name__ == '__main__':
    raise SystemExit(main())
