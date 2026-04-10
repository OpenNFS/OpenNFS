"""Execute all three original AI hazard scorers, including moving-object projection."""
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
    cpp.aiHazardScores.argtypes=[c.POINTER(c.c_float),c.c_uint,c.POINTER(c.c_float),c.POINTER(c.c_int),c.POINTER(c.c_float),c.POINTER(c.c_float),c.POINTER(c.c_int)]
    cpp.aiHazardScores.restype=None
    original.put(0x64f1a4,'I',CAR+0x8000); original.put(0x65a9d0,'I',64)
    original.put(0x5ccf50,'80f',0,*[1/(i*.25) for i in range(1,80)])
    original.put(0x86fa88,'I',8); original.put(0x5e05b0,'I',8)
    rng=random.Random(0x41a7d0); failed=0; failures=[]
    for case in range(5000):
        ownrow=rng.randrange(64); lane=rng.randrange(14); mass=c.c_float(rng.uniform(500,2500)).value
        opposite,reversed_=case%2,(case//2)%2
        parameters=(c.c_float*8)(ownrow,lane,opposite,reversed_,mass,1/mass,int(case%3==0),rng.uniform(-100,100))
        initial=list(parameters)
        original.cpu.mem_write(CAR,bytes(0x1000))
        original.put(CAR+0xf8,'I',ownrow); original.put(CAR+0x5c4,'i',lane)
        original.put(CAR+0x5a9,'B',opposite*2); original.put(CAR+0x1f8,'I',int(parameters[6])*16)
        original.put(CAR+0x20,'2f',mass,parameters[5]); original.put(CAR+0x804,'f',parameters[7])
        original.put(0x7c4cf0,'I',reversed_)
        rows=(c.c_float*(64*8))(); packed=bytearray(64*0x54)
        for row in range(64):
            values=[rng.uniform(-100,100) for _ in range(3)]+[rng.uniform(-1,1) for _ in range(3)]+[rng.uniform(.25,10),rng.uniform(.25,10)]
            rows[row*8:row*8+8]=values
            struct.pack_into('<3f',packed,row*0x54,*values[:3]); struct.pack_into('<3f',packed,row*0x54+0x24,*values[3:6])
            struct.pack_into('<2f',packed,row*0x54+0x38,*values[6:])
        original.cpu.mem_write(CAR+0x8000,bytes(packed))
        placed=[]; moving=[]; physical=[]
        for i in range(8):
            row=(ownrow+rng.choice([-16,-15,-14,-13,-1,0,1,13,14,15,16]))%64
            hazardlane=max(0,min(13,lane+rng.randrange(-1,2))); active=rng.randrange(2)
            placed += [row,hazardlane,active]
            original.put(0x87f364+i*0x50,'I',active); original.put(0x87f398+i*0x50,'2i',row,hazardlane)
            point=[c.c_float(rows[row*8+j]+rng.uniform(-15,15)).value for j in range(3)]
            moving += [row,*point,active]
            address=CAR+0x3000+i*0x400
            original.put(0x86fa60+i*4,'I',address); original.put(address+4,'B',active)
            original.put(address+8,'3f',*point); original.put(address+0xf8,'I',row)
            offset=c.c_float(rng.uniform(-20,20)).value
            objectmass=c.c_float(mass*rng.choice([.4999999,.5,.75,.7500001,1,2,rng.uniform(0,4)])).value
            physical += [row,offset,objectmass]
            address=0x5cf3b0+i*0x224
            original.put(address+0x20,'f',objectmass); original.put(address+0xf8,'I',row); original.put(address+0x1a0,'f',offset)
        values=[rng.randrange(-100,101) for _ in range(45)]
        original.put(0x5cce74,'45i',*values)
        for address in [0x41a6b0,0x41a5c0,0x41a7d0]: original.call(address,floating=False)
        expected=bytes(original.cpu.mem_read(0x5cce74,180))+bytes(original.cpu.mem_read(CAR+0x804,4))
        scores=(c.c_int*45)(*values)
        cpp.aiHazardScores(rows,64,parameters,(c.c_int*24)(*placed),(c.c_float*40)(*moving),(c.c_float*24)(*physical),scores)
        actual=bytes(scores)+struct.pack('<f',parameters[7])
        if actual!=expected:
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,context=initial,offsets=[i for i in range(len(actual)) if actual[i]!=expected[i]],expected_speed=struct.unpack('<f',expected[-4:])[0],actual_speed=parameters[7]))
    report=dict(executable_sha256=original.sha256,cases=5000,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__': raise SystemExit(main())
