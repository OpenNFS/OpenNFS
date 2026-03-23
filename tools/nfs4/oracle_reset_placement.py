"""Compare complete original reset-body placement, including road queries and cached frames."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle,CAR,SUPPORTED_SHA256
from oracle_query import make_scene
from unicorn.x86_const import UC_X86_REG_EBX,UC_X86_REG_ECX


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path);parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args();original=Oracle(args.executable,SUPPORTED_SHA256)
    rows,bounds,polygons,vertices,polygon_base=make_scene(original)
    cpp=c.CDLL(str(args.bridge.resolve()));cpp.placeRecovery.argtypes=[c.POINTER(c.c_float)]*5;cpp.placeRecovery.restype=None
    rng=random.Random(0x4f4590);failed=0;failures=[]
    for case in range(5000):
        values=[rng.randrange(24),rng.randrange(2),int(case%11!=0),rng.randrange(2),rng.randrange(3),rng.randrange(4)]
        values += [rng.uniform(.1,3) for _ in range(3)]
        values += [rng.uniform(-30,30),rng.uniform(-3,3),rng.uniform(-15,15)]
        values += [rng.uniform(-2,2) for _ in range(12)]
        values += [rng.randrange(-512,513),rng.randrange(3)]
        values += [rng.uniform(-1,1) for _ in range(9)]
        d=(c.c_float*35)(*values);out=(c.c_float*61)()
        original.cpu.mem_write(CAR,bytes(0x200))
        original.put(CAR+4,'B',int(d[2]));original.put(CAR+0xa0,'I',int(d[5]));original.put(CAR+0x90,'3f',*d[6:9])
        original.put(CAR+0x2000,'3f',*d[9:12]);original.put(CAR+0x100,'3f',*d[12:15])
        original.put(CAR+0x11c,'6f',*d[15:21]);original.put(CAR+0xc8,'3f',*d[21:24])
        original.put(CAR+0xd4,'i',int(d[24]));original.put(CAR+0xe0,'i',int(d[25]))
        original.put(0x7c4cfc,'I',int(d[3]));original.put(0x8b1bcc,'i',int(d[4]))
        for row in range(24):original.put(CAR+0x3000+row*0x54+0xc,'9f',*d[29:35],*d[26:29])
        for p in range(96):
            flags=rng.choice([0,1,14,33,65,129]);ny=rng.choice([32767,26214]);nz=rng.choice([-8192,0,8192])
            original.put(CAR+0x7000+p*24+8,'B',flags);original.put(CAR+0x7000+p*24+14,'2h',ny,nz)
            polygons[p*23+13]=ny/32768;polygons[p*23+14]=nz/32768;polygons[p*23+22]=flags
        original.call(0x4f4590,edx=int(d[0]),floating=False,registers={UC_X86_REG_EBX:CAR+0x2000,UC_X86_REG_ECX:int(d[1])},instruction_limit=2000000)
        def floats(offset,count):return list(struct.unpack('<'+str(count)+'f',original.cpu.mem_read(CAR+offset,count*4)))
        expected=floats(8,3)+floats(0x34,9)+floats(0x7c,3)+floats(0xa4,9)+floats(0xc8,3)+floats(0xe4,3)+floats(0x148,9)
        expected += [original.get(CAR+0xd8),original.get(CAR+0x1a0),original.get(CAR+0xdc),original.get(CAR+0xd4,'i'),original.get(CAR+0xe0,'i'),original.get(CAR+0x1d4,'I'),original.get(CAR+0x1d8,'I')]
        contact=CAR+0xf8;block=original.get(contact+4,'I');ptr=original.get(contact+0x40,'I')
        expected += [original.get(contact,'I'),block,(ptr-polygon_base-block*32*13)//13 if ptr else -1]
        expected += floats(0x100,3)+floats(0x11c,6)+[original.get(contact+0x48,'H'),original.get(contact+0x4a,'H'),original.get(contact+0x4c,'I')]
        cpp.placeRecovery(d,rows,bounds,polygons,out)
        if struct.pack('<61f',*expected)!=bytes(out):
            failed+=1
            if len(failures)<5:failures.append(dict(case=case,inputs=values,differences=[dict(index=i,expected=a,actual=b) for i,(a,b) in enumerate(zip(expected,out)) if struct.pack('<f',a)!=struct.pack('<f',b)]))
    report=dict(executable_sha256=original.sha256,cases=5000,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__':raise SystemExit(main())
