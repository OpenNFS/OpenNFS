"""Compare original AI road lookahead and target vectors without code stubs."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ESI


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable',type=Path); ap.add_argument('bridge',type=Path)
    ap.add_argument('--report',type=Path,required=True)
    args=ap.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.aiRoadTarget.argtypes=[c.c_void_p,c.POINTER(c.c_float),c.c_uint,c.c_int,c.c_int,c.c_int,c.POINTER(c.c_float)]
    cpp.aiRoadTarget.restype=c.c_uint
    cpp.aiProfileRoadTarget.argtypes=[c.c_void_p,c.POINTER(c.c_float),c.c_uint,c.c_int,c.c_int,c.POINTER(c.c_float),c.c_void_p,c.c_int,c.POINTER(c.c_float)]
    cpp.aiProfileRoadTarget.restype=None
    cpp.aiChooseTarget.argtypes=cpp.aiProfileRoadTarget.argtypes[:-1]+[c.c_int,c.c_int,c.POINTER(c.c_float)]
    cpp.aiChooseTarget.restype=None
    recovery_calls=[]
    original.cpu.hook_add(UC_HOOK_CODE,lambda cpu,address,size,data: recovery_calls.append(address),begin=0x448fc0,end=0x448fc0)
    rng=random.Random(0x41b2d0); counts={}; failures=[]
    for case in range(5000):
        count=600 if case%3==0 else 32
        row=rng.choice([0,count-1,rng.randrange(count)])
        if count==600: row=rng.choice([515,516,517,527,528,548,549,565,566,row])
        track=10 if case%2 else 0; reversed_=case%2
        car=bytearray(0x1000)
        def put(offset,fmt,*values): struct.pack_into('<'+fmt,car,offset,*values)
        put(0xf8,'I',row); put(0x5ec,'I',rng.randrange(count))
        put(0x824,'f',rng.choice([0,15,30,100,rng.uniform(0,150)]))
        put(0x818,'f',rng.uniform(-5,5))
        put(0x828,'f',rng.uniform(-20,20)); put(0x834,'I',case%2)
        put(0x5a9,'B',2 if (case//2)%2 else 0)
        put(8,'3f',*[rng.uniform(-1000,1000) for _ in range(3)])
        put(0xa4,'3f',*[rng.uniform(-1,1) for _ in range(3)])
        rows=(c.c_float*(count*6))(); packed=bytearray(count*0x54)
        for index in range(count):
            values=[rng.uniform(-1000,1000) for _ in range(3)]+[rng.uniform(-1,1) for _ in range(3)]
            if case%4==0: values[3:]=[0,0,1]
            for axis,value in enumerate(values): rows[index*6+axis]=value
            struct.pack_into('<3f',packed,index*0x54,*rows[index*6:index*6+3])
            struct.pack_into('<3f',packed,index*0x54+0x18,*rows[index*6+3:index*6+6])
        original.cpu.mem_write(CAR+0x2000,bytes(packed))
        for address,value in [(0x64f1a4,CAR+0x2000),(0x65a9d0,count),(0x7c4cf0,reversed_),(0x7c4ce4,track)]: original.put(address,'I',value)
        for routine,(address,name) in enumerate([(0x41ca10,'speed_target'),(0x41b2d0,'road_scan'),(0x41b6d0,'normal_target'),(0x41b7e0,'specified_target')]):
            original.cpu.mem_write(CAR,bytes(car))
            original.call(address,floating=False,registers={UC_X86_REG_ESI:CAR+0x1100},
                stack_arguments=struct.pack('<fii',1.7,4,20) if routine==0 else b'')
            native=c.create_string_buffer(bytes(car)); output=(c.c_float*3)()
            selected=cpp.aiRoadTarget(native,rows,count,reversed_,track,routine,output)
            expected=struct.pack('<I',original.cpu.reg_read(UC_X86_REG_EAX)) if routine<2 else bytes(original.cpu.mem_read(CAR+0x1100,12))
            actual=struct.pack('<I',selected) if routine<2 else bytes(output)
            expected+=bytes(original.cpu.mem_read(CAR,len(car))); actual+=native.raw[:len(car)]
            counts[name]=counts.get(name,0)+1
            if expected!=actual and len(failures)<10: failures.append(dict(case=case,routine=name,expected=expected[:12].hex(),actual=actual[:12].hex()))
        offsets=(c.c_float*count)(*[rng.uniform(-5,5) for _ in range(count)])
        lanes=bytearray(rng.choice([0,7,0x10,0x70,0xf0]) for _ in range(count))
        lanes[row]=0x70
        disabled=case%7==0
        original.cpu.mem_write(CAR+0x1000,bytes(offsets)); original.cpu.mem_write(CAR+0x1a00,bytes(lanes))
        for address,value in [(0x5ccf3c,int(disabled)),(0x5cd098,CAR+0x1000),(0x5cd094,CAR+0x1a00)]: original.put(address,'I',value)
        original.cpu.mem_write(CAR,bytes(car))
        original.call(0x41b400,floating=False,registers={UC_X86_REG_ESI:CAR+0x1d00})
        native=c.create_string_buffer(bytes(car)); output=(c.c_float*3)()
        cpp.aiProfileRoadTarget(native,rows,count,reversed_,track,offsets,c.create_string_buffer(bytes(lanes)),disabled,output)
        expected=bytes(original.cpu.mem_read(CAR+0x1d00,12))+bytes(original.cpu.mem_read(CAR,len(car)))
        actual=bytes(output)+native.raw[:len(car)]
        counts['profile_target']=counts.get('profile_target',0)+1
        if expected!=actual and len(failures)<10: failures.append(dict(case=case,routine='profile_target',expected=expected[:12].hex(),actual=actual[:12].hex()))
        put(0x5a9,'B',(car[0x5a9]&2)|rng.choice([0,0,0,8,16,128]))
        put(0x1f9,'B',2 if case%9==0 else 0); put(0x5a8,'B',case%2)
        put(0x5c4,'i',rng.randrange(-2,16)); put(0x5e4,'i',rng.choice([0,4,5,8,9]))
        put(0x838,'i',rng.choice([0,31,32,999,1000,1001])); put(0x43c,'f',rng.choice([-3,-2,0,2,3,10]))
        put(0x824,'f',rng.choice([0,9,10,11,40])); put(0x5ec,'I',rng.choice([0,row,rng.randrange(count)]))
        left=rng.randrange(1,4); right=rng.randrange(1,4)
        original.put(CAR+0x2000+row*0x54+0x44,'2i',left,right)
        original.put(0x853b58,'I',0)  # Recovery routine runs, but the stopped race gates placement.
        original.cpu.mem_write(CAR,bytes(car)); recovery_calls.clear()
        original.call(0x41b8b0,floating=False,registers={UC_X86_REG_ESI:CAR+0x1d00})
        native=c.create_string_buffer(bytes(car)); output=(c.c_float*5)()
        cpp.aiChooseTarget(native,rows,count,reversed_,track,offsets,c.create_string_buffer(bytes(lanes)),disabled,left,right,output)
        # The early recovery branch never initializes its local target vector.
        # Compare decisions/counters there, not indeterminate stack bytes.
        expected=(bytes(original.cpu.mem_read(CAR+0x1d00,12)) if output[3] else b'')+bytes(original.cpu.mem_read(CAR,len(car)))+struct.pack('<I',len(recovery_calls))
        actual=(bytes(output)[:12] if output[3] else b'')+native.raw[:len(car)]+struct.pack('<I',int(output[4]))
        counts['target_policy']=counts.get('target_policy',0)+1
        if expected!=actual and len(failures)<10: failures.append(dict(case=case,routine='target_policy',expected=expected[:12].hex(),actual=actual[:12].hex()))
    report=dict(executable_sha256=original.sha256,counts=counts,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(bool(failures))


if __name__=='__main__': raise SystemExit(main())
