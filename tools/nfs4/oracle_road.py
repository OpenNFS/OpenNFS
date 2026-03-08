"""Compare recovered High Stakes road-frame height and aerodynamic forces."""
import argparse
import ctypes as c
import json
import math
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, PERFORMANCE, SUPPORTED_SHA256
from unicorn.x86_const import UC_X86_REG_EAX


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.roadForces.argtypes=[c.POINTER(c.c_float)]
    cpp.roadForces.restype=None
    cpp.blendRoadFrames.argtypes=[c.POINTER(c.c_float),c.POINTER(c.c_float),c.c_float,c.POINTER(c.c_float)]
    cpp.blendRoadFrames.restype=None
    rng=random.Random(0x4F60A0)
    failures=[]
    counts={'aerodynamics':0,'height':0,'frame_blend':0}
    for case in range(5000):
        yaw,roll=rng.uniform(-3,3),rng.uniform(-3,3)
        s,co,sr,cr=math.sin(yaw),math.cos(yaw),math.sin(roll),math.cos(roll)
        values=[rng.uniform(-100,100) for _ in range(3)]
        values += [co*cr,sr,-s*cr,-co*sr,cr,s*sr,s,0,co]
        values += [rng.uniform(-1000,1000) for _ in range(6)]
        values += [int(case%5!=0),rng.randrange(2),rng.randrange(2),rng.randrange(2)]
        values += [rng.uniform(.5,1),rng.uniform(0,100),rng.uniform(0,.1),rng.uniform(0,1)]
        data=(c.c_float*27)(*values)
        if case<5: data[7]=[.1,.10000001,-.1,0,1][case]
        for index,offset,count in [(0,0x14,3),(3,0x34,9),(3,0xA4,9),(12,8,3),(15,0xC8,3),
                                   (22,0x80,1),(23,0x19C,1),(25,0x578,1)]:
            original.put(CAR+offset,str(count)+'f',*data[index:index+count])
        original.put(CAR+6,'B',int(data[18]))
        original.put(CAR+0x1A4,'H',int(data[19]))
        original.put(CAR+0x1F8,'I',(0x10 if data[20] else 0)|(0x200 if data[21] else 0))
        original.put(CAR+0x474,'I',PERFORMANCE)
        original.put(PERFORMANCE+0x204,'f',data[24])
        original.call(0x4F60A0,floating=False)
        expected_velocity=list(struct.unpack('<3f',original.cpu.mem_read(CAR+0x14,12)))
        expected_height=original.call(0x4F3DD0)
        cpp.roadForces(data)
        for name,expected,actual in [('aerodynamics',expected_velocity,list(data[:3])),('height',[expected_height],[data[26]])]:
            counts[name]+=1
            if struct.pack('<'+'f'*len(expected),*expected)!=struct.pack('<'+'f'*len(actual),*actual):
                counts[name+'_failed']=counts.get(name+'_failed',0)+1
                if len(failures)<10: failures.append(dict(case=case,routine=name,expected=expected,actual=actual))
        frames=[]
        for _ in range(2):
            q=[rng.uniform(-1,1) for _ in range(4)]
            length=math.sqrt(sum(v*v for v in q))
            x,y,z,w=[v/length for v in q]
            frames.append((c.c_float*9)(1-2*(y*y+z*z),2*(x*y+w*z),2*(x*z-w*y),
                2*(x*y-w*z),1-2*(x*x+z*z),2*(y*z+w*x),2*(x*z+w*y),2*(y*z-w*x),1-2*(x*x+y*y)))
        fraction=c.c_float(rng.random()).value
        original.put(CAR+0x2000,'9f',*frames[0]); original.put(CAR+0x2040,'9f',*frames[1])
        original.call(0x5073F0,edx=CAR+0x2040,floating=False,registers={UC_X86_REG_EAX:CAR+0x2000},
            stack_arguments=struct.pack('<fI',fraction,CAR+0x2080))
        output=(c.c_float*9)()
        cpp.blendRoadFrames(frames[0],frames[1],fraction,output)
        counts['frame_blend']+=1
        if bytes(output)!=original.cpu.mem_read(CAR+0x2080,36):
            counts['frame_blend_failed']=counts.get('frame_blend_failed',0)+1
            if len(failures)<10: failures.append(dict(case=case,routine='frame_blend'))
    report=dict(executable_sha256=original.sha256,counts=counts,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(bool(failures))


if __name__=='__main__':
    raise SystemExit(main())
