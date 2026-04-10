"""Execute the original desired-speed routine and all of its policy callees."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path); parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.aiSpeedPolicy.argtypes=[c.POINTER(c.c_float),c.POINTER(c.c_int),c.POINTER(c.c_float)]
    cpp.aiSpeedPolicy.restype=None
    rng=random.Random(0x411230); failed=0; failures=[]
    for case in range(20000):
        row=rng.randrange(64); disabled_profile=int(case%7==0)
        f=(c.c_float*9)(64 if disabled_profile else rng.randrange(256),rng.uniform(0,100),rng.uniform(10,150),rng.uniform(.5,1.5),rng.uniform(.5,2),rng.uniform(-.4,.1),rng.uniform(0,300),rng.uniform(-.1,.4),rng.uniform(0,300))
        i=(c.c_int*22)(rng.randrange(3),rng.randrange(3),rng.randrange(3),rng.randrange(2),rng.randrange(3),int(case%5!=0),int(case%6!=0),rng.randrange(1,15),rng.randrange(0,16),rng.randrange(1,15),rng.randrange(-200,200),rng.randrange(-200,200),rng.randrange(1,5),rng.randrange(2048),rng.randrange(19),rng.randrange(4),rng.randrange(24),rng.randrange(3),case%2,(case//2)%2,(case//4)%2,int(case%9==0))
        original.cpu.mem_write(CAR,bytes(0x5000))
        original.put(CAR+0xf8,'I',row); original.put(CAR+0x474,'I',CAR+0x1000)
        original.put(CAR+0x1180,'f',f[2]); original.put(CAR+0x6b0,'f',f[4])
        original.put(0x5ccf48,'f',f[3]); original.put(0x5ccf38,'f',f[1])
        original.put(0x5ccf3c,'I',disabled_profile); original.put(0x5cd090,'I',CAR+0x4000)
        original.put(CAR+0x4000+row//2,'B',int(f[0]))
        original.put(CAR+0x218,'I',CAR+0x2000); original.put(CAR+0x206c,'I',0)
        original.put(0x5abc88,'3i',i[0],i[3],i[4]); original.put(0x7c4d1c,'2i',i[1],i[2])
        original.put(0x661a80,'I',i[5]); original.put(0x5cca14,'I',CAR+0x3000 if i[6] else 0)
        original.put(0x898b14,'i',i[7]); original.put(CAR+0x2a4,'i',i[8]); original.put(CAR+0x32a4,'i',i[9])
        original.put(CAR+0xf4,'i',i[10]); original.put(CAR+0x30f4,'i',i[11]); original.put(0x7c4bec,'i',i[12])
        original.put(0x7c4d18,'i',0); original.put(0x5ac580,'4f',*f[5:9])
        original.put(0x853b5c,'I',i[13]); original.put(0x7c4ce4,'i',i[14]); original.put(0x82651c,'i',i[15])
        original.put(CAR+0x1d8,'I',i[16]); original.put(CAR+0xe0,'I',i[17]); original.put(0x7c4cf0,'I',i[18])
        original.put(CAR+0x5a9,'B',i[19]*2); original.put(CAR+0x4dc,'I',i[20]); original.put(0x7c4d30,'I',i[21]*16)
        original.call(0x411230,floating=False)
        expected=bytes(original.cpu.mem_read(CAR+0x804,4))+bytes(original.cpu.mem_read(CAR+0x81c,4))
        actual=(c.c_float*2)(); cpp.aiSpeedPolicy(f,i,actual)
        if bytes(actual)!=expected:
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,floats=list(f),integers=list(i),expected=struct.unpack('<2f',expected),actual=list(actual)))
    report=dict(executable_sha256=original.sha256,cases=20000,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__': raise SystemExit(main())
