"""Compare High Stakes steering damage, speed/slip gates and yaw resistance."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, PERFORMANCE, SUPPORTED_SHA256, f32


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args = parser.parse_args()
    original = Oracle(args.executable,SUPPORTED_SHA256)
    original.put(CAR+0x474,'I',PERFORMANCE)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.steering.argtypes = [c.c_int,c.c_float,c.c_float,c.c_float,c.c_int,c.c_int,c.POINTER(c.c_float)]
    cpp.steering.restype = c.c_float
    cpp.yawResistance.argtypes = [c.c_float]*4+[c.c_uint,c.c_int]
    cpp.yawResistance.restype = c.c_float
    rng = random.Random(0x5014E0)
    failures, counts = [], {'steering':0,'yaw':0}
    speeds = [0,13.4,26.7,40,100,-100]
    slips = [0,.05,-.05,.15,-.15,.5,-.5]
    for case in range(12000):
        steering = rng.randrange(-256,257)
        speed = f32(speeds[case%len(speeds)] if case<1000 else rng.uniform(-120,120))
        slip = f32(slips[case%len(slips)] if case<1000 else rng.uniform(-2,2))
        if 1000<=case<2000:
            # Adjacent binary32 values catch the original strict comparisons.
            speed_bits = struct.unpack('<I',struct.pack('<f',speeds[case%len(speeds)]))[0]
            slip_bits = struct.unpack('<I',struct.pack('<f',slips[case%len(slips)]))[0]
            delta = case%3-1
            speed = struct.unpack('<f',struct.pack('<I',max(0,speed_bits+delta)))[0]
            slip = struct.unpack('<f',struct.pack('<I',max(0,slip_bits+delta)))[0]
        acceleration = f32(rng.uniform(1,200))
        handbrake, airborne = rng.randrange(2),int(case%7==0)
        damage = (c.c_float*4)(*[rng.uniform(0,1) for _ in range(4)])
        original.put(CAR+0x464,'i',steering)
        original.put(CAR+0x43C,'f',speed); original.put(CAR+0x500,'f',slip)
        original.put(PERFORMANCE+0x1F0,'f',acceleration)
        original.put(CAR+0x455,'B',handbrake); original.put(CAR+0x1A4,'H',airborne)
        original.put(CAR+0x568,'4f',*damage)
        expected = original.call(0x5014E0)
        actual = cpp.steering(steering,speed,slip,acceleration,handbrake,airborne,damage)
        if struct.pack('<f',expected)!=struct.pack('<f',actual):
            counts['steering'] += 1
            if len(failures)<10: failures.append(dict(case=case,routine='steering',expected=expected,actual=actual,inputs=[steering,speed,slip,acceleration,handbrake,airborne,*damage]))
        angular, mass, inverse = f32(rng.uniform(-3,3)),f32(rng.uniform(500,2500)),f32(rng.uniform(.0001,.01))
        gear = rng.randrange(7)
        original.put(CAR+0x5C,'f',angular); original.put(CAR+0x4F4,'f',speed)
        original.put(CAR+0x20,'f',mass); original.put(CAR+0x74,'f',inverse); original.put(CAR+0x453,'B',gear)
        expected = original.call(0x502E70)
        actual = cpp.yawResistance(angular,speed,mass,inverse,gear,airborne)
        if struct.pack('<f',expected)!=struct.pack('<f',actual):
            counts['yaw'] += 1
            if len(failures)<10: failures.append(dict(case=case,routine='yaw',expected=expected,actual=actual))
    report = dict(executable_sha256=original.sha256,cases=12000,failed=counts,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(any(counts.values()))


if __name__=='__main__':
    raise SystemExit(main())
