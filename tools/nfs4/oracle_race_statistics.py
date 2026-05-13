"""Compare the original race-statistics callback, including lap and finish gates."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
from oracle_handling import Oracle, CAR, PERFORMANCE, SUPPORTED_SHA256, f32


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.raceStatistics.argtypes=[c.POINTER(c.c_int),c.POINTER(c.c_float),c.POINTER(c.c_int),c.c_float,c.c_float]
    cpp.raceStatistics.restype=None
    # Only the CRT thread-data provider is replaced. Its RNG implementation runs unchanged.
    tls=CAR+0x4000
    provider=CAR+0x5000
    original.cpu.mem_write(provider,b'\xb8'+struct.pack('<I',tls)+b'\xc3')
    original.put(0x5c5f4c,'I',provider)
    original.put(CAR+0x474,'I',PERFORMANCE)
    original.put(0x661a88,'I',CAR)
    original.put(0x661a8c,'I',CAR+0x6000)
    original.put(0x7c4d4c,'i',2)
    original.put(0x7c4d54,'i',0)
    rng=random.Random(0x52b400)
    offsets=[0x22c,None,None,0x234,0x224,0x21c,0x220,0x2ac,None]+list(range(0x238,0x258,4))
    cases=10000
    for case in range(cases):
        laps=rng.randrange(8)
        status=rng.randrange(5)
        state=[laps,100,1234,rng.randrange(-1000,1000),rng.randrange(300),rng.randrange(2400),20,status,rng.randrange(2)]
        state += [rng.randrange(5000) for _ in range(8)] + [0]
        speeds=[f32(rng.uniform(0,100)) for _ in range(9)]
        flags=rng.choice([0,1,9,0x81,0x201,0x209])
        seed=rng.randrange(2**32)
        next_seed=(seed*0x41c64e6d+0x3039)&0xffffffff
        value=(next_seed>>16)&0x7fff
        inputs=[rng.randrange(100,10000),100,rng.randrange(1,9),rng.randrange(300),300,
                laps+rng.randrange(2),rng.randrange(3),rng.randrange(5),rng.randrange(8),rng.randrange(2400),
                rng.randrange(5000),flags,rng.randrange(2),rng.randrange(2),rng.randrange(2),value]
        speed,maximum=f32(rng.uniform(-30,150)),f32(rng.uniform(50,110))
        for index,offset in enumerate(offsets):
            if offset is not None: original.put(CAR+offset,'i',state[index])
        original.put(CAR+0x230,'i',state[2] if status==3 else state[1])
        original.put(CAR+0x46f,'B',state[8])
        original.put(CAR+0x27c,'9f',*speeds)
        for offset,value in [(0x1fc,inputs[5]),(0x200,inputs[6]),(0xf8,inputs[3]),(0x1e8,inputs[8]),(0x7f8,inputs[9])]:
            original.put(CAR+offset,'i',value)
        original.put(CAR+0x1f8,'H',flags)
        original.put(CAR+0x43c,'f',speed)
        original.put(PERFORMANCE+0x180,'f',maximum)
        original.put(CAR+0x2a4,'i',1 if inputs[14] else 2)
        original.put(CAR+0x6000+0x2a4,'i',2 if inputs[14] else 1)
        original.put(CAR+0x6000+0x238+laps*4,'i',inputs[10])
        for address,value in [(0x853b5c,inputs[0]),(0x853b64,inputs[1]),(0x7c4cec,inputs[2]),
                              (0x65a9d0,inputs[4]),(0x7c4bec,inputs[7]),(0x7c4cf0,inputs[12]),
                              (0x7c4bf4,3 if inputs[13] else 0),(0x7c4ca0,1)]:
            original.put(address,'i',value)
        original.put(tls+12,'I',seed)
        original.call(0x52b400,floating=False)
        native=(c.c_int*18)(*state)
        native_speeds=(c.c_float*9)(*speeds)
        cpp.raceStatistics(native,native_speeds,(c.c_int*16)(*inputs),speed,maximum)
        for index,offset in enumerate(offsets):
            if offset is not None and original.get(CAR+offset,'i')!=native[index]:
                raise AssertionError((case,index,original.get(CAR+offset,'i'),native[index],inputs))
        timing=native[2] if native[7]==3 else native[1]
        if original.get(CAR+0x230,'i')!=timing: raise AssertionError(('timing',case))
        if original.get(CAR+0x46f,'B')!=native[8]: raise AssertionError(('stop',case))
        expected_calls=int(original.get(tls+12,'I')!=seed)
        if native[17]!=expected_calls: raise AssertionError(('random scheduling',case))
        for i in range(9):
            if struct.pack('<f',original.get(CAR+0x27c+i*4)) != struct.pack('<f',native_speeds[i]):
                raise AssertionError(('speed',case,i,original.get(CAR+0x27c+i*4),native_speeds[i]))
    report=dict(executable_sha256=original.sha256,cases=cases,mismatches=0,
                comparison='integer fields and binary32 speeds',stubs=['CRT thread-data provider; original RNG retained'])
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report))


if __name__=='__main__':main()
