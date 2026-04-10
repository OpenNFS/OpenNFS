"""Compare original narrowing, lane availability and shoulder score routines."""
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
    cpp.aiRoadScores.argtypes=[c.POINTER(c.c_float),c.c_uint,c.POINTER(c.c_int),c.c_float,c.c_int,c.POINTER(c.c_int)]
    cpp.aiRoadScores.restype=c.c_int
    base=0x30000000; original.cpu.mem_map(base,0x40000)
    original.put(0x64f1a4,'I',base)
    rng=random.Random(0x419d10); failed=0; failures=[]
    boundaries=[294,295,296,320,321,322,359,360,361,519,520,521,540,541,542,1199,1200,1260,1261,1417,1418,1454,1455]
    for case in range(5000):
        count=1600 if case%5==0 else 64
        row=rng.choice(boundaries) if count==1600 else rng.choice([0,63,rng.randrange(count)])
        opposite,reversed_,special=case%2,(case//2)%2,(case//4)%2
        direction=-1 if opposite!=reversed_ else 1
        target=(row+direction*rng.choice([0,1,2,18,19,20,50]))%count
        lane=rng.randrange(14); track=rng.choice([0,10,15,16]); half=c.c_float(rng.uniform(.25,3)).value
        context=(c.c_int*7)(row,target,lane,track,opposite,reversed_,special)
        packed=bytearray(count*0x54); data=[4,4,2,2,10,10,65535]*count
        for index in range(count):
            struct.pack_into('<4f',packed,index*0x54+0x30,10,10,4,4)
            struct.pack_into('<3I',packed,index*0x54+0x44,2,2,65535)
        affected={row,target}|{(row+direction*i)%count for i in range(1,21)}
        for index in affected:
            values=[rng.uniform(.25,8),rng.uniform(.25,8),rng.randrange(5),rng.randrange(5),rng.uniform(0,30),rng.uniform(0,30),rng.choice([65535,65535,rng.randrange(65536)])]
            data[index*7:index*7+7]=values
            struct.pack_into('<4f',packed,index*0x54+0x30,values[4],values[5],values[0],values[1])
            struct.pack_into('<3I',packed,index*0x54+0x44,values[2],values[3],values[6])
        original.cpu.mem_write(base,bytes(packed)); original.cpu.mem_write(CAR,bytes(0x1000))
        original.put(CAR+0xf8,'I',row); original.put(CAR+0x5c4,'i',lane)
        original.put(CAR+0x90,'f',half); original.put(CAR+0x5a9,'B',opposite*2)
        original.put(CAR+0x1f8,'I',special); original.put(0x7c4cf0,'I',reversed_)
        original.put(0x7c4ce4,'i',track); original.put(0x65a9d0,'I',count)
        avoidance=rng.randrange(-2,3); original.put(0x5cce6c,'i',avoidance)
        values=[rng.randrange(-100,101) for _ in range(45)]
        original.put(0x5cce74,'45i',*values)
        original.call(0x41a180,edx=target,floating=False)
        original.call(0x419d10,edx=target,floating=False)
        original.call(0x41a290,floating=False)
        expected=bytes(original.cpu.mem_read(0x5cce74,180))
        expected_avoidance=original.get(0x5cce6c,'i')
        scores=(c.c_int*45)(*values)
        actual_avoidance=cpp.aiRoadScores((c.c_float*len(data))(*data),count,context,half,avoidance,scores)
        if bytes(scores)!=expected or actual_avoidance!=expected_avoidance:
            failed+=1
            if len(failures)<5:
                wanted=struct.unpack('<45i',expected)
                failures.append(dict(case=case,context=list(context),expected_avoidance=expected_avoidance,actual_avoidance=actual_avoidance,differences=[dict(index=i,expected=a,actual=b) for i,(a,b) in enumerate(zip(wanted,scores)) if a!=b]))
    report=dict(executable_sha256=original.sha256,cases=5000,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__': raise SystemExit(main())
