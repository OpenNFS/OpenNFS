"""Compare the original complete reset-position eligibility query and racing-car exclusions."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle,CAR,SUPPORTED_SHA256
from oracle_query import make_scene
from unicorn.x86_const import UC_X86_REG_EAX


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path);parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args();original=Oracle(args.executable,SUPPORTED_SHA256)
    rows,bounds,polygons,vertices,polygon_memory=make_scene(original)
    cpp=c.CDLL(str(args.bridge.resolve()));cpp.recoveryPosition.argtypes=[c.POINTER(c.c_float)]*4;cpp.recoveryPosition.restype=c.c_int
    original.put(0x5ccf50,'80f',0,*[1/(i*.25) for i in range(1,80)])
    cpp.roadLane.argtypes=[c.c_float]*3;cpp.roadLane.restype=c.c_int
    rng=random.Random(0x448870);failed=accepted=0;failures=[]
    for case in range(5000):
        row=rng.randrange(24);left=rng.uniform(2,6);right=rng.uniform(2,6);mask=rng.choice([65535,0,rng.randrange(65536)])
        values=[row,rng.uniform(-30,30),rng.uniform(-15,15),left,right,mask]
        values += [value for i in range(3) for value in [rng.choice([0,23,row,(row+1)%24,rng.randrange(24)]),rng.randrange(14),rng.randrange(2),int(i==0 and case%2==0)]]
        data=(c.c_float*18)(*values)
        traffic=case%2
        original.put(0x661a60,'I',3-traffic);original.put(0x5e05b0,'I',traffic)
        if traffic:
            offset=c.c_float(rng.uniform(-25,25)).value
            original.put(0x5cf4a8,'I',int(data[14]));original.put(0x5cf550,'f',offset)
            data[15]=cpp.roadLane(data[3],data[4],offset);data[16]=1;data[17]=0
        for r in range(24):
            original.put(CAR+0x3000+r*0x54+0xc,'9f',0,1,0,0,0,1,1,0,0)
            original.put(CAR+0x3000+r*0x54+0x38,'2f',data[3],data[4]);original.put(CAR+0x3000+r*0x54+0x4c,'I',mask)
        flags=rng.choice([1,1,1,0,14,65,129,33]);normal_y=rng.choice([32767,26214,26215,20000])
        for p in range(96):
            original.put(CAR+0x7000+p*24+8,'B',flags);original.put(CAR+0x7000+p*24+14,'h',normal_y)
            polygons[p*23+13]=normal_y/32768;polygons[p*23+22]=flags
        for i in range(3-traffic):
            address=CAR if data[9+i*4] else CAR+0x9000+i*0x1000
            original.put(0x661a88+i*4,'I',address)
            original.put(address+0xf8,'I',int(data[6+i*4]));original.put(address+0x5c4,'i',int(data[7+i*4]));original.put(address+4,'B',int(data[8+i*4]))
        original.call(0x448870,edx=row,floating=False,stack_arguments=struct.pack('<3f',data[1],0,data[2]))
        expected=bool(original.cpu.reg_read(UC_X86_REG_EAX));actual=bool(cpp.recoveryPosition(data,rows,bounds,polygons));accepted+=expected
        if expected!=actual:
            failed+=1
            if len(failures)<5:failures.append(dict(case=case,inputs=list(data),flags=flags,normal_y=normal_y,expected=expected,actual=actual))
    report=dict(executable_sha256=original.sha256,cases=5000,accepted=accepted,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__':raise SystemExit(main())
