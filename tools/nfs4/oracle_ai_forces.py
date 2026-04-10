"""Compare complete original AI acceleration/braking routines, without stubs."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from unicorn import UC_HOOK_CODE
from oracle_handling import Oracle, CAR, PERFORMANCE, SUPPORTED_SHA256


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable',type=Path); ap.add_argument('bridge',type=Path)
    ap.add_argument('--report',type=Path,required=True)
    args=ap.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.aiSurfaceGrip.argtypes=[c.c_uint,c.c_uint,c.c_int]; cpp.aiSurfaceGrip.restype=c.c_float
    cpp.aiBraking.argtypes=[c.c_void_p,c.c_void_p,c.c_float]; cpp.aiBraking.restype=c.c_float
    cpp.aiAcceleration.argtypes=[c.c_void_p,c.c_void_p,c.POINTER(c.c_int)]; cpp.aiAcceleration.restype=c.c_float
    cpp.aiNormalDriving.argtypes=[c.c_void_p,c.c_void_p,c.POINTER(c.c_int),c.c_float,c.c_float,c.c_int,c.POINTER(c.c_float)]
    cpp.aiNormalDriving.restype=None
    original.call(0x40cd20,floating=False)
    cpp.aiSlowDriving.argtypes=[c.c_void_p,c.c_void_p,c.POINTER(c.c_int),c.c_float,c.POINTER(c.c_float)]
    cpp.aiSlowDriving.restype=None
    cpp.aiRecoveryDriving.argtypes=[c.c_void_p,c.c_void_p,c.POINTER(c.c_int),c.c_float,c.POINTER(c.c_uint),c.c_uint,c.POINTER(c.c_float)]
    cpp.aiRecoveryDriving.restype=None
    cpp.aiSlidingDriving.argtypes=cpp.aiRecoveryDriving.argtypes
    cpp.aiSlidingDriving.restype=None
    cpp.aiDrivingStep.argtypes=[c.c_void_p,c.c_void_p,c.POINTER(c.c_int),c.c_void_p,c.c_uint,c.c_int,c.c_int,c.POINTER(c.c_uint),c.c_int]
    cpp.aiDrivingStep.restype=c.c_int
    cpp.aiController.argtypes=[c.c_void_p,c.c_void_p,c.POINTER(c.c_int),c.c_void_p,c.c_uint,c.c_int,c.c_int,c.c_int,c.POINTER(c.c_uint)]
    cpp.aiController.restype=c.c_int
    selected_modes=[]
    mode_addresses={0x40e610:0,0x40eba0:1,0x40ee90:2,0x40f570:3}
    for address in mode_addresses:
        original.cpu.hook_add(UC_HOOK_CODE,lambda cpu,address,size,data: selected_modes.append(mode_addresses[address]),begin=address,end=address)
    mode_counts={}
    counts={}; failures=[]
    def check(name,expected,actual,case):
        counts[name]=counts.get(name,0)+1
        if expected!=actual:
            counts[name+'_failed']=counts.get(name+'_failed',0)+1
            if len(failures)<12:
                differences=[dict(offset=hex(i),expected=expected[i:i+4].hex(),actual=actual[i:i+4].hex())
                    for i in range(0,len(expected),4) if expected[i:i+4]!=actual[i:i+4]]
                failures.append(dict(routine=name,case=case,differences=differences))
    for surface in range(24):
        for weather in range(3):
            for blend in range(2):
                original.put(CAR+0x1d8,'I',surface); original.put(CAR+0xe0,'I',weather); original.put(CAR+0x4dc,'I',blend)
                expected=original.call(0x40d650)
                check('surface_grip',struct.pack('<f',expected),struct.pack('<f',cpp.aiSurfaceGrip(surface,weather,blend)),[surface,weather,blend])
    rng=random.Random(0x40d910)
    for case in range(20000):
        car=bytearray(0x1000); perf=bytearray(0x500)
        def put(buf,offset,fmt,*values): struct.pack_into('<'+fmt,buf,offset,*values)
        for offset,value in [(0x474,PERFORMANCE),(0x218,CAR+0x2800),(0x1d8,rng.randrange(24)),
            (0xe0,rng.randrange(3)),(0x4dc,rng.randrange(2)),(0xf4,rng.choice([99,100,101,1000])),
            (0xf8,rng.randrange(1000)),(0x690,rng.randrange(-1,2)),(0x800,rng.randrange(3))]: put(car,offset,'I',value&0xffffffff)
        flags=rng.randrange(256) | (0x200 if case%2 else 0)
        put(car,0x1f8,'I',flags); put(car,0x7fc,'h',rng.choice([-32768,-20,-11,-10,-6,-5,0,5,6,10,11,20,32767]))
        speed=rng.choice([0,.5,1.5,2.5,110,111,112,rng.uniform(0,130)])
        for offset,value in [(0x824,speed),(0x804,rng.choice([0,rng.uniform(-100,100)])),(0x43c,rng.uniform(-30,100)),
            (0x6e4,rng.uniform(40,120)),(0x81c,rng.uniform(.5,2)),(0x50,rng.uniform(-1,1)),
            (0x578,rng.choice([0,rng.random()])),(0x57c,rng.random()),(0x560,rng.random()),(0x564,rng.random())]: put(car,offset,'f',value)
        put(car,0x451,'B',rng.choice([0,255,128]))
        for offset,value in [(0x180,rng.uniform(40,120)),(0x184,rng.random()),(0x18c,rng.uniform(1,30)),(0x20c,rng.uniform(.1,2))]: put(perf,offset,'f',value)
        put(perf,0x2a4,'112f',*[rng.uniform(0,30) for _ in range(112)])
        row=struct.unpack_from('<i',car,0xf8)[0]
        g=(c.c_int*5)(rng.randrange(4),rng.randrange(3),rng.randrange(3),rng.randrange(3),row+rng.choice([-20,-19,-8,-7,0,7,8,19,20]))
        for address,value in [(0x7c4cd4,g[0]),(0x7c4d10,g[1]),(0x82651c,g[2]),(0x5abc88,g[3]),
                              (0x7c4d1c,0),(0x7c4d20,2),(0x661d08,CAR+0x9000)]: original.put(address,'I',value)
        original.put(CAR+0x90f8,'i',g[4]); original.put(CAR+0x286c,'I',0)
        original.cpu.mem_write(CAR,bytes(car)); original.cpu.mem_write(PERFORMANCE,bytes(perf))
        expected=original.call(0x40d910)
        expected=struct.pack('<f',expected)+bytes(original.cpu.mem_read(CAR,len(car)))
        native=c.create_string_buffer(bytes(car)); force=cpp.aiAcceleration(native,c.create_string_buffer(bytes(perf)),g)
        check('acceleration',expected,struct.pack('<f',force)+native.raw[:len(car)],case)
        error=c.c_float(rng.choice([-.5,.5,-5,0,rng.uniform(-20,20)])).value
        original.cpu.mem_write(CAR,bytes(car))
        expected=original.call(0x40d550,stack_arguments=struct.pack('<f',error))
        expected=struct.pack('<f',expected)+bytes(original.cpu.mem_read(CAR,len(car)))
        native=c.create_string_buffer(bytes(car)); force=cpp.aiBraking(native,c.create_string_buffer(bytes(perf)),error)
        check('braking',expected,struct.pack('<f',force)+native.raw[:len(car)],case)
        # Execute the full normal controller, including its actual road lookup
        # and acceleration/braking dependencies; no executable functions replaced.
        row=case%24; reversed_=case%2
        put(car,0xf8,'I',row); put(car,0x5a9,'B',2 if (case//2)%2 else 0)
        for offset,value in [(0x19c,speed),(0x818,rng.uniform(-20,20)),(0x828,rng.uniform(-20,20)),
            (0x820,rng.uniform(-100,100)),(0x444,rng.uniform(-2,2)),
            (0x558,rng.random()),(0x55c,rng.random()),(0x568,rng.random()),(0x56c,rng.random())]: put(car,offset,'f',value)
        put(perf,0x1fc,'2f',rng.uniform(.1,4),rng.uniform(.1,4))
        heading=c.c_float(rng.uniform(-.5,.5)).value
        lookahead=c.c_float(rng.uniform(-30,30)).value
        put(car,0x14,'3f',lookahead,0,0)
        original.put(0x64f1a4,'I',CAR+0x3000); original.put(0x65a9d0,'I',24)
        for index in range(24): original.put(CAR+0x3000+index*0x54+0x24,'3f',1,0,0)
        original.put(0x7c4cf0,'I',reversed_); original.put(0x5ccb30,'f',heading)
        original.cpu.mem_write(CAR,bytes(car)); original.cpu.mem_write(PERFORMANCE,bytes(perf))
        original.call(0x40e610,floating=False)
        expected=bytes(original.cpu.mem_read(CAR,len(car)))+bytes(original.cpu.mem_read(0x5ccb3c,12))+bytes(original.cpu.mem_read(0x5ccb38,4))
        native=c.create_string_buffer(bytes(car)); road=(c.c_float*4)()
        cpp.aiNormalDriving(native,c.create_string_buffer(bytes(perf)),g,heading,lookahead,reversed_,road)
        check('normal_driving',expected,native.raw[:len(car)]+bytes(road),case)
        put(car,0x834,'I',case%2)
        put(car,0x43c,'f',rng.choice([0,-1,1,-10,8.9406,rng.uniform(-30,30)]))
        put(car,0x434,'f',rng.uniform(-3,3)); put(car,0x438,'f',rng.uniform(-1,1))
        put(car,0x34,'9f',*[rng.uniform(-1,1) for _ in range(9)])
        put(car,0x58,'3f',*[rng.uniform(-3,3) for _ in range(3)])
        put(perf,0x210,'f',rng.uniform(2,10))
        original.cpu.mem_write(CAR,bytes(car)); original.cpu.mem_write(PERFORMANCE,bytes(perf))
        original.call(0x40eba0,floating=False)
        expected=bytes(original.cpu.mem_read(CAR,len(car)))+bytes(original.cpu.mem_read(0x5ccb3c,12))+bytes(original.cpu.mem_read(0x5ccb38,4))
        native=c.create_string_buffer(bytes(car)); road=(c.c_float*4)()
        cpp.aiSlowDriving(native,c.create_string_buffer(bytes(perf)),g,heading,road)
        check('slow_driving',expected,native.raw[:len(car)]+bytes(road),case)
        put(car,0x434,'f',rng.choice([0,-3,3,rng.uniform(-25,25)]))
        variation=rng.randrange(128)
        seed=rng.randrange(0x10000); multiplier=rng.randrange(1,0x10000)
        if case%4==0:
            # Force the rare launch-perturbation gate, including selected and
            # non-selected vehicle indices, without replacing any original code.
            put(car,0x1f8,'I',8); put(car,0xf4,'I',case%20)
            put(car,0x804,'f',30); put(car,0x43c,'f',0); put(car,0x824,'f',0)
            put(car,0x1d8,'I',0); put(car,0xe0,'I',0); put(car,0x690,'I',0)
            put(car,0x560,'2f',0,0); put(car,0x578,'2f',0,0)
            g[3]=2; original.put(0x5abc88,'I',2)
        selected=(((seed*multiplier >> 8)&0xffff)*14)>>16
        put(car,0x1e8,'I',selected if case%8==0 else rng.randrange(14))
        original.put(0x853b5c,'I',variation); original.put(0x5b2c44,'I',seed); original.put(0x5b2c48,'I',multiplier)
        original.cpu.mem_write(CAR,bytes(car)); original.cpu.mem_write(PERFORMANCE,bytes(perf))
        original.call(0x40f570,floating=False)
        expected=bytes(original.cpu.mem_read(CAR,len(car)))+bytes(original.cpu.mem_read(0x5ccb3c,12))+bytes(original.cpu.mem_read(0x5ccb38,4))+bytes(original.cpu.mem_read(0x5b2c44,4))
        native=c.create_string_buffer(bytes(car)); road=(c.c_float*4)(); random_state=(c.c_uint*2)(seed,multiplier)
        cpp.aiRecoveryDriving(native,c.create_string_buffer(bytes(perf)),g,heading,random_state,variation,road)
        check('recovery_driving',expected,native.raw[:len(car)]+bytes(road)+struct.pack('<I',random_state[0]),case)

        put(car,0x570,'2f',rng.random(),rng.random())
        original.put(0x853b5c,'I',variation); original.put(0x5b2c44,'I',seed); original.put(0x5b2c48,'I',multiplier)
        original.cpu.mem_write(CAR,bytes(car)); original.cpu.mem_write(PERFORMANCE,bytes(perf))
        original.call(0x40ee90,floating=False)
        expected=bytes(original.cpu.mem_read(CAR,len(car)))+bytes(original.cpu.mem_read(0x5ccb3c,12))+bytes(original.cpu.mem_read(0x5ccb38,4))+bytes(original.cpu.mem_read(0x5b2c44,4))
        native=c.create_string_buffer(bytes(car)); road=(c.c_float*4)(); random_state=(c.c_uint*2)(seed,multiplier)
        cpp.aiSlidingDriving(native,c.create_string_buffer(bytes(perf)),g,heading,random_state,variation,road)
        check('sliding_driving',expected,native.raw[:len(car)]+bytes(road)+struct.pack('<I',random_state[0]),case)



        # Full active grounded dispatcher: centre-road policy keeps target
        # preparation deterministic while original gear/reverse helpers execute.
        put(car,0x5a9,'B',16 | (2 if case%2 else 0)); put(car,0x5a8,'B',case%2*0x40)
        put(car,0x208,'i',rng.choice([0,0,1,-1,200,-200]))
        put(car,0x808,'f',rng.uniform(-10,10)); put(car,0x828,'f',rng.uniform(-10,10))
        put(car,0x44,'f',1); put(car,0x1a4,'H',0); put(car,0x46f,'B',0)
        put(car,0x44e,'B',2); put(car,0x453,'B',2); put(car,0x4e0,'i',rng.randrange(800,9000))
        put(car,0x5d8,'i',rng.choice([0,1,5])); put(car,0x834,'i',int(case%5==0))
        tick=rng.randrange(1000)
        put(car,0x830,'i',tick+rng.choice([-1,0,1])); put(car,0x5e8,'i',tick+rng.choice([-1,0,1]))
        put(car,0xa4,'9f',1,0,0,0,1,0,0,0,1)
        put(perf,0xc,'i',7); put(perf,0x14,'i',8); put(perf,0x174,'2i',800,8000)
        put(perf,0x98,'8f',-150,0,150,110,80,60,45,0)
        road_rows=bytearray(24*0x54)
        for index in range(24):
            struct.pack_into('<3f',road_rows,index*0x54+0x24,1,0,0)
            struct.pack_into('<2f',road_rows,index*0x54+0x38,4,4)
            struct.pack_into('<2i',road_rows,index*0x54+0x44,2,2)
        original.cpu.mem_write(CAR+0x3000,bytes(road_rows))
        for address,value in [(0x7c4ce4,0),(0x853b5c,tick),(0x5cca44,1),(0x5b2c44,seed),(0x5b2c48,multiplier)]: original.put(address,'I',value)
        original.put(0x5cca40,'f',1/32)
        original.cpu.mem_write(CAR,bytes(car)); original.cpu.mem_write(PERFORMANCE,bytes(perf))
        selected_modes.clear(); original.call(0x40fb90,floating=False)
        assert len(selected_modes)==1,selected_modes
        mode_counts[str(selected_modes[0])]=mode_counts.get(str(selected_modes[0]),0)+1
        native=c.create_string_buffer(bytes(car)); random_state=(c.c_uint*2)(seed,multiplier)
        mode=cpp.aiDrivingStep(native,c.create_string_buffer(bytes(perf)),g,c.create_string_buffer(bytes(road_rows)),24,reversed_,tick,random_state,0)
        expected=bytes(original.cpu.mem_read(CAR,len(car)))+bytes(original.cpu.mem_read(0x5b2c44,4))+struct.pack('<i',selected_modes[0])
        actual=native.raw[:len(car)]+struct.pack('<Ii',random_state[0],mode)
        check('driving_step',expected,actual,case)
        put(car,0x1f9,'B',2)
        if case%3==0: put(car,0x804,'I',0x428f0cb3)
        original.put(0x5b2c44,'I',seed)
        original.cpu.mem_write(CAR,bytes(car)); selected_modes.clear()
        original.call(0x40fd90,floating=False)
        assert len(selected_modes)==1,selected_modes
        native=c.create_string_buffer(bytes(car)); random_state=(c.c_uint*2)(seed,multiplier)
        mode=cpp.aiDrivingStep(native,c.create_string_buffer(bytes(perf)),g,c.create_string_buffer(bytes(road_rows)),24,reversed_,tick,random_state,1)
        expected=bytes(original.cpu.mem_read(CAR,len(car)))+bytes(original.cpu.mem_read(0x5b2c44,4))+struct.pack('<i',selected_modes[0])
        actual=native.raw[:len(car)]+struct.pack('<Ii',random_state[0],mode)
        check('remote_driving_step',expected,actual,case)
        put(car,0x1f9,'B',2 if case%2 else 0)
        put(car,0x80,'f',rng.choice([.8,1,1,1])); put(car,0x44,'f',rng.choice([.2,1,1,1]))
        put(car,5,'B',int(case%11==0)); put(car,0x1a4,'H',int(case%7==0)); put(car,0x46f,'B',int(case%5==0))
        put(car,0x800,'i',rng.choice([0,1,4,5])); put(car,0x5a8,'B',car[0x5a8] | (4 if case%13==0 else 0))
        running=int(case%9!=0)
        original.put(0x853b58,'i',running); original.put(0x5b2c44,'I',seed)
        original.cpu.mem_write(CAR,bytes(car)); selected_modes.clear()
        original.call(0x40ff70,floating=False)
        native=c.create_string_buffer(bytes(car)); random_state=(c.c_uint*2)(seed,multiplier)
        action=cpp.aiController(native,c.create_string_buffer(bytes(perf)),g,c.create_string_buffer(bytes(road_rows)),24,reversed_,tick,running,random_state)
        assert action==0,action
        expected=bytes(original.cpu.mem_read(CAR,len(car)))+bytes(original.cpu.mem_read(0x5b2c44,4))
        actual=native.raw[:len(car)]+struct.pack('<I',random_state[0])
        check('controller',expected,actual,case)
        if case<2000:
            # Off-road target computed before a recovery request rejected by
            # the original tire-disable gate. The full controller must continue.
            put(car,0x5a9,'B',0); put(car,0x5a8,'B',0); put(car,0x1f9,'B',0)
            put(car,5,'B',0); put(car,0x1a4,'H',0); put(car,0x46f,'B',0)
            put(car,0x80,'f',1); put(car,0x44,'f',1)
            put(car,0x470,'i',32); put(car,0x838,'i',1001); put(car,0x5c4,'i',14)
            original.put(0x853b58,'i',1); original.put(0x5b2c44,'I',seed)
            original.cpu.mem_write(CAR,bytes(car))
            original.call(0x40ff70,floating=False)
            native=c.create_string_buffer(bytes(car)); random_state=(c.c_uint*2)(seed,multiplier)
            action=cpp.aiController(native,c.create_string_buffer(bytes(perf)),g,c.create_string_buffer(bytes(road_rows)),24,reversed_,tick,1,random_state)
            assert action==10,action
            expected=bytes(original.cpu.mem_read(CAR,len(car)))+bytes(original.cpu.mem_read(0x5b2c44,4))
            actual=native.raw[:len(car)]+struct.pack('<I',random_state[0])
            check('rejected_recovery_continuation',expected,actual,case)




    report=dict(executable_sha256=original.sha256,counts=counts,driving_modes=mode_counts,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(bool(failures))


if __name__=='__main__': raise SystemExit(main())
