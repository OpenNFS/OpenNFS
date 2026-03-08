"""Compare High Stakes surface grip, aerodynamic damage and braking downforce."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, PERFORMANCE, SUPPORTED_SHA256


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args = parser.parse_args()
    original = Oracle(args.executable,SUPPORTED_SHA256)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.roadGrip.argtypes = [c.POINTER(c.c_float)]
    cpp.roadGrip.restype = None
    cpp.longitudinalAcceleration.argtypes = [c.c_float,c.c_float,c.c_float,c.c_uint,c.c_int,c.c_int]
    cpp.longitudinalAcceleration.restype = c.c_float
    original.put(CAR+0x474,'I',PERFORMANCE)
    rng = random.Random(0x4FF6B0)
    failures, failed, acceleration_failed = [], 0, 0
    for case in range(10000):
        data = (c.c_float*25)(*[rng.randrange(-1,32) for _ in range(4)],rng.randrange(32),
            *[rng.randrange(2) for _ in range(5)],rng.randrange(3),rng.uniform(-1,1.5),
            rng.uniform(-100,100),rng.uniform(0,.1),rng.random(),rng.random(),rng.random())
        if case<1000:
            data[12]=[0,10,-10,10.000001,-10.000001][case%5]
            data[15]=[.15,.15000002,.14999999][case%3]
        for wheel in range(4):
            polygon = 0 if data[wheel]<0 else CAR+0x2000+wheel*32
            original.put(CAR+0x328+wheel*0x50,'I',polygon)
            original.put(CAR+0x32C+wheel*0x50,'I',CAR+0x2200+wheel*32)
            original.put(CAR+0x2208+wheel*32,'B',max(0,int(data[wheel])))
        original.put(CAR+0x1D8,'I',int(data[4])); original.put(CAR+0x1A4,'H',int(data[5]))
        original.put(CAR+0x4DC,'I',int(data[6])); original.put(0x7C4CD0,'I',int(data[7]))
        original.put(0x7C4D30,'I',int(data[8])); original.put(PERFORMANCE+0x254,'I',int(data[9]))
        original.put(CAR+0xE0,'I',int(data[10])); original.put(CAR+0xB4,'f',data[11])
        original.put(CAR+0x43C,'f',data[12]); original.put(PERFORMANCE+0x204,'f',data[13])
        original.put(CAR+0x578,'f',data[14]); original.put(CAR+0x54C,'f',data[15])
        original.put(CAR+0x970,'f',data[16])
        original.call(0x4FF6B0,floating=False)
        expected = [original.get(CAR+0x970)]
        expected += list(struct.unpack('<4f',original.cpu.mem_read(CAR+0x528,16)))
        expected += list(struct.unpack('<4f',original.cpu.mem_read(CAR+0x518,16)))
        inputs = list(data[:17])
        cpp.roadGrip(data)
        actual = list(data[16:25])
        if struct.pack('<9f',*expected)!=struct.pack('<9f',*actual):
            failed += 1
            if len(failures)<10: failures.append(dict(case=case,inputs=inputs,expected=expected,actual=actual))
        force,mass,tune = [c.c_float(v).value for v in (rng.uniform(-1e5,1e5),rng.uniform(500,2500),rng.uniform(.5,1.5))]
        if case<100: tune=[1,.99999994,1.00000012][case%3]
        gear,weather,tuning = rng.randrange(7),rng.randrange(3),rng.randrange(2)
        original.put(CAR+0x430,'f',force); original.put(CAR+0x42C,'f',123)
        original.put(PERFORMANCE+0x1FC,'f',mass); original.put(CAR+0x218,'I',CAR+0x2500)
        original.put(CAR+0x2554,'f',tune); original.put(CAR+0x453,'B',gear)
        original.put(CAR+0xE0,'I',weather); original.put(0x7C4BEC,'I',0 if tuning else 2)
        original.put(0x7C4BF4,'I',0)
        original.call(0x5026D0,floating=False)
        expected = original.get(CAR+0x430)
        actual = cpp.longitudinalAcceleration(force,mass,tune,gear,weather,tuning)
        if struct.pack('<f',expected)!=struct.pack('<f',actual) or original.get(CAR+0x42C)!=0:
            acceleration_failed += 1
            if len(failures)<10: failures.append(dict(case=case,routine='acceleration',expected=expected,actual=actual))
    report = dict(executable_sha256=original.sha256,cases=10000,failed=failed,acceleration_failed=acceleration_failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(failed != 0 or acceleration_failed != 0)


if __name__=='__main__':
    raise SystemExit(main())
