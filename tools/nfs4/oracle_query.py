"""Run the original High Stakes road search on synthetic original-format blocks."""
import argparse
import ctypes as c
import json
import math
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from unicorn.x86_const import UC_X86_REG_EAX


def make_scene(original):
    rows,vertices,polygons,metadata=CAR+0x3000,CAR+0x4000,CAR+0x6000,CAR+0x7000
    original.put(0x655B9C,'I',2)
    original.put(0x65A9D0,'I',24)
    original.put(0x64F1A4,'I',rows)
    native_rows=(c.c_float*72)()
    native_bounds=(c.c_float*18)()
    native_polygons=(c.c_float*(96*23))()
    for b in range(3):
        block=0x5E05B4+b*0x5E8
        original.put(block+0x70,'I',vertices+b*32*48)
        original.put(block+0x3C,'I',polygons+b*32*13)
        original.put(block+0x580+4,'I',32)
        original.put(block+0x5A0,'I',metadata+b*32*24)
        original.put(block+0x5A4,'I',8)
        bound=[-20,0,b*160-10,20,0,b*160+150]
        original.put(block+0x588,'6f',*bound)
        native_bounds[b*6:b*6+6]=bound
        for row in range(8):
            z=(b*8+row)*20
            original.put(rows+(b*8+row)*0x54,'3f',0,0,z)
            native_rows[(b*8+row)*3:(b*8+row)*3+3]=[0,0,z]
            for col in range(4):
                local=row*4+col
                index=b*32+local
                x=-20+col*10
                coords=[x+10,0,z+10,x,0,z+10,x,0,z-10,x+10,0,z-10]
                original.put(vertices+index*48,'12f',*coords)
                original.put(polygons+index*13,'4H',*[local*4+i for i in range(4)])
                grid=[math.floor(row*255/8),math.ceil((row+1)*255/8),math.floor(col*255/4),math.ceil((col+1)*255/4)]
                original.put(metadata+index*24,'4B',*grid)
                original.put(metadata+index*24+8,'B',col+1)
                original.put(metadata+index*24+10,'H6h',local,0,32767,0,0,0,32767)
                native_polygons[index*23:(index+1)*23]=coords+[0,32767/32768,0,0,0,32767/32768]+grid+[col+1]
    return native_rows,native_bounds,native_polygons,vertices,polygons


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.queryRoad.argtypes=[c.POINTER(c.c_float)]*4+[c.c_uint,c.c_uint]
    cpp.queryRoad.restype=None
    native_rows,native_bounds,native_polygons,vertices,polygons=make_scene(original)
    rng=random.Random(0x439FE0)
    failures=[]
    failed=0
    for case in range(5000):
        row=rng.randrange(24)
        block=row//8
        polygon=rng.randrange(-1,32)
        values=[rng.uniform(-30,30),rng.uniform(-1,1),rng.uniform(-30,500),row,block,polygon]
        values += [rng.uniform(-1,1) for _ in range(9)]+[rng.randrange(2),rng.randrange(2),0,0]
        data=(c.c_float*19)(*values)
        original.cpu.mem_write(CAR,bytes(0x50))
        original.put(CAR,'2I',row,block)
        original.put(CAR+8,'3f',*data[6:9])
        original.put(CAR+0x24,'6f',*data[9:15])
        original.put(CAR+0x48,'2H',int(data[15]),int(data[16]))
        if polygon>=0:
            original.put(CAR+0x40,'I',polygons+(block*32+polygon)*13)
            original.put(CAR+0x14,'4I',*[vertices+(block*32+polygon)*48+i*12 for i in range(4)])
        original.put(CAR+0x2000,'3f',*data[:3])
        original.call(0x439FE0,edx=CAR,floating=False,registers={UC_X86_REG_EAX:CAR+0x2000})
        found=original.cpu.reg_read(UC_X86_REG_EAX)
        out_block=original.get(CAR+4,'I')
        pointer=original.get(CAR+0x40,'I')
        out_polygon=(pointer-polygons-out_block*32*13)//13 if pointer else -1
        expected=[original.get(CAR,'I'),out_block,out_polygon]
        expected+=list(struct.unpack('<3f',original.cpu.mem_read(CAR+8,12)))
        expected+=list(struct.unpack('<6f',original.cpu.mem_read(CAR+0x24,24)))
        expected+=[original.get(CAR+0x48,'H'),original.get(CAR+0x4A,'H'),original.get(CAR+0x4C,'I'),found]
        cpp.queryRoad(data,native_rows,native_bounds,native_polygons,3,32)
        actual=list(data[3:19])
        if struct.pack('<16f',*expected)!=struct.pack('<16f',*actual):
            failed+=1
            if len(failures)<10: failures.append(dict(case=case,inputs=values,expected=expected,actual=actual))
    report=dict(executable_sha256=original.sha256,cases=5000,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(bool(failed))


if __name__=='__main__':
    raise SystemExit(main())
