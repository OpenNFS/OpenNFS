"""Compare the assembled ordinary-race decision sequence, excluding pursuit ownership and transitions."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path); parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args(); original=Oracle(args.executable,SUPPORTED_SHA256)
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.aiRaceDecision.argtypes=[c.POINTER(c.c_float)]*2+[c.POINTER(c.c_int),c.POINTER(c.c_float),c.POINTER(c.c_int)]+[c.POINTER(c.c_float)]*3+[c.POINTER(c.c_int),c.POINTER(c.c_float)]
    cpp.aiRaceDecision.restype=None
    original.cpu.mem_map(0x30000000,0x10000)
    original.put(0x64f1a4,'I',CAR+0x8000); original.put(0x65a9d0,'I',64)
    original.put(0x5ccf50,'80f',0,*[1/(i*.25) for i in range(1,80)])
    original.put(0x86fa88,'I',8); original.put(0x5e05b0,'I',8)
    rng=random.Random(0x41a7d0); failed=0; failures=[]
    for case in range(5000):
        ownrow=rng.randrange(64); lane=rng.randrange(14); mass=c.c_float(rng.uniform(500,2500)).value
        opposite,reversed_=case%2,(case//2)%2
        parameters=(c.c_float*17)(case%8,rng.uniform(-30,30),rng.uniform(.1,4),rng.uniform(.1,3),rng.uniform(0,180),rng.uniform(-100,100),mass,1/mass,rng.randrange(1,20),rng.choice([-1,0,1]),opposite,reversed_,int(case%5==0),int(case%7==0),int(case%3==0),int(case%4==0),int(case%6==0))
        initial=list(parameters)
        original.cpu.mem_write(CAR,bytes(0x1000))
        original.put(CAR+0xf8,'I',ownrow); original.put(CAR+0x5c4,'i',lane)
        original.put(CAR+0x5a9,'B',opposite*2); original.put(CAR+0x1f8,'I',int(parameters[14])+int(parameters[15])*4+int(parameters[16])*16)
        original.put(CAR+0x20,'2f',mass,parameters[7]); original.put(CAR+0x804,'f',parameters[5])
        original.put(CAR+0x818,'f',parameters[1]); original.put(CAR+0x214,'f',parameters[2])
        original.put(CAR+0x90,'f',parameters[3]); original.put(CAR+0x824,'f',parameters[4])
        original.put(CAR+0x834,'I',int(parameters[12])); original.put(CAR+0x1e8,'I',int(parameters[0]))
        original.put(0x7c4ce4,'I',int(parameters[8])); original.put(0x5aceb0,'i',int(parameters[9]))
        original.put(0x5ccf34,'I',int(parameters[13]))
        cars=[]; addresses=[]; speeds=(c.c_float*8)(*[rng.uniform(-100,100) for _ in range(8)])
        for i in range(8):
            center=max(0,min(13,lane+rng.randrange(-2,3)))
            vehicle=[(ownrow+rng.randrange(-16,17))%64,center,max(0,center-1),min(13,center+1),rng.randrange(2),rng.randrange(2)]
            address=0x30000000+i*0x1000
            if i==int(parameters[0]):
                address=CAR; vehicle=[ownrow,lane,lane,lane,1,0]
            cars+=vehicle; addresses.append(address)
            original.put(address+4,'B',vehicle[4]); original.put(address+0xf8,'I',vehicle[0])
            original.put(address+0x5c4,'3i',*vehicle[1:4]); original.put(address+0x820,'f',speeds[i])
            if address!=CAR: original.put(address+0x1f8,'I',vehicle[5]*32)
        original.put(0x661a60,'I',8); original.put(0x661a88,'8I',*addresses)
        original.put(0x7c4cf0,'I',reversed_)
        rows=(c.c_float*(64*13))(); packed=bytearray(64*0x54)
        for row in range(64):
            values=[rng.uniform(-100,100) for _ in range(3)]+[rng.uniform(-1,1) for _ in range(3)]+[rng.uniform(.25,10),rng.uniform(.25,10)]
            values += [rng.randrange(5),rng.randrange(1,5),rng.uniform(0,30),rng.uniform(0,30),rng.randrange(65536)]
            rows[row*13:row*13+13]=values
            struct.pack_into('<3f',packed,row*0x54,*values[:3]); struct.pack_into('<3f',packed,row*0x54+0x24,*values[3:6])
            struct.pack_into('<2f',packed,row*0x54+0x38,*values[6:8])
            struct.pack_into('<2iI',packed,row*0x54+0x44,*values[8:10],values[12])
            struct.pack_into('<2f',packed,row*0x54+0x30,*values[10:12])
            struct.pack_into('<3f',packed,row*0x54+0x18,0,0,1)
        original.cpu.mem_write(CAR+0x8000,bytes(packed))
        placed=[]; moving=[]; physical=[]
        for i in range(8):
            row=(ownrow+rng.choice([-16,-15,-14,-13,-1,0,1,13,14,15,16]))%64
            hazardlane=max(0,min(13,lane+rng.randrange(-1,2))); active=rng.randrange(2)
            placed += [row,hazardlane,active]
            original.put(0x87f364+i*0x50,'I',active); original.put(0x87f398+i*0x50,'2i',row,hazardlane)
            point=[c.c_float(rows[row*13+j]+rng.uniform(-15,15)).value for j in range(3)]
            moving += [row,*point,active]
            address=CAR+0x3000+i*0x400
            original.put(0x86fa60+i*4,'I',address); original.put(address+4,'B',active)
            original.put(address+8,'3f',*point); original.put(address+0xf8,'I',row)
            offset=c.c_float(rng.uniform(-20,20)).value
            objectmass=c.c_float(mass*rng.choice([.4999999,.5,.75,.7500001,1,2,rng.uniform(0,4)])).value
            physical += [row,offset,objectmass]
            address=0x5cf3b0+i*0x224
            original.put(address+0x20,'f',objectmass); original.put(address+0xf8,'I',row); original.put(address+0x1a0,'f',offset)
        disabled=case%7==0
        e=(c.c_float*32)(0 if disabled else rng.uniform(-30,30),64 if disabled else rng.randrange(256),rng.uniform(0,100),rng.uniform(20,150),rng.uniform(.5,1.5),rng.uniform(.5,2),rng.randrange(3),0,2,rng.randrange(3),rng.randrange(7),rng.randrange(4),rng.randrange(24),rng.randrange(3),case%2,int(case%9==0),rng.randrange(2048),rng.randrange(8),rng.randrange(-2,800),rng.randrange(14),rng.randrange(4),8,rng.randrange(1,9),rng.randrange(3),rng.randrange(-1,8),int(case%11==0),int(case%3==0),int(case%4==0),int(case%5==0),int(case%6==0),rng.uniform(.5,1.5),int(disabled))
        original.put(CAR+0x218,'I',CAR+0x1000); original.put(CAR+0x106c,'I',0)
        original.put(0x5abc88,'3i',int(e[6]),int(e[9]),int(e[10])); original.put(0x7c4d1c,'2i',int(e[7]),int(e[8]))
        original.put(CAR+0x474,'I',CAR+0x1800); original.put(CAR+0x1980,'f',e[3])
        original.put(CAR+0x6b0,'f',e[5]); original.put(0x5ccf48,'f',e[4]); original.put(0x5ccf38,'f',e[2])
        original.put(0x82651c,'i',int(e[11])); original.put(CAR+0x1d8,'i',int(e[12])); original.put(CAR+0xe0,'i',int(e[13]))
        original.put(CAR+0x4dc,'i',int(e[14])); original.put(0x7c4d30,'I',int(e[15])*16); original.put(0x853b5c,'i',int(e[16]))
        original.put(0x661a74,'i',int(e[17])); original.put(CAR+0xf4,'i',int(e[18])); original.put(CAR+0x1f4,'i',int(e[19]))
        original.put(0x7c4d10,'i',int(e[20])); original.put(0x661a64,'i',int(e[21])); original.put(CAR+0x2a4,'i',int(e[22]))
        original.put(CAR+0x690,'i',int(e[23])); original.put(CAR+0x5b0,'I',addresses[int(e[24])] if e[24]>=0 else 0)
        original.put(CAR+0x5a9,'B',opposite*2+int(e[25])+int(e[26])*128)
        original.put(CAR+0x1f8,'I',original.get(CAR+0x1f8,'I')+int(e[29])*512)
        original.put(0x7c4d14,'i',int(e[28])); original.put(CAR+0x81c,'f',e[30])
        original.put(0x5ccf3c,'i',int(e[31])); original.put(0x5cd090,'I',CAR+0xa000)
        original.cpu.mem_write(CAR+0xa000,bytes([int(e[1])])*32)
        original.put(0x5cd094,'I',CAR+0xa100); original.cpu.mem_write(CAR+0xa100,bytes([7<<4])*64)
        original.put(0x5cd098,'I',CAR+0xa200); original.put(CAR+0xa200,'64f',*[e[0]]*64)
        original.put(0x5cca14,'I',0); original.put(0x898b14,'I',8)
        for i,address in enumerate(addresses):
            original.put(address+0x98,'f',2)
            if address!=CAR: original.put(address+0x824,'f',abs(speeds[i]))
        original.call(0x41afd0,floating=False)
        if not parameters[12]:
            for address in [0x411230,0x410420,0x411470,0x411fe0,0x411f30,0x411e20,0x411b30,0x411720]: original.call(address,floating=False)
            if e[26]:
                for address in [0x411190,0x41a6b0,0x41a5c0,0x41a950,0x41ab40,0x41a7d0]: original.call(address,floating=False)
            else:
                original.call(0x41b020,floating=False); original.call(0x411ac0,floating=False)
                if e[27]: original.call(0x411890,floating=False)
            original.call(0x412150,floating=False)
            original.call(0x41bb10,floating=False); original.call(0x4118c0,floating=False)
        else: original.call(0x41bb10,floating=False)
        expected=bytes(original.cpu.mem_read(CAR+0x5c4,12))+bytes(original.cpu.mem_read(0x5cce68,8))
        expected+=bytes(original.cpu.mem_read(0x5cce74,180))
        neighbors=[]
        for pointers,distances,centers in [(0x5cce2c,0x5cce38,0x5cce5c),(0x5cce44,0x5cce50,0x5cce62)]:
            for i in range(3):
                pointer=original.get(pointers+i*4,'I')
                neighbors += [addresses.index(pointer) if pointer else -1,original.get(distances+i*4,'i'),original.get(centers+i*2,'H')]
        neighbors += [original.get(0x5cce70,'i')]
        expected+=struct.pack('<19i',*neighbors)+struct.pack('<3i',original.get(CAR+0x5ec,'i'),int(bool(original.get(CAR+0x5a9,'B')&64)),int(bool(original.get(CAR+0x5a9,'B')&128)))+bytes(original.cpu.mem_read(CAR+0x804,8))+bytes(original.cpu.mem_read(CAR+0x81c,4))
        scores=(c.c_int*72)(); motion=(c.c_float*3)()
        cpp.aiRaceDecision(rows,parameters,(c.c_int*48)(*cars),speeds,(c.c_int*24)(*placed),(c.c_float*40)(*moving),(c.c_float*24)(*physical),e,scores,motion)
        actual=bytes(scores)+bytes(motion)
        if actual!=expected:
            failed+=1
            if len(failures)<5: failures.append(dict(case=case,context=initial,offsets=[i for i in range(len(actual)) if actual[i]!=expected[i]],expected_motion=struct.unpack('<3f',expected[-12:]),actual_motion=list(motion)))
    report=dict(executable_sha256=original.sha256,cases=5000,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n'); print(json.dumps(report,indent=2))
    return int(failed!=0)


if __name__=='__main__': raise SystemExit(main())
