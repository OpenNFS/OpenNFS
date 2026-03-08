"""Compare High Stakes complete driver input update with the original code."""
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
    cpp.driverInput.argtypes=[c.POINTER(c.c_float)]; cpp.driverInput.restype=None
    tune=CAR+0x2800
    original.put(CAR+0x474,'I',PERFORMANCE); original.put(CAR+0x218,'I',tune)
    original.put(CAR+0x1e8,'I',0)
    original.put(0x7c4d24,'I',1); original.put(0x7c4bec,'I',2); original.put(0x7c4bf4,'I',0)
    original.put(0x741cc8,'I',0)  # Original commentary gate for a non-commentary vehicle.
    rng=random.Random(0x4feb60)
    failures=[]; failed=0; transitions={}
    offsets=[(0x44c,'B'),(0x44d,'B'),(0x44e,'B'),(0x453,'B'),(0x450,'B'),(0x451,'B'),(0x44f,'B'),(0x434,'f'),(0x438,'f'),(0x43c,'f')]
    for case in range(16000):
        gear=rng.randrange(8) if case%4==0 else rng.randrange(3)
        v=[rng.choice([0,7,8,128,129,255]),rng.choice([0,128,129,255]),gear if case%4 else rng.randrange(8),gear,
           rng.choice([0,0,0,1,128]),rng.randrange(256),rng.randrange(2)]
        v += [rng.uniform(-.6,.6) for _ in range(3)]
        if case%3==0: v[7:10]=[0,0,rng.choice([0,.49999997,.5,.50000006])]
        v += [case%17!=0,case%19!=0,case%23==0,case%29!=0,rng.choice([59,60,61,1000]),0,rng.choice([799,800,849,850,851]),800]
        v += [rng.randrange(8),rng.randrange(2),rng.randrange(20),rng.randrange(-128,129),rng.randrange(-128,129),rng.randrange(2)]
        v += [rng.uniform(-50,50) for _ in range(6)]+[0,0,0]
        v += [8,8000,rng.randrange(1,20),rng.randrange(2),rng.randrange(2),rng.randrange(2),rng.randrange(2),rng.randrange(2),rng.uniform(0,3),rng.uniform(0,40),rng.uniform(0,40)]
        v += [rng.uniform(0,32) for _ in range(16)]+[-1/150,0,1/150,1/110,1/80,1/60,1/45,1/35]
        d=(c.c_float*68)(*v)
        for i,(offset,fmt) in enumerate(offsets): original.put(CAR+offset,fmt,d[i] if fmt=='f' else int(d[i]))
        original.put(tune+0x38,'i',int(d[10])); original.put(0x7c4d84,'i',int(d[11])); original.put(CAR+0x46f,'B',int(d[12]))
        original.put(0x853b58,'i',int(d[13])); original.put(0x853b5c,'i',int(d[14])); original.put(0x853b64,'i',int(d[15]))
        original.put(CAR+0x4e0,'i',int(d[16])); original.put(PERFORMANCE+0x174,'i',int(d[17]))
        extra=[(0x452,'B',18),(0x454,'B',19),(0x458,'H',20),(0x460,'i',21),(0x464,'i',22),(0x455,'B',23)]
        extra += [(0x14+i*4,'f',24+i) for i in range(3)]+[(0x58+i*4,'f',27+i) for i in range(3)]
        extra += [(0x550,'f',30),(0x54c,'f',31),(0x548,'f',32)]
        for offset,fmt,i in extra: original.put(CAR+offset,fmt,d[i] if fmt=='f' else int(d[i]))
        for base,offset,fmt,i in [(PERFORMANCE,0xc,'i',33),(PERFORMANCE,0x178,'i',34),(PERFORMANCE,0x14,'i',35),
                                (tune,0x34,'i',37),(tune,0x2c,'i',38),(CAR,0x1a4,'H',39),(tune,0x44,'f',41),
                                (PERFORMANCE,0x1f4,'f',42),(PERFORMANCE,0x1f8,'f',43)]:
            original.put(base+offset,fmt,d[i] if fmt=='f' else int(d[i]))
        original.put(CAR+0x2cc,'i',2 if d[40] else 0)
        original.put(0x7c4bec,'i',0 if d[36] else 2)
        original.put(PERFORMANCE+0x1a4,'8f',*d[44:52]); original.put(PERFORMANCE+0x1c4,'8f',*d[52:60]); original.put(CAR+0x498,'8f',*d[60:68])
        original.call(0x4feb60,floating=False)
        expected=[original.get(CAR+offset,fmt) for offset,fmt in offsets]+[original.get(CAR+offset,fmt) for offset,fmt,i in extra]
        cpp.driverInput(d); actual=list(d[:10])+[d[i] for offset,fmt,i in extra]
        if expected[2]!=v[2]:
            key=f'{gear}->{int(expected[2])}'; transitions[key]=transitions.get(key,0)+1
        if struct.pack('<25f',*expected)!=struct.pack('<25f',*actual):
            failed+=1
            if len(failures)<12: failures.append(dict(case=case,inputs=v,expected=expected,actual=actual))
    report=dict(executable_sha256=original.sha256,cases=16000,transitions=transitions,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(failed!=0)

if __name__=='__main__':
    raise SystemExit(main())
