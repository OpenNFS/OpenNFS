"""Execute original AI transmission, lateral targeting and track speed rules."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, PERFORMANCE, SUPPORTED_SHA256, f32
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EDX, UC_X86_REG_EBX


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable',type=Path); ap.add_argument('bridge',type=Path)
    ap.add_argument('--report',type=Path,required=True)
    args=ap.parse_args()
    original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.aiRoadSpeedLimit.argtypes=[c.c_int,c.c_int]; cpp.aiRoadSpeedLimit.restype=c.c_float
    cpp.aiGears.argtypes=[c.c_void_p,c.c_void_p,c.c_float,c.c_int]; cpp.aiGears.restype=None
    cpp.aiLateralTarget.argtypes=[c.c_void_p,c.c_float,c.c_float]; cpp.aiLateralTarget.restype=None
    cpp.aiMotion.argtypes=[c.c_void_p,c.POINTER(c.c_float)]; cpp.aiMotion.restype=None
    cpp.aiLookahead.argtypes=[c.POINTER(c.c_float),c.POINTER(c.c_float),c.c_uint,c.c_uint,c.c_int,c.c_int]
    cpp.aiLookahead.restype=c.c_float
    cpp.aiStopped.argtypes=[c.c_void_p]; cpp.aiStopped.restype=None
    cpp.aiHeading.argtypes=[c.c_void_p,c.c_void_p,c.POINTER(c.c_float)]; cpp.aiHeading.restype=None
    cpp.aiReverse.argtypes=[c.c_void_p,c.c_int,c.c_int,c.c_int]; cpp.aiReverse.restype=None
    cpp.aiPrepare.argtypes=[c.c_void_p,c.c_int,c.c_int]; cpp.aiPrepare.restype=c.c_int
    counts={}; failures=[]
    def check(name,expected,actual,case):
        counts[name]=counts.get(name,0)+1
        if expected!=actual:
            counts[name+'_failed']=counts.get(name+'_failed',0)+1
            if len(failures)<12:
                differences=[dict(offset=hex(i),expected=expected[i:i+4].hex(),actual=actual[i:i+4].hex())
                    for i in range(0,len(expected),4) if expected[i:i+4]!=actual[i:i+4]]
                failures.append(dict(routine=name,case=case,differences=differences))
    for track in range(-1,21):
        original.put(0x7c4ce4,'i',track)
        for row in range(-1,1801):
            expected=original.call(0x41d600,registers={UC_X86_REG_EAX:row&0xffffffff})
            check('speed_limit',struct.pack('<f',expected),struct.pack('<f',cpp.aiRoadSpeedLimit(track,row)),[track,row])
    rng=random.Random(0x40d2e0)
    for case in range(20000):
        car=bytearray(0x1000); target=bytearray(0x1000)
        def put(buf,offset,fmt,*values): struct.pack_into('<'+fmt,buf,offset,*values)
        put(car,0x5b0,'I',CAR+0x3000); put(car,0x5a9,'B',0x40 if case%2 else 4)
        put(car,0x208,'i',rng.choice([-512,-1,0,1,511,rng.randrange(-512,512)]))
        for buf in [car,target]: put(buf,8,'3f',*[rng.uniform(-1000,1000) for _ in range(3)])
        put(target,0x14,'3f',*[rng.uniform(-100,100) for _ in range(3)])
        put(target,0x818,'f',rng.uniform(-20,20))
        original.cpu.mem_write(CAR,bytes(car)); original.cpu.mem_write(CAR+0x3000,bytes(target))
        original.call(0x40dfa0,floating=False)
        native=c.create_string_buffer(bytes(car)); headings=(c.c_float*3)()
        cpp.aiHeading(native,c.create_string_buffer(bytes(target)),headings)
        expected=bytes(original.cpu.mem_read(CAR,len(car)))+bytes(original.cpu.mem_read(0x5ccb2c,12))
        check('heading',expected,native.raw[:len(car)]+bytes(headings),case)
        tick=rng.randrange(10000); command=rng.choice([-1,0,1,2]); duration=rng.choice([0,1,100])
        put(car,0x834,'i',case%2); put(car,0x5a8,'B',rng.randrange(256))
        put(car,0x830,'i',tick+rng.choice([-1,0,1])); put(car,0x828,'f',rng.uniform(-20,20))
        original.put(0x853b5c,'i',tick); original.cpu.mem_write(CAR,bytes(car))
        original.call(0x40d080 if command<0 else 0x40cf60,floating=False,
            registers={UC_X86_REG_EDX:max(command,0),UC_X86_REG_EBX:duration})
        native=c.create_string_buffer(bytes(car)); cpp.aiReverse(native,command,duration,tick)
        check('reverse',bytes(original.cpu.mem_read(CAR,len(car))),native.raw[:len(car)],case)
    for case in range(20000):
        car=bytearray(0x1000)
        def put(offset,fmt,*values): struct.pack_into('<'+fmt,car,offset,*values)
        put(0x474,'I',PERFORMANCE)
        put(5,'B',case%3==0); put(0x5a8,'B',4 if case%7==0 else 0)
        running=case%2; idle=rng.randrange(500,1500)
        put(0x80,'f',rng.choice([.8,.9,1])); put(0xdc,'f',rng.choice([0,.2,.3])); put(0x2c,'f',rng.uniform(.1,1))
        # Active remote states 0/2/3 transform local motion then return without
        # invoking a controller, so the full original callback can be compared.
        put(0x1f9,'B',2); put(0x800,'i',rng.choice([0,2,3])); put(0x1a4,'H',(case//2)%2)
        for offset,count in [(0x34,9),(0xa4,9),(0x14,3),(0x58,3),(0x434,3),(0x440,3)]:
            put(offset,str(count)+'f',*[rng.uniform(-1,1) for _ in range(count)])
        put(0xb4,'f',rng.choice([.4,.5,1]))
        for offset in [0x2cc,0x4e0,0x4e4,0x4ec]: put(offset,'i',rng.randrange(10000))
        for offset in [0x500,0x510,0x514]: put(offset,'f',rng.random())
        original.put(PERFORMANCE+0x174,'i',idle); original.put(0x853b58,'i',running)
        original.cpu.mem_write(CAR,bytes(car)); original.call(0x40ff70,floating=False)
        native=c.create_string_buffer(bytes(car)); dispatch=cpp.aiPrepare(native,idle,running)
        check('preparation',bytes(original.cpu.mem_read(CAR,len(car))),native.raw[:len(car)],case)
        if dispatch!=0: raise AssertionError('expected no controller for inactive remote state')
    for case in range(10000):
        count=rng.randrange(2,65); row=case%count; opposite=case%2; reversed_=(case//2)%2
        velocity=(c.c_float*3)(*[rng.uniform(-100,100) for _ in range(3)])
        right=(c.c_float*(count*3))(*[rng.uniform(-1,1) for _ in range(count*3)])
        original.put(0x64f1a4,'I',CAR+0x3000); original.put(0x65a9d0,'I',count)
        for index in range(count): original.put(CAR+0x3000+index*0x54+0x24,'3f',*right[index*3:index*3+3])
        original.put(CAR+0x14,'3f',*velocity); original.put(CAR+0xf8,'I',row)
        original.put(CAR+0x5a9,'B',opposite*2); original.put(0x7c4cf0,'I',reversed_)
        expected=original.call(0x40dd90)
        actual=cpp.aiLookahead(velocity,right,count,row,opposite,reversed_)
        check('lookahead',struct.pack('<f',expected),struct.pack('<f',actual),case)
    for case in range(20000):
        car=bytearray(0x1000)
        def put(offset,fmt,*values): struct.pack_into('<'+fmt,car,offset,*values)
        for offset,count,scale in [(0x34,9,1),(0x14,3,100),(0x58,3,3),(0x434,3,100),(0x440,3,3)]:
            put(offset,str(count)+'f',*[rng.uniform(-scale,scale) for _ in range(count)])
        put(0x1a4,'H',int(case%7==0))
        put(0x80,'f',rng.choice([f32(.9),struct.unpack('<f',struct.pack('<I',0x3f666665))[0],1,rng.uniform(-1,1)]))
        put(0x19c,'f',rng.choice([0,22.3515,rng.uniform(0,100)]))
        for offset in [0x510,0x514,0x500]: put(offset,'f',rng.random())
        for offset in [0x464,0x4e4,0x4ec]: put(offset,'i',rng.randrange(1000))
        for offset in [0x450,0x451]: put(offset,'B',rng.randrange(256))
        for offset in [0x454,0x455]: put(offset,'B',rng.randrange(2))
        original.cpu.mem_write(CAR,bytes(car)); original.call(0x40e340,floating=False)
        native=c.create_string_buffer(bytes(car)); cpp.aiStopped(native)
        check('stopped',bytes(original.cpu.mem_read(CAR,len(car))),native.raw[:len(car)],case)
    for case in range(20000):
        car=bytearray(0x1000); perf=bytearray(0x300)
        def put(buf,offset,fmt,*values): struct.pack_into('<'+fmt,buf,offset,*values)
        track=rng.randrange(19); row=rng.randrange(1800)
        original.put(0x7c4ce4,'i',track)
        speed_limit=cpp.aiRoadSpeedLimit(track,row)
        speed=f32(rng.uniform(0,100)); desired=f32(rng.uniform(-100,120))
        if case%7==0: desired=f32(speed_limit+10)
        if case%11==0: desired=f32(speed+20)
        elapsed=rng.randrange(1,9)
        put(car,0x474,'I',PERFORMANCE); put(car,0xf8,'I',row)
        put(car,0x804,'f',desired); put(car,0x824,'f',speed)
        put(car,0x834,'i',int(case%5==0)); put(car,0x5d8,'i',rng.choice([0,0,-1,1,10,30]))
        put(car,0x4e0,'i',rng.randrange(0,12000))
        put(car,0x453,'B',rng.randrange(8)); put(car,0x44e,'B',rng.randrange(8))
        put(perf,0xc,'i',rng.randrange(3,9)); put(perf,0x14,'i',rng.randrange(0,40))
        put(perf,0x174,'2i',rng.randrange(500,1500),rng.randrange(4000,10000))
        put(perf,0x98,'8f',-150,0,150,110,80,60,45,35)
        original.cpu.mem_write(CAR,bytes(car)); original.cpu.mem_write(PERFORMANCE,bytes(perf))
        original.put(0x5cca44,'i',elapsed)
        original.call(0x40d2e0,floating=False)
        actual=c.create_string_buffer(bytes(car))
        cpp.aiGears(actual,c.create_string_buffer(bytes(perf)),speed_limit,elapsed)
        check('gears',bytes(original.cpu.mem_read(CAR,len(car))),actual.raw[:len(car)],case)

        requested=f32(rng.uniform(-20,20)); applied=f32(rng.uniform(-20,20))
        if case%11==0: applied=requested
        change=f32(rng.choice([0,.2,1,40]))
        profile=f32(rng.uniform(-20,20)); disabled=case%5==0
        put(car,0x808,'f',requested); put(car,0x828,'f',applied)
        put(car,0x5a9,'B',0x80 if case%3==0 else 0); put(car,0x5aa,'B',case%2)
        original.cpu.mem_write(CAR,bytes(car))
        original.put(0x5ccf3c,'i',int(disabled)); original.put(0x5cd098,'I',CAR+0x3000)
        original.put(CAR+0x3000+row*4,'f',profile)
        original.call(0x40fe70,floating=False,stack_arguments=struct.pack('<f',change))
        actual=c.create_string_buffer(bytes(car)); cpp.aiLateralTarget(actual,change,0 if disabled else profile)
        check('lateral_target',bytes(original.cpu.mem_read(CAR,len(car))),actual.raw[:len(car)],case)

        for offset,count,scale in [(0x34,9,1),(0xa4,9,1),(0x14,3,100),(0x58,3,3),(0x428,3,10),(0x2dc,3,5)]:
            put(car,offset,str(count)+'f',*[rng.uniform(-scale,scale) for _ in range(count)])
        put(car,0x464,'i',rng.randrange(-128,129)); put(car,0x1f9,'B',2 if case%3==0 else 0)
        globals_=(c.c_float*7)(*[rng.uniform(-10,10) for _ in range(3)],
            rng.choice([1/32,1/16,1/8]),rng.randrange(1,9),rng.choice([0,.5,.98,1,1.2]),rng.uniform(-.5,.5))
        original.cpu.mem_write(CAR,bytes(car))
        original.put(0x5ccb3c,'3f',*globals_[:3]); original.put(0x5cca40,'f',globals_[3])
        original.put(0x5cca44,'i',int(globals_[4])); original.put(0x5ccb38,'f',globals_[5]); original.put(0x5ccb30,'f',globals_[6])
        original.call(0x40e0a0,floating=False)
        actual=c.create_string_buffer(bytes(car)); cpp.aiMotion(actual,globals_)
        check('motion',bytes(original.cpu.mem_read(CAR,len(car))),actual.raw[:len(car)],case)
    report=dict(executable_sha256=original.sha256,counts=counts,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(bool(failures))


if __name__=='__main__': raise SystemExit(main())
