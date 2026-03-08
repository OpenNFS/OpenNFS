"""Compare all four High Stakes post-tire motion corrections."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, PERFORMANCE, SUPPORTED_SHA256


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path); parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.motionCorrection.argtypes=[c.POINTER(c.c_float),c.c_uint]; cpp.motionCorrection.restype=None
    original.put(CAR+0x474,'I',PERFORMANCE)
    rng=random.Random(0x5029B0)
    failures,counts=[],[0]*4
    for case in range(10000):
        for mode,address in enumerate([0x5027C0,0x502CA0,0x502DB0,0x5029B0]):
            scale=1 if case%2 else 30
            data=(c.c_float*20)(*[rng.uniform(-30,30) for _ in range(3)],*[rng.uniform(-2,2) for _ in range(3)],
                *[rng.uniform(-scale,scale) for _ in range(3)],rng.uniform(-2,2),rng.randrange(4),rng.randrange(64),rng.randrange(64),
                rng.randrange(-128,129),rng.randrange(2),rng.random(),rng.random(),rng.uniform(-1,1),rng.uniform(1,5),rng.uniform(-1,1))
            if case<1000:
                data[8]=[0,4,-4,5,-5,20,-20][case%7]
                data[13]=[0,3,4,32,64,65,128][case%7]
                data[15]=.5; data[16]=.75
            for index,offset,count in [(0,0x14,3),(3,0x58,3),(6,0x434,3),(9,0x444,1),(15,0x550,1),(16,0x54C,1),(17,0x500,1)]:
                original.put(CAR+offset,str(count)+'f',*data[index:index+count])
            original.put(CAR+0x453,'B',int(data[10])); original.put(CAR+0x450,'2B',int(data[11]),int(data[12]))
            original.put(CAR+0x464,'i',int(data[13])); original.put(CAR+0x1A4,'H',int(data[14]))
            original.put(PERFORMANCE+0x210,'f',data[18]); original.put(0x82861C,'f',data[19])
            original.call(address,floating=False)
            expected=list(struct.unpack('<3f',original.cpu.mem_read(CAR+0x14,12)))
            expected+=list(struct.unpack('<3f',original.cpu.mem_read(CAR+0x58,12)))+[original.get(CAR+0x444)]
            inputs=list(data)
            cpp.motionCorrection(data,mode)
            actual=list(data[:6])+[data[9]]
            if struct.pack('<7f',*expected)!=struct.pack('<7f',*actual):
                counts[mode]+=1
                if len(failures)<10: failures.append(dict(case=case,mode=mode,inputs=inputs,expected=expected,actual=actual))
    report=dict(executable_sha256=original.sha256,cases_per_routine=10000,failed=counts,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(any(counts))


if __name__=='__main__':
    raise SystemExit(main())
