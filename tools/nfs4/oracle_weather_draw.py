"""Compare draw-time respawns, screen drops, sound events and particle geometry."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EBP, UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_ESI, UC_X86_REG_ESP, UC_X86_REG_EIP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable,SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.weatherDraw.argtypes = [c.c_bool,c.c_bool,c.c_bool,c.c_uint,c.POINTER(c.c_float),c.POINTER(c.c_uint),c.POINTER(c.c_float)]
    native.weatherDraw.restype = c.c_uint
    arena = CAR+0x4000
    sound = []
    def hook(cpu,address,size,data):
        stack = cpu.reg_read(UC_X86_REG_ESP)
        target = struct.unpack('<I',cpu.mem_read(stack,4))[0]
        extra = 0
        if address==0x42e1f0:
            # Compare the event before the original user's volume scaling.
            volume=original.get(cpu.reg_read(UC_X86_REG_EBP)-8,'I')
            sound.extend([cpu.reg_read(UC_X86_REG_EDX),volume,cpu.reg_read(UC_X86_REG_EBX)])
            extra=4
        cpu.reg_write(UC_X86_REG_ESP,stack+4+extra)
        cpu.reg_write(UC_X86_REG_EIP,target)
    for address in [0x454100,0x42e1f0]:
        original.cpu.hook_add(UC_HOOK_CODE,hook,begin=address,end=address)
    original.put(0x8b1c18,'I',20)
    for addr,value in [(0x680f94,10),(0x680f78,0),(0x680f7c,640),(0x680f80,0),(0x680f84,480)]:
        original.put(addr,'f',value)
    rng = random.Random(0x4de700)
    failures = []
    for case in range(6000):
        snow,disabled,split,view = bool(case%2),case%5==0,case%3==0,(case//2)%2
        depth = rng.choice([-3.01,-3,-2.99,-.01,0,.01,2.99,3,20,25,25.01,rng.uniform(-5,30)])
        data = (c.c_float*15)(rng.uniform(-10,10),rng.uniform(-5,5),rng.uniform(.1,20),
            rng.uniform(0,640),rng.uniform(0,480),case%13==0,case%7!=0,
            rng.uniform(0,640),rng.uniform(0,480),depth,1/depth if depth else 1,case%11==0,
            rng.uniform(-100,100),rng.uniform(-20,20),rng.uniform(-100,100))
        state = (c.c_uint*6)(*[rng.getrandbits(32) for _ in range(6)])
        original.put(CAR+4,'I',view)
        original.put(CAR+8,'3f',*data[12:15])
        original.put(CAR+0x38,'3f',0,0,0)
        original.put(CAR+0x44,'9f',1,0,0,0,1,0,0,0,1)
        original.put(0x5c3a68,'6I',*state)
        original.put(0x7c4bec,'I',1 if split else 0)
        original.put(0x853b24,'I',disabled)
        original.cpu.mem_write(0x8c1648,bytes(800))
        original.put(0x8b1c1c,'I',96 if snow else 16)
        original.put(0x8b1c20,'f',.3 if snow else .2)
        original.put(0x8bb248,'4f',*data[7:11])
        original.put(0x8bb25c,'B',int(data[11]))
        history = 0x8b1c48+view*0x2580
        position = 0x8b6748+view*0x2580
        original.put(history,'ffBB',data[3],data[4],int(data[5]),int(data[6]))
        original.put(position,'3f',*data[:3])
        original.put(0x8b1bd8,'I',200 if snow else 126)
        original.put(0x8b1bd0,'f',6 if snow else 3)
        original.put(0x8b1bec,'f',20 if snow else 25)
        original.put(0x8b1bf0,'f',1/(20 if snow else 25))
        original.put(0x8b1bfc,'f',20 if snow else 25)
        original.put(0x8b1c04,'f',20 if snow else 15)
        original.put(0x828fd0,'I',arena); original.put(0x828fd4,'I',4096); original.put(0x828fd8,'I',arena)
        sound.clear()
        original.call(0x543ba0 if snow else 0x544280,edx=1,floating=False,
                      registers={UC_X86_REG_EBX:CAR+0x200,UC_X86_REG_ESI:CAR+0x300})
        output = (c.c_float*29)()
        count = native.weatherDraw(snow,disabled,split,view,data,state,output)
        expected_count = (4 if snow else 3) if original.get(0x828fd8,'I')!=arena else 0
        expected_state = struct.unpack('<6I',original.cpu.mem_read(0x5c3a68,24))
        expected_data = list(struct.unpack('<3f',original.cpu.mem_read(position,12)))
        expected_data.extend(struct.unpack('<ffBB',original.cpu.mem_read(history,10)))
        expected_drop = struct.unpack('<ffiff',original.cpu.mem_read(0x8c1648+view*400,20))
        expected_vertices = []
        for i in range(expected_count):
            addr = arena+64+i*32
            expected_vertices.extend(struct.unpack('<4f',original.cpu.mem_read(addr,16)))
            expected_vertices.append(original.get(addr+20,'B'))
        def equal(a,b): return len(a)==len(b) and all(struct.pack('<f',x)==struct.pack('<f',y) for x,y in zip(a,b))
        same = count==expected_count and tuple(state)==expected_state
        same &= equal(expected_data,list(data)[:7]) and equal(expected_drop,list(output)[20:25])
        same &= equal(expected_vertices,list(output)[:expected_count*5])
        same &= list(output)[25:29]==([1]+sound if sound else [0,0,0,0])
        if not same:
            failures.append(dict(case=case,count=[count,expected_count],data=[list(data)[:7],expected_data],
                state=[list(state),expected_state],drop=[list(output)[20:25],expected_drop],sound=[list(output)[25:29],sound]))
    report = dict(executable_sha256=original.sha256,cases=6000,supplied='projected points, render arena and audio backend; sound volume compared before user gain',failed=len(failures),failures=failures[:4])
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
