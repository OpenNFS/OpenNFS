"""Compare the complete High Stakes per-wheel tire-force routine."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, PERFORMANCE, SUPPORTED_SHA256


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.handbrakeGrip.argtypes=[c.c_int]; cpp.handbrakeGrip.restype=c.c_float
    cpp.tireForce.argtypes=[c.POINTER(c.c_float)]; cpp.tireForce.restype=None
    failures,curve_failed,tire_failed=[],0,0
    for ticks in range(-1,385):
        original.put(CAR+0x45C,'i',ticks)
        expected=original.call(0x500EB0); actual=cpp.handbrakeGrip(ticks)
        if struct.pack('<f',expected)!=struct.pack('<f',actual):
            curve_failed+=1
            if len(failures)<10: failures.append(dict(ticks=ticks,expected=expected,actual=actual))
    rng=random.Random(0x500AD0)
    original.put(CAR+0x474,'I',PERFORMANCE); original.put(CAR+0x218,'I',CAR+0x2400)
    for case in range(10000):
        data=(c.c_float*38)(rng.uniform(0,10000),rng.uniform(-20000,20000),rng.uniform(-20000,20000),
            rng.randrange(2),rng.randrange(3),rng.randrange(1000),rng.randrange(2),rng.randrange(2),
            rng.randrange(7),rng.randrange(3),rng.randrange(10000),8000,rng.uniform(0,.9),rng.uniform(.5,1.5),
            rng.uniform(0,10000),rng.uniform(-100,100),rng.uniform(-1,1),rng.uniform(.7,1),rng.random(),123)
        if case%5==0: data[8]=2; data[17]=1; data[18]=1; data[10]=9000
        original.put(CAR+0x2000,'12f',0,data[0],0,0,0,0,0,data[1],0,data[2],data[3],data[19])
        original.put(CAR+0xE0,'I',int(data[4])); original.put(0x853B5C,'i',int(data[5]))
        original.put(0x7C4CD0,'I',int(data[6])); original.put(0x7C4BEC,'I',0 if data[7] else 2)
        original.put(0x7C4BF4,'I',0); original.put(CAR+0x453,'B',int(data[8]))
        original.put(CAR+0x4E4,'I',int(data[9])); original.put(CAR+0x4E0,'i',int(data[10]))
        original.put(PERFORMANCE+0x178,'i',int(data[11]))
        original.put(CAR+0x538+int(data[4])*4,'f',data[12]); original.put(CAR+0x2454,'f',data[13])
        for offset,index in [(0x544,14),(0x43C,15),(0x500,16),(0x204,17),(0x550,18)]: original.put(CAR+offset,'f',data[index])
        data[20:38]=[rng.uniform(.1,3),rng.uniform(-1000,1000),rng.uniform(-1000,1000),rng.randrange(385),rng.uniform(0,1000),rng.uniform(0,1000),rng.randrange(10),rng.uniform(-.25,.25) if case%3 else 0,rng.randrange(2),rng.randrange(2),rng.randrange(-128,129),rng.uniform(500,2500),rng.uniform(10,100),rng.uniform(.5,2),rng.uniform(0,100),1,2,3]
        # Mix tire loads with force demands small enough to exercise the ordinary
        # (non-saturated) branch as well as ABS and handbrake locking.
        data[2]=rng.uniform(-100,100)
        if case%4==0:
            data[0]=rng.uniform(1,100)
            data[21]=rng.uniform(-10,10); data[22]=rng.uniform(-10,10)
            data[34]=rng.uniform(0,3)
        original.put(CAR+0x2000,'12f',data[2],data[0],data[20],data[27],data[21],data[35],data[22],data[1],data[36],data[2],data[3],data[19])
        original.put(CAR+0x45C,'i',int(data[23])); original.put(CAR+0x510,'2f',data[24],data[25])
        original.put(CAR+0x4EC,'i',int(data[26])); original.put(CAR+0x455,'B',int(data[28]))
        original.put(PERFORMANCE+0x188,'B',int(data[29])); original.put(CAR+0x464,'i',int(data[30]))
        original.put(PERFORMANCE+0x1FC,'f',data[31]); original.put(PERFORMANCE+0x1F0,'f',data[32])
        original.put(PERFORMANCE+0x200,'f',data[33]); original.put(CAR+0x19C,'f',data[34])
        inputs=list(data)
        original.call(0x500F20,edx=CAR+0x2000,floating=False)
        expected=list(struct.unpack('<12f',original.cpu.mem_read(CAR+0x2000,48)))
        expected += [original.get(CAR+0x510),original.get(CAR+0x514),original.get(CAR+0x45C,'i'),original.get(CAR+0x4EC,'i')]
        cpp.tireForce(data)
        actual=[data[37],data[0],data[20],data[27],data[21],data[35],data[22],data[1],data[36],data[2],data[3],data[19],data[24],data[25],data[23],data[26]]
        if struct.pack('<16f',*expected)!=struct.pack('<16f',*actual):
            tire_failed+=1
            if len(failures)<10: failures.append(dict(case=case,inputs=inputs,expected=expected,actual=actual))
    report=dict(executable_sha256=original.sha256,curve_cases=386,tire_cases=10000,curve_failed=curve_failed,tire_failed=tire_failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(curve_failed!=0 or tire_failed!=0)


if __name__=='__main__':
    raise SystemExit(main())
