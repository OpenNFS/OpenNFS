"""Compare original two-body collision impulse, events and energy limiting."""
import argparse
import ctypes as c
import json
import math
import random
import struct
from pathlib import Path
from unicorn.x86_const import UC_X86_REG_EBX, UC_X86_REG_EAX
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable',type=Path); ap.add_argument('bridge',type=Path); ap.add_argument('--report',type=Path,required=True)
    mode=ap.add_mutually_exclusive_group()
    mode.add_argument('--separate',action='store_true')
    mode.add_argument('--overlap',choices=['batch','resolve','collect','scenery','roadside'])
    args=ap.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve())); routine=(cpp.bodyRoadsideObjects if args.overlap=='roadside' else cpp.bodyTrackObjects if args.overlap=='scenery' else cpp.bodyPairCollect if args.overlap=='collect' else cpp.bodyPairOverlap if args.overlap=='batch' else cpp.bodyPairResolve) if args.overlap else (cpp.bodyPairSeparate if args.separate else cpp.bodyPairImpulse); routine.argtypes=[c.POINTER(c.c_float)]; routine.restype=None
    rng=random.Random(0x45b4c0); failed=0; failures=[]
    if args.overlap=='roadside':
        for slot in range(256): original.put(0x5cd0bc+slot*24,'I',1)
    for case in range(10000):
        values=[]
        for body in range(2):
            mass=rng.uniform(500,2500); yaw=rng.uniform(-3,3); co=math.cos(yaw); si=math.sin(yaw)
            values += [rng.uniform(-5,5) for _ in range(3)]+[rng.uniform(-50,50) for _ in range(3)]+[rng.uniform(-.5,.5) for _ in range(3)]
            pitch=rng.uniform(-1,1); roll=rng.uniform(-1,1)
            cp,sp,cr,sr=math.cos(pitch),math.sin(pitch),math.cos(roll),math.sin(roll)
            values += [co*cr+si*sp*sr,cp*sr,-si*cr+co*sp*sr,-co*sr+si*sp*cr,cp*cr,si*sr+co*sp*cr,si*cp,-sp,co*cp,mass,1/mass]+[rng.uniform(300,3000) for _ in range(3)]
            values += [rng.uniform(.1,1),rng.randrange(2),rng.randrange(2),body+1]+[rng.uniform(-1,1) for _ in range(7)]+[123,0]
        values += [rng.uniform(-3,3) for _ in range(3)]
        if args.overlap:
            values += [rng.uniform(.3,2.5) for _ in range(6)]+[rng.uniform(-1,1) for _ in range(9)]+[0]
            # Coincident centers reach the iteration cap; nearby bodies exercise
            # repeated contacts, separation, and the final impulse together.
            if case%5==0: values[36:39]=values[:3]
            elif case%5<4: values[36:39]=[values[i]+rng.uniform(-2,2) for i in range(3)]
        if args.overlap=='collect':
            values += [rng.uniform(.5,4),rng.uniform(.5,4)]+[rng.randrange(2) for _ in range(7)]
            # Radius equality must reject the pair, independently of box size.
            if case%11==0: values[36:39]=[values[0]+2,values[1],values[2]]; values[91:93]=[1,1]
        if args.overlap=='scenery':
            values += [rng.uniform(.5,4),rng.randrange(2),rng.randrange(2)]
            values[35]=2  # An earlier event's object reference must be cleared only for a candidate.
        if args.overlap=='roadside': values += [rng.uniform(.5,4),float(rng.randrange(1,5)),rng.choice([1,2,3]),rng.uniform(0,40),rng.uniform(-1,5)]
        d=(c.c_float*len(values))(*values)
        for body in range(2):
            base=CAR+body*0x1000; v=d[body*36:body*36+36]
            original.cpu.mem_write(base,bytes(0x200))
            for offset,start,count in [(8,0,3),(0x14,3,3),(0x58,6,3),(0x34,9,9),(0x64,20,3),(0x1bc,28,3),(0x1b0,31,3)]: original.put(base+offset,str(count)+'f',*v[start:start+count])
            for offset,index in [(0x20,18),(0x24,19),(0x28,23),(0x1ac,27)]:original.put(base+offset,'f',v[index])
            original.put(base+0x1a8,'I',CAR+(int(v[35])-1)*0x1000 if v[35] else 0)
            original.put(base+5,'B',int(v[24])); original.put(base+0x1a4,'H',int(v[25])); original.put(base+0x1c8,'I',int(v[34]))
        original.put(CAR+0x2000,'3f',*d[72:75])
        if args.overlap:
            original.put(CAR+0x90,'3f',*d[75:78]); original.put(CAR+0x1090,'3f',*d[78:81])
            original.put(0x6813c4,'3f',*d[81:84]); original.put(0x681454,'6f',*d[84:90])
        if args.overlap=='collect':
            for base,start in [(CAR,0),(CAR+0x1000,1)]:
                original.put(base+0x9c,'f',d[91+start]); original.put(base+6,'B',int(d[93+start])); original.put(base+0x1e8,'I',int(d[95+start]))
            original.put(0x82651c,'I',2 if d[97] else 0); original.put(0x8527c4,'I',int(d[98])); original.put(0x7c4d24,'I',int(d[99]))
            original.call(0x45d680,floating=False)
            original.call(0x45e1b0,floating=False,registers={UC_X86_REG_EAX:CAR+0x1000})
        if args.overlap=='scenery':
            obj=CAR+0x3000; original.cpu.mem_write(obj,bytes(0x60))
            original.put(obj,'3f',*d[36:39]); original.put(obj+12,'9f',*d[45:54]); original.put(obj+0x38,'3f',*d[78:81]); original.put(obj+0x44,'3f',*d[39:42])
            original.put(obj+0x5c,'I',int(d[92])); original.put(obj+0x30,'I',int(d[93])); original.put(CAR+0x9c,'f',d[91])
            original.put(0x64f194,'I',1); original.put(0x64f1a8,'I',obj)
        if args.overlap=='roadside':
            obj=CAR+0x3000; block=CAR+0x4000
            original.cpu.mem_write(obj,bytes(0x60)); original.put(CAR+0x134,'I',block)
            original.put(block+0x5a8,'I',1); original.put(block+0x5ac,'I',obj)
            # Track records store fixed-point positions. Feed the same quantized
            # values to the port and the executable.
            q=[int(d[36+i]*65536) for i in range(3)]
            original.put(obj,'3i',*q)
            for i in range(3): d[36+i]=q[i]/65536
            original.put(obj+12,'h',int(d[92])*(512 if d[93]==1 else 256 if d[93]==2 else 128))
            original.put(obj+19,'B',1 if d[93]==1 else 3 if d[93]==2 else 2)
            original.put(0x64f3c8,'b',-1)
            original.put(block+0x5a8,'I',3)
            original.put(obj+20,'3i',q[0]+32768,q[1],q[2])
            original.put(obj+32,'h',int(d[92])*(256 if d[93]==1 else 512))
            original.put(obj+39,'B',3 if d[93]==1 else 1)
            # Third record is disabled and must never enter state selection.
            original.put(obj+59,'B',0)
            original.put(CAR+0x9c,'f',d[91]); original.put(CAR+0x19c,'f',d[94]); original.put(CAR+0xdc,'f',d[95]); original.put(CAR+0x80,'f',1)
            # The second synthetic body only supplies object data to the bridge.
            original.put(CAR+0x1008,'3f',*d[36:39])
        original.call((0x45d8c0 if args.overlap=='roadside' else 0x45d740 if args.overlap=='scenery' else 0x45e1b0 if args.overlap=='collect' else 0x45c960 if args.overlap=='batch' else 0x45d610) if args.overlap else 0x45c790 if args.separate else 0x45b4c0,edx=CAR+0x1000,floating=False,registers={UC_X86_REG_EBX:CAR+0x2000},stack_arguments=struct.pack('<3f',*d[72:75]) if args.separate else b'',instruction_limit=2000000 if args.overlap else 100000)
        hit=original.cpu.reg_read(UC_X86_REG_EAX)
        expected=[]
        for body in range(2):
            base=CAR+body*0x1000
            expected+=list(struct.unpack('<3f',original.cpu.mem_read(base+0x14,12)))+list(struct.unpack('<3f',original.cpu.mem_read(base+0x58,12)))
            expected+=[original.get(base+0x1ac)]+list(struct.unpack('<3f',original.cpu.mem_read(base+0x1bc,12)))+list(struct.unpack('<3f',original.cpu.mem_read(base+0x1b0,12)))
            other=original.get(base+0x1a8,'I'); expected += [original.get(base+0x1c8,'I'),((other-CAR)//0x1000+1) if other else 0]
        positions=list(struct.unpack('<3f',original.cpu.mem_read(CAR+8,12)))+list(struct.unpack('<3f',original.cpu.mem_read(CAR+0x1008,12)))
        routine(d)
        actual=list(d[3:9])+list(d[27:36])+list(d[39:45])+list(d[63:72])
        if args.separate or args.overlap:
            expected+=positions; actual+=list(d[0:3])+list(d[36:39])
        if args.overlap:
            expected+=list(struct.unpack('<3f',original.cpu.mem_read(0x6813c4,12)))+list(struct.unpack('<6f',original.cpu.mem_read(0x681454,24)))
            actual+=list(d[81:90])
            if args.overlap=='batch': expected+=[hit]; actual+=[d[90]]
        fmt='<'+str(len(expected))+'f'
        if struct.pack(fmt,*expected)!=struct.pack(fmt,*actual):
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,inputs=values,expected=expected,actual=actual))
    report=dict(executable_sha256=original.sha256,cases=10000,separate=args.separate,overlap=args.overlap,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2)); return int(failed!=0)

if __name__=='__main__': raise SystemExit(main())
