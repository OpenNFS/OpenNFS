"""Compare original field filtering, sorting and assigned race positions."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256
from unicorn.x86_const import UC_X86_REG_GDTR, UC_X86_REG_CS, UC_X86_REG_SS, UC_X86_REG_DS, UC_X86_REG_ES, UC_X86_REG_FS, UC_X86_REG_GS


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable,SUPPORTED_SHA256)
    # The CRT sort saves/restores segment registers. Install flat protected-mode
    # descriptors so Unicorn does not switch to a 16-bit stack after POP ES.
    gdt=CAR+0xf800
    original.cpu.mem_write(gdt,struct.pack('<3Q',0,0x00cf9b000000ffff,0x00cf93000000ffff))
    original.cpu.reg_write(UC_X86_REG_GDTR,(0,gdt,23,0))
    original.cpu.reg_write(UC_X86_REG_CS,8)
    for register in (UC_X86_REG_SS,UC_X86_REG_DS,UC_X86_REG_ES,UC_X86_REG_FS,UC_X86_REG_GS):
        original.cpu.reg_write(register,16)
    original.initial_registers=original.cpu.context_save()
    cpp=c.CDLL(str(args.bridge.resolve()))
    cpp.rankRace.argtypes=[c.POINTER(c.c_int),c.c_uint,c.c_int,c.POINTER(c.c_uint)]
    cpp.rankRace.restype=None
    rng=random.Random(0x52af70)
    cases=10000
    for case in range(cases):
        count=case%16
        mode=rng.randrange(5)
        records=[]
        original.put(0x661a64,'i',count)
        original.put(0x7c4bec,'i',mode)
        for i in range(count):
            record=[rng.choice([0,1,4,5,0x81]),rng.randrange(5),rng.randrange(-100,5000),rng.randrange(1000),rng.randrange(10000),rng.randrange(2),42]
            if case%3==0: record=[1,0,100,10,0,0,42] # Exact ties expose sort-order differences.
            if case%7==0: record=[1,3,100,10,200,0,42] # Tied finishers.
            records.extend(record)
            address=CAR+i*0x1000
            original.put(0x661ac8+i*4,'I',address)
            original.put(address+0x1e8,'i',i)
            original.put(address+0x1f8,'H',record[0])
            for offset,value in [(0x2ac,record[1]),(0x21c,record[2]),(0x220,record[3]),(0x230,record[4]),(0x2a4,record[6])]:
                original.put(address+offset,'i',value)
            original.put(0x8264fc+i*2,'h',record[5])
        original.call(0x52af70,floating=False,instruction_limit=1000000)
        native=(c.c_int*len(records))(*records)
        order=(c.c_uint*(count+1))()
        cpp.rankRace(native,count,mode,order)
        expected_count=original.get(0x898b14,'I')
        expected_order=[(original.get(0x898ad4+i*4,'I')-CAR)//0x1000 for i in range(expected_count)]
        expected_positions=[original.get(CAR+i*0x1000+0x2a4,'i') for i in range(count)]
        if order[0]!=expected_count or list(order)[1:expected_count+1]!=expected_order or list(native)[6::7]!=expected_positions:
            raise AssertionError((case,expected_order,list(order),expected_positions,list(native)[6::7]))
    report=dict(executable_sha256=original.sha256,cases=cases,field_sizes='0..15',mismatches=0,stubs=[],
                scope='original short-field CRT sort, filters and assigned positions, including exact ties')
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report))


if __name__=='__main__':main()
