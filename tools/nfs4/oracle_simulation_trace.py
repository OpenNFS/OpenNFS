"""Compare persistent physics queues against the original executable, without code stubs.

The fixture has one upright player vehicle on a flat synthetic road. It invokes
the physical callbacks in registration order, excluding presentation/statistics.
It does not claim to execute the game's outer scheduler or AI controllers.
"""
import argparse
import ctypes as c
import json
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, PERFORMANCE, SUPPORTED_SHA256
from oracle_query import make_scene


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable', type=Path)
    ap.add_argument('bridge', type=Path)
    ap.add_argument('--report', type=Path, required=True)
    ap.add_argument('--ticks', type=int, default=512)
    ap.add_argument('--throttle-after', type=int, default=-1)
    ap.add_argument('--height', type=float, default=4)
    args = ap.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.initializeSimulationTrace.argtypes = [c.c_void_p]*3 + [c.POINTER(c.c_float)]*4
    cpp.initializeSimulationTrace.restype = None
    cpp.stepSimulationTrace.argtypes = [c.c_void_p, c.c_uint, c.c_uint, c.c_uint]
    cpp.stepSimulationTrace.restype = c.c_uint
    rows, bounds, polygons, _, _ = make_scene(original)
    for row in range(24):
        address = CAR+0x3000+row*0x54
        original.put(address+0xc, '9f', 0,1,0, 0,0,1, 1,0,0)
        original.put(address+0x50, '2B', 0,0)
    # No external collision objects. Road surfaces have a unit response scale.
    for block in range(3):
        original.put(0x5e05b4+block*0x5e8+0x5a8, 'I', 0)
        original.put(0x5e0b7c+block*0x5e8, '8I', *([0xffffffff]*8))
    for surface in range(32): original.put(0x5bfc80+surface*4, 'f', 1)
    for address, value in [(0x7c4bec,0),(0x7c4bf4,0),(0x7c4d84,0),(0x853b58,1),
                           (0x853b64,0),(0x7c4cd0,0),(0x7c4d30,0),(0x7c4cc8,0),
                           (0x7c4ccc,1),(0x7c4d24,1),(0x741cc8,0),(0x7c4cfc,0),
                           (0x8b1bcc,0),(0x82651c,0),(0x8527c4,0),(0x6816d4,0),(0x64f194,0)]:
        original.put(address, 'I', value)
    original.put(0x828614, '3f', 0,-9.81,0)
    original.put(0x676134, '2f', .87,.5)
    original.put(0x9eed3c, 'I', CAR+0x2c00)
    original.put(0x68a15c, 'I', 0)
    original.put(0x68a094, 'I', CAR+0x2000)
    original.put(CAR+0x23b9, 'B', 0)
    fields = [(o,'f') for start,count in [(8,6),(0x34,21),(0xa4,12),(0xd8,2),
        (0x148,21),(0x19c,2),(0x204,1),(0x2d0,6),(0x428,9),(0x498,20),
        (0x4f4,1),(0x500,1),(0x50c,29)] for o in range(start,start+count*4,4)]
    fields += [(o,'i') for o in [0x4e0,0x4e4,0x4e8,0x4ec,0x45c,0x464,0x900,0x920,0x928]]
    fields += [(0x1a4,'H'),(0x1a6,'B'),(0x88,'B'),(0x8c,'f'),(0x91c,'f'),(0x924,'f')]
    fields += [(o,'B') for o in range(0x44c,0x456)]+[(0x458,'H')]
    traces = []
    for mode in [1,0]:
        car, perf, tune = bytearray(0x1000), bytearray(0x300), bytearray(0x100)
        def put(buf, offset, fmt, *values): struct.pack_into('<'+fmt,buf,offset,*values)
        def cf(offset, value): put(car,offset,'f',value)
        def ci(offset, value): put(car,offset,'I',value)
        def pf(offset, value): put(perf,offset,'f',value)
        for offset,value in [(4,1),(6,1)]: put(car,offset,'B',value)
        put(car,8,'3f',1,args.height,140)
        cf(0x20,1500); cf(0x28,.5); cf(0x2c,.98)
        put(car,0x90,'3f',1,.5,2); ci(0xa0,2)
        ci(0x474,PERFORMANCE); ci(0x218,CAR+0x2800)
        ci(0x1f8,4); ci(0x2ac,5)
        put(car,0x538,'3f',.85,.7,.6); cf(0x544,100)
        put(perf,0xc,'I',7); put(perf,0x174,'2I',800,8000); pf(0x17c,90)
        ratios = [-150,0,150,110,80,60,45,0]
        for i,ratio in enumerate(ratios):
            pf(0x98+i*4,ratio); cf(0x498+i*4,1/ratio if ratio else 0)
            cf(0x4b8+i*4,-.02 if i==0 else .02)
            pf(0x1a4+i*4,24); pf(0x1c4+i*4,24)
        for i in range(21): pf(0x118+i*4,300)
        for offset,value in [(0x184,.5),(0x18c,20),(0x190,.6),(0x1e8,.55),(0x1f0,50),
            (0x1f4,16),(0x1f8,24),(0x1fc,3.5),(0x200,1),(0x204,.01),(0x208,.5),(0x20c,.1),(0x210,11),(0x298,1)]: pf(offset,value)
        put(perf,0x188,'B',1)
        for offset in [0x44,0x4c,0x50,0x54]: put(tune,offset,'f',1)
        g=(c.c_float*17)(1,0,1,1,0,mode,0,0,0,1,1,1,1,1,0,-9.81,0)
        native=c.create_string_buffer(bytes(car))
        cpp.initializeSimulationTrace(native,c.create_string_buffer(bytes(perf)),c.create_string_buffer(bytes(tune)),g,rows,bounds,polygons)
        original.cpu.mem_write(CAR,native.raw[:0x1000])
        original.cpu.mem_write(PERFORMANCE,bytes(perf)); original.cpu.mem_write(CAR+0x2800,bytes(tune))
        original.put(CAR+0x2c0c,'I',1); original.put(0x7c4cd4,'I',mode)
        differences=[]
        completed=0
        for tick in range(args.ticks):
            throttle=255 if 0<=args.throttle_after<=tick else 0
            original.put(0x853b5c,'I',tick)
            if tick%2==0:
                original.put(0x6816d4,'I',0)  # Outer collision queue clears the pair list.
                original.call(0x4f4310,floating=False)
                original.put(CAR+0x44c,'3B',throttle,0,2)
                for address in [0x4f64e0,0x502370,0x45e2b0,0x449960,0x44dc60,0x449160,0x449b30]:
                    original.call(address,floating=False)
                for offset in [0x1a8,0x1ac,0x1c8]: original.put(CAR+offset,'I',0)
            original.call(0x4f6850,floating=False)
            original.call(0x4f6ef0,edx=64,floating=False)
            seed=cpp.stepSimulationTrace(native,tick,throttle,0)
            expected=bytes(original.cpu.mem_read(CAR,0x1000))
            for offset,fmt in fields:
                size=struct.calcsize(fmt)
                if expected[offset:offset+size]!=native.raw[offset:offset+size]:
                    differences.append(dict(tick=tick,offset=hex(offset),expected=struct.unpack_from('<'+fmt,expected,offset)[0],actual=struct.unpack_from('<'+fmt,native.raw,offset)[0]))
            if seed!=original.get(CAR+0x2c0c,'I'): differences.append(dict(tick=tick,offset='random_seed',expected=original.get(CAR+0x2c0c,'I'),actual=seed))
            if differences: break
            completed+=1
        traces.append(dict(damage_mode=mode,matching_ticks=completed,differences=differences,
            final_height=original.get(CAR+12),airborne_ticks=original.get(CAR+0x1a4,'H'),
            final_position=[original.get(CAR+8+4*i) for i in range(3)],
            final_speed=original.get(CAR+0x19c),
            suspension_damage=[original.get(CAR+0x558+4*i) for i in range(4)]))
    report=dict(executable_sha256=original.sha256,ticks_requested=args.ticks,
        throttle_after=args.throttle_after,initial_height=args.height,traces=traces)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(any(t['differences'] for t in traces))


if __name__=='__main__': raise SystemExit(main())
