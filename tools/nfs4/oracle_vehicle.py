"""Execute the complete High Stakes handling callback and compare persistent state."""
import argparse
import ctypes as c
import json
import math
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, PERFORMANCE, SUPPORTED_SHA256


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable',type=Path); ap.add_argument('bridge',type=Path)
    ap.add_argument('--report',type=Path,required=True); ap.add_argument('--cases',type=int,default=10000)
    ap.add_argument('--player',action='store_true')
    args=ap.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve())); cpp.vehicleHandling.argtypes=[c.c_void_p,c.c_void_p,c.c_void_p,c.POINTER(c.c_float)]; cpp.vehicleHandling.restype=None
    rng=random.Random(0x501860); failures=[]; failed=0
    for case in range(args.cases):
        car=bytearray(0x1000); perf=bytearray(0x300); tune=bytearray(0x100)
        def put(buf,offset,fmt,*v): struct.pack_into('<'+fmt,buf,offset,*v)
        def cf(o,v): put(car,o,'f',v)
        def ci(o,v): put(car,o,'i',v)
        def cb(o,v): put(car,o,'B',v)
        def pf(o,v): put(perf,o,'f',v)
        def pi(o,v): put(perf,o,'i',v)
        weather=rng.randrange(3); gear=rng.randrange(8); airborne=int(case%11==0)
        globals_=[rng.randrange(2),rng.randrange(2),int(case%17!=0),1000,0,rng.randrange(5),rng.randrange(2),rng.randrange(2),rng.randrange(2),0]
        globals_ += [rng.randrange(-1,32) for _ in range(4)]+[0,-9.81,rng.uniform(-2,2)]
        if case%37==0: globals_[15]=1  # No supporting tire load.
        globals_[9]=int(args.player)
        g=(c.c_float*17)(*globals_)
        ci(0x474,PERFORMANCE); ci(0x218,CAR+0x2800); ci(0x1e8,0); ci(0xe0,weather)
        put(car,0x1a4,'H',airborne); cb(0x46f,int(case%23==0)); ci(0x470,int(case%31==0))
        ci(0x1d8,rng.randrange(32)); ci(0x4dc,rng.randrange(2)); ci(0x2cc,rng.randrange(3))
        for o in [0x14,0x18,0x1c,0x434,0x438,0x43c]: cf(o,rng.uniform(-30,100))
        if case%4==0:
            for o in [0x14,0x18,0x1c,0x434,0x438,0x43c]: cf(o,rng.uniform(-.6,.6))
        for o in [0x58,0x5c,0x60,0x440,0x444,0x448]: cf(o,rng.uniform(-.5,.5))
        cf(0x20,rng.uniform(800,2200)); cf(0x74,rng.uniform(.0001,.001)); cf(0x19c,rng.uniform(0,100))
        cf(0xb4,rng.uniform(.4,1)); cf(0x204,rng.uniform(.7,1)); cf(0x4f4,rng.uniform(-50,100)); cf(0x500,rng.uniform(-1,1))
        cf(0x50c,rng.uniform(-200,200)); cf(0x970,rng.random()); cf(0x4d8,rng.uniform(.000001,.0001))
        for o in range(0x518,0x544,4): cf(o,rng.uniform(0,1))
        cf(0x544,rng.uniform(10,1000))
        for o in range(0x558,0x580,4): cf(o,rng.random())
        for o in [0x2d0,0x2d4,0x2d8,0x2dc,0x2e0,0x2e4,0x428,0x42c,0x430]: cf(o,123)
        angle=rng.uniform(-1,1); co=math.cos(angle); si=math.sin(angle)
        pitch=rng.uniform(-.4,.4); roll=rng.uniform(-.4,.4)
        cp,sp,cr,sr=math.cos(pitch),math.sin(pitch),math.cos(roll),math.sin(roll)
        # Columns of yaw * pitch * roll; bank and grade exercise all transforms.
        put(car,0x148,'9f',co*cr+si*sp*sr,cp*sr,-si*cr+co*sp*sr,
            -co*sr+si*sp*cr,cp*cr,si*sr+co*sp*cr,si*cp,-sp,co*cp)
        cb(0x44c,rng.randrange(256)); cb(0x44d,rng.randrange(256)); cb(0x44e,gear if case%3 else rng.randrange(8)); cb(0x44f,rng.randrange(2))
        cb(0x450,rng.randrange(256)); cb(0x451,rng.randrange(256)); cb(0x452,rng.randrange(8)); cb(0x453,gear); cb(0x454,rng.randrange(2)); cb(0x455,rng.randrange(2))
        put(car,0x458,'H',rng.choice([0,0,0,2,10])); ci(0x45c,rng.randrange(385)); ci(0x460,rng.randrange(-128,129)); ci(0x464,rng.randrange(-128,129))
        ci(0x4e0,rng.randrange(500,10000)); ci(0x4e4,1); ci(0x4e8,2); ci(0x4ec,3)
        cf(0x510,rng.uniform(0,10)); cf(0x514,rng.uniform(0,10))
        pi(0xc,8); pi(0x14,rng.randrange(1,20)); pi(0x174,800); pi(0x178,8000); pf(0x17c,90); pi(0x254,rng.choice([0,1,8]))
        ratios=[-150,0,150,110,80,60,45,35]
        for i in range(8):
            pf(0x98+4*i,ratios[i]); cf(0x498+4*i,1/ratios[i] if ratios[i] else 0)
            cf(0x4b8+4*i,-.02 if i==0 else .02); pi(0x18+4*i,rng.randrange(-200,400)); pi(0x38+4*i,rng.randrange(-200,400))
            pf(0x1a4+4*i,rng.uniform(1,30)); pf(0x1c4+4*i,rng.uniform(1,30))
        for i in range(21): pf(0x118+4*i,rng.uniform(100,500))
        for o,v in [(0x184,.5),(0x18c,20),(0x190,.6),(0x1e8,.55),(0x1f0,50),(0x1f4,16),(0x1f8,24),(0x1fc,1500),(0x200,1),(0x204,.01),(0x208,.5),(0x20c,.1),(0x210,2.5)]: pf(o,v)
        put(perf,0x188,'B',rng.randrange(2))
        for o in [0x10,0x20,0x2c,0x34,0x38]: put(tune,o,'i',rng.randrange(2))
        for o in [0x44,0x50,0x54]: put(tune,o,'f',rng.uniform(.5,1.5))
        if args.player:
            cb(5,int(case%13==0)); cf(0x80,rng.choice([.8999999,.9,1])); cf(0xdc,rng.choice([-.1,.19999999,.2,.20000002,.4])); cf(0x2c,rng.uniform(.5,1))
            car[0xa4:0xc8]=car[0x148:0x16c]
            ci(0x2ac,5)  # Original gate disables performance-statistics recording, not physics.
            if case%19==0: g[3]=-1  # Before the race-start tick.
        original.cpu.mem_write(CAR,bytes(car)); original.cpu.mem_write(PERFORMANCE,bytes(perf)); original.cpu.mem_write(CAR+0x2800,bytes(tune))
        for addr,value in [(0x7c4bec,0 if g[0] else 2),(0x7c4bf4,0),(0x7c4d84,int(g[1])),(0x853b58,int(g[2])),(0x853b5c,int(g[3])),(0x853b64,int(g[4])),(0x7c4cd4,int(g[5])),(0x7c4cd0,int(g[6])),(0x7c4d30,int(g[7])),(0x7c4cc8,int(g[8])),(0x7c4d24,1),(0x741cc8,0)]: original.put(addr,'i',value)
        original.put(0x828614,'3f',*g[14:17])
        for i in range(4):
            original.put(CAR+0x328+0x50*i,'I',CAR+0x3000 if g[10+i]>=0 else 0)
            original.put(CAR+0x32c+0x50*i,'I',CAR+0x3100+32*i)
            original.put(CAR+0x3108+32*i,'B',max(0,int(g[10+i])))
        original.call(0x502370 if args.player else 0x501860,floating=False)
        expected=bytes(original.cpu.mem_read(CAR,0x1000))
        actual=c.create_string_buffer(bytes(car)); cpp.vehicleHandling(actual,c.create_string_buffer(bytes(perf)),c.create_string_buffer(bytes(tune)),g)
        fields=[(o,'f') for start,count in [(0x14,3),(0x58,3),(0x2d0,6),(0x428,9),(0x510,10),(0x548,3)] for o in range(start,start+4*count,4)]
        fields += [(o,'i') for o in [0x2cc,0x45c,0x464,0x4e0,0x4e4,0x4e8,0x4ec]]+[(o,'f') for o in [0x50c,0x57c,0x970]]
        fields += [(o,'B') for o in range(0x44c,0x456)]+[(0x458,'H')]
        if args.player: fields += [(o,'f') for o in [0x204,0x500,0x4f4]]
        differences=[]
        for o,fmt in fields:
            n=struct.calcsize(fmt)
            if expected[o:o+n]!=actual.raw[o:o+n]: differences.append([hex(o),struct.unpack_from('<'+fmt,expected,o)[0],struct.unpack_from('<'+fmt,actual.raw,o)[0]])
        if differences:
            failed+=1
            if len(failures)<10: failures.append(dict(case=case,differences=differences))
    report=dict(executable_sha256=original.sha256,cases=args.cases,player=args.player,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2)); return int(failed!=0)

if __name__=='__main__': raise SystemExit(main())
