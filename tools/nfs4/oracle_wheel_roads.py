"""Compare the original predictive wheel road queries (0x00449960), without stubs."""
import argparse
import ctypes as c
import json
import math
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from oracle_query import make_scene


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable',type=Path); ap.add_argument('bridge',type=Path)
    ap.add_argument('--report',type=Path,required=True)
    args=ap.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.wheelRoads.argtypes=[c.POINTER(c.c_float)]*4; cpp.wheelRoads.restype=None
    rows,bounds,polygons,vertices,polygon_base=make_scene(original)
    # Original fallback frames use a different row-storage axis order.
    for i in range(24): original.put(CAR+0x300c+i*0x54,'9f',0,1,0,0,0,1,1,0,0)
    rng=random.Random(0x449960); failed=0; failures=[]
    for case in range(5000):
        yaw,pitch,roll=[rng.uniform(-1,1) for _ in range(3)]
        co,si,cp,sp,cr,sr=math.cos(yaw),math.sin(yaw),math.cos(pitch),math.sin(pitch),math.cos(roll),math.sin(roll)
        basis=[co*cr+si*sp*sr,cp*sr,-si*cr+co*sp*sr,-co*sr+si*sp*cr,cp*cr,si*sr+co*sp*cr,si*cp,-sp,co*cp]
        values=[rng.uniform(-25,25),rng.uniform(-2,5),rng.uniform(-20,480)]+[rng.uniform(-40,40) for _ in range(3)]
        values+=basis+[rng.uniform(.5,2),rng.uniform(.3,1),rng.uniform(1,3),rng.randrange(24)]+[0]*28
        d=(c.c_float*47)(*values)
        original.cpu.mem_write(CAR,bytes(0x1000))
        original.put(CAR+8,'3f',*d[:3]); original.put(CAR+0x14,'3f',*d[3:6])
        original.put(CAR+0x34,'9f',*d[6:15]); original.put(CAR+0x90,'3f',*d[15:18])
        original.put(CAR+0xf8,'I',int(d[18]))
        original.call(0x449960,floating=False)
        expected=[]
        for i in range(4):
            contact=CAR+0x2e8+i*0x50; block=original.get(contact+4,'I'); ptr=original.get(contact+0x40,'I')
            polygon=(ptr-polygon_base-block*32*13)//13 if ptr else -1
            expected+=[original.get(contact,'I'),block,polygon]
            expected+=list(struct.unpack('<3f',original.cpu.mem_read(contact+8,12)))
            expected.append(original.get(CAR+0x9a4+i*4))
        cpp.wheelRoads(d,rows,bounds,polygons); actual=list(d[19:])
        if struct.pack('<28f',*expected)!=struct.pack('<28f',*actual):
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,expected=expected,actual=actual))
    report=dict(executable_sha256=original.sha256,cases=5000,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__': raise SystemExit(main())
