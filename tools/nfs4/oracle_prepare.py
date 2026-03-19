"""Compare the complete High Stakes road-preparation callback without stubs."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from oracle_query import make_scene


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable',type=Path); ap.add_argument('bridge',type=Path); ap.add_argument('--report',type=Path,required=True)
    args=ap.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve())); cpp.prepareRoad.argtypes=[c.POINTER(c.c_float)]*4; cpp.prepareRoad.restype=None
    rows,bounds,polygons,vertices,polygon_base=make_scene(original)
    rng=random.Random(0x4f4310); failures=[]; failed=0
    for i in range(24):
        rows[i*3]=rng.uniform(-2,2)
        original.put(CAR+0x3000+i*0x54,'3f',*rows[i*3:i*3+3])
        original.put(CAR+0x300c+i*0x54,'9f',0,1,0,0,0,1,1,0,0)
    for case in range(8000):
        row=rng.randrange(24); block=row//8; polygon=rng.randrange(-1,32)
        v=[rng.uniform(-30,30),rng.uniform(-1,1),rng.uniform(-30,500),row,block,polygon]
        v += [rng.uniform(-1,1) for _ in range(9)]+[rng.randrange(2),rng.randrange(2),0,0]
        v += [rng.uniform(-1,1) for _ in range(15)]+[rng.randrange(-512,513),rng.randrange(3),rng.randrange(256),rng.randrange(32),case%19!=0,rng.randrange(2),rng.randrange(3),rng.randrange(3),rng.randrange(3)]
        d=(c.c_float*43)(*v)
        original.cpu.mem_write(CAR,bytes(0x200))
        original.put(CAR+4,'B',int(d[38])); original.put(CAR+8,'3f',*d[:3]); original.put(CAR+0xe4,'3f',*d[19:22])
        original.put(CAR+0xa4,'9f',*d[22:31]); original.put(CAR+0xc8,'3f',*d[31:34]); original.put(CAR+0xd4,'i',int(d[34]))
        original.put(CAR+0xe0,'i',int(d[35])); original.put(CAR+0x1d4,'2I',int(d[36]),int(d[37]))
        contact=CAR+0xf8
        original.put(contact,'2I',row,block); original.put(contact+8,'3f',*d[6:9]); original.put(contact+0x24,'6f',*d[9:15]); original.put(contact+0x48,'2H',int(d[15]),int(d[16]))
        for i in range(96):
            flags=rng.choice([0,1,14,15,32,33,46,255]); polygons[i*23+22]=flags
            original.put(CAR+0x7000+i*24+8,'B',flags)
        if polygon>=0:
            index=block*32+polygon
            original.put(contact+0x40,'I',polygon_base+index*13); original.put(contact+0x44,'I',CAR+0x7000+index*24)
            original.put(contact+0x14,'4I',*[vertices+index*48+i*12 for i in range(4)])
        for i in range(24): original.put(CAR+0x3050+i*0x54,'2B',int(d[41]),int(d[42]))
        original.put(0x7c4cfc,'I',int(d[39])); original.put(0x8b1bcc,'i',int(d[40]))
        original.call(0x4f4310,floating=False)
        out_block=original.get(contact+4,'I'); ptr=original.get(contact+0x40,'I')
        expected=[original.get(contact,'I'),out_block,(ptr-polygon_base-out_block*32*13)//13 if ptr else -1]
        expected+=list(struct.unpack('<3f',original.cpu.mem_read(contact+8,12)))+list(struct.unpack('<6f',original.cpu.mem_read(contact+0x24,24)))
        expected += [original.get(contact+0x48,'H'),original.get(contact+0x4a,'H'),original.get(contact+0x4c,'I')]
        expected+=list(struct.unpack('<3f',original.cpu.mem_read(CAR+0xe4,12)))+list(struct.unpack('<12f',original.cpu.mem_read(CAR+0xa4,48)))
        expected += [original.get(CAR+0xd4,'i'),original.get(CAR+0xe0,'i'),original.get(CAR+0x1d4,'I'),original.get(CAR+0x1d8,'I')]
        cpp.prepareRoad(d,rows,bounds,polygons); actual=list(d[3:18])+list(d[19:38])
        if struct.pack('<34f',*expected)!=struct.pack('<34f',*actual):
            failed+=1
            if len(failures)<8: failures.append(dict(case=case,inputs=v,expected=expected,actual=actual))
    report=dict(executable_sha256=original.sha256,cases=8000,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2)); return int(failed!=0)

if __name__=='__main__': raise SystemExit(main())
