"""Compare the original collision dispatcher with physical walls and recovery enabled."""
import argparse
import ctypes as c
import json
import math
import random
import struct
from pathlib import Path
from oracle_handling import Oracle,CAR,SUPPORTED_SHA256
from oracle_query import make_scene
from unicorn.x86_const import UC_X86_REG_EAX


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable,SUPPORTED_SHA256)
    rows,bounds,polygons,vertices,polygon_memory=make_scene(original)
    for index in range(32,64):
        frame=[0,19661,-26214,0,26214,19661]
        original.put(CAR+0x7000+index*24+12,'6h',*frame)
        polygons[index*23+12:index*23+18]=[v/32768 for v in frame]
    cpp=c.CDLL(str(args.bridge.resolve()))
    routine = cpp.collisionStep
    routine.argtypes=[c.POINTER(c.c_float)]*4
    routine.restype=None
    for block in range(3): original.put(0x5e0b7c+block*0x5e8,'8I',0,1,2,*([0xffffffff]*5))
    for row in range(24):
        original.put(CAR+0x3000+row*0x54+0x24,'3f',1,0,0)
        original.put(CAR+0x3000+row*0x54+0x50,'2B',4,4)
    for polygon in range(96): original.put(CAR+0x7000+polygon*24+4,'4B',1,1,1,1)
    rng=random.Random(0x45cf20)
    failed=0
    failures=[]
    impacts=0
    recoveries=0
    for case in range(5000):
        yaw,roll=rng.uniform(-.3,.3),rng.uniform(-1.6,1.6)
        s,co,sr,cr=math.sin(yaw),math.cos(yaw),math.sin(roll),math.cos(roll)
        basis=[co*cr,sr,-s*cr,-co*sr,cr,s*sr,s,0,co]
        values=[rng.choice([-1,1])*rng.uniform(17,19.9),rng.uniform(-2,2),rng.uniform(140,175)]
        values += [rng.uniform(-80,80),rng.uniform(-5,5),rng.uniform(10,100)]
        values += [rng.uniform(-1,1) for _ in range(3)]+basis
        values += [1,0,0,0,1,0,0,0,1]+[1,.5,2]+[1200,1800,900]+[basis[1],basis[4],basis[7]]
        values += [1200,1/1200,.75,1,rng.uniform(-.2,.5),50,rng.randrange(4),7,0,-1,.87,.5,0]
        values += [0]*8
        values[49]=rng.randrange(2)
        values[46]=int(case%4==0)
        values[18:21]=[rng.uniform(-10,10),rng.uniform(-2,2),rng.uniform(140,175)]
        values[48]=0 if case%2 else rng.uniform(.1,5)
        values[50]=123
        values[52:58]=[rng.uniform(-2,2) for _ in range(6)]
        values += [rng.randrange(2),rng.randrange(-1,4),rng.randrange(2),rng.choice([0,1,4,7]),rng.randrange(2),0,rng.choice([0,0x40,0x80,0xc0]),rng.randrange(2),rng.randrange(2),rng.randrange(2)]
        data=(c.c_float*68)(*values)
        for polygon in range(96):
            flag=[0,14,1][case%3]
            original.put(CAR+0x7000+polygon*24+8,'B',flag); polygons[polygon*23+22]=flag
        for index,offset,count in [(0,8,3),(3,0x14,3),(6,0x58,3),(9,0x34,9),(18,0xA4,9),(27,0x90,3),
                                   (30,0x64,3),(33,0x7C,3),(36,0x20,3),(40,0xDC,1),(41,0x19C,1)]:
            original.put(CAR+offset,str(count)+'f',*data[index:index+count])
        original.put(CAR+0xA0,'I',int(data[42]))
        original.put(CAR+0x1A4,'H',int(data[49]))
        original.put(CAR+6,'B',0)
        original.cpu.mem_write(CAR+0x1a8,bytes(0x24))
        original.put(CAR+7,'B',int(data[46])); original.put(CAR+0xe4,'3f',*data[18:21])
        original.put(CAR+0x1ac,'f',data[48]); original.put(CAR+0x1c8,'I',int(data[50]))
        original.put(CAR+0x1bc,'3f',*data[52:55]); original.put(CAR+0x1b0,'3f',*data[55:58])
        original.put(CAR+0x1D8,'I',0)
        original.put(0x5BFC80,'f',data[39])
        original.put(0x676134,'f',data[46]); original.put(0x676138,'f',data[47])
        original.cpu.mem_write(CAR+0xF8,bytes(0x50))
        original.put(CAR+0xF8,'2I',7,0)
        original.put(CAR+4,'B',int(data[58])); original.put(CAR+6,'B',int(data[65])); original.put(CAR+0x1cc,'i',int(data[59]))
        original.put(CAR+0x800,'I',int(data[61])); original.put(CAR+0x1d4,'I',int(data[64])); original.put(CAR+0x1e8,'I',int(data[67])); original.put(CAR+0x1f8,'I',0)
        original.put(0x82651c,'I',2 if data[60] else 0); original.put(0x8527c4,'I',int(data[62])); original.put(0x7c4d24,'I',int(data[66]))
        original.put(0x6816d4,'I',0); original.put(0x64f194,'I',0)
        for block in range(3): original.put(0x5e05b4+block*0x5e8+0x5a8,'I',0)
        original.call(0x439fe0,edx=CAR+0xf8,floating=False,registers={UC_X86_REG_EAX:CAR+8})
        original.call(0x45e2b0,floating=False,instruction_limit=2000000)
        expected=list(struct.unpack('<6f',original.cpu.mem_read(CAR+8,24)))
        expected+=list(struct.unpack('<3f',original.cpu.mem_read(CAR+0x58,12)))
        expected += [original.get(CAR+0xDC),original.get(CAR+0x1AC)]
        if expected[-1]!=0: impacts+=1
        if expected[:3]!=list(data[:3]): recoveries+=1
        expected += [original.get(CAR+0x1c8,'I'),original.get(CAR+0x1a8,'I')]+list(struct.unpack('<3f',original.cpu.mem_read(CAR+0x1bc,12)))+list(struct.unpack('<3f',original.cpu.mem_read(CAR+0x1b0,12)))
        expected.append(original.get(CAR+0x1cc,'i'))
        routine(data,rows,bounds,polygons)
        actual=list(data[:9])+[data[40],data[48]]
        actual+=list(data[50:58])+[data[59]]
        fmt = '<' + 'f' * len(actual)
        if struct.pack(fmt,*actual)!=struct.pack(fmt,*expected):
            failed+=1
            if len(failures)<10: failures.append(dict(case=case,inputs=values,expected=expected,actual=actual))
    report=dict(executable_sha256=original.sha256,routine='collision_step',
                cases=5000,failed=failed,nonzero_impacts=impacts,recoveries=recoveries,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(bool(failed))


if __name__=='__main__':
    raise SystemExit(main())
