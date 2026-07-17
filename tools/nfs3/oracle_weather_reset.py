"""Compare camera-discontinuity particle resets against 004dd230."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
from oracle import Oracle, CAR
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ESP, UC_X86_REG_EIP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    parser.add_argument('--game', choices=['nfs3','nfs4'], default='nfs3')
    args = parser.parse_args()
    if args.game=='nfs4':
        original=Oracle(args.executable,{'17a0f96c3bcfb94fc72d31a429ef56e14ec028e4a6ed1f692cdd8efc0b762980'})
        random_address,type_address,initializer=0x5c3a68,0x8b1ba8,0x542610
        reset,shelter_address,position_address=0x542af0,0x439b00,0x8b6748
    else:
        original = Oracle(args.executable)
        random_address,type_address,initializer=0x5644e0,0x8ca1e8,0x4dcdf0
        reset,shelter_address,position_address=0x4dd230,0x420d60,0x8c56e8
    native = c.CDLL(str(args.bridge.resolve()))
    native.resetWeatherView.argtypes = [c.c_bool,c.c_bool,c.c_uint,c.POINTER(c.c_float),c.POINTER(c.c_uint),c.POINTER(c.c_float)]
    native.resetWeatherView.restype = None
    sheltered = False
    def shelter(cpu,address,size,data):
        stack = cpu.reg_read(UC_X86_REG_ESP)
        target = struct.unpack('<I',cpu.mem_read(stack,4))[0]
        cpu.reg_write(UC_X86_REG_EAX,int(sheltered))
        cpu.reg_write(UC_X86_REG_ESP,stack+4)
        cpu.reg_write(UC_X86_REG_EIP,target)
    original.cpu.hook_add(UC_HOOK_CODE,shelter,begin=shelter_address,end=shelter_address)
    rng = random.Random(0x4dd230)
    failures = []
    for case in range(128):
        snow,sheltered,view = bool(case%2),case%3==0,(case//2)%2
        state = (c.c_uint*6)(*[rng.getrandbits(32) for _ in range(6)])
        camera = (c.c_float*3)(*[rng.uniform(-1000,1000) for _ in range(3)])
        original.put(random_address,'6I',*state)
        original.put(type_address,'I',2 if snow else 1)
        original.call(initializer,floating=False,instruction_limit=2000000)
        original.put(CAR+4,'I',view)
        original.put(CAR+8,'3f',*camera)
        original.call(reset,floating=False,instruction_limit=2000000)
        positions = (c.c_float*4800)()
        native.resetWeatherView(snow,sheltered,view,camera,state,positions)
        same_positions = bytes(positions)==bytes(original.cpu.mem_read(position_address,19200))
        same_state = bytes(state)==bytes(original.cpu.mem_read(random_address,24))
        if not (same_positions and same_state):
            failures.append(dict(case=case,positions=same_positions,state=same_state))
    report = dict(game=args.game,executable_sha256=original.sha256,cases=128,failed=len(failures),failures=failures[:4])
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
