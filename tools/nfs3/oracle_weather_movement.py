"""Compare precipitation movement; only the camera shelter query is supplied by the harness."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
from oracle import Oracle, CAR
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EIP, UC_X86_REG_ESP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    parser.add_argument('--snow', action='store_true')
    parser.add_argument('--game', choices=['nfs3','nfs4'], default='nfs3')
    args = parser.parse_args()
    kind = 2 if args.snow else 1
    maximum = 800 if args.snow else 400
    if args.game=='nfs4':
        original=Oracle(args.executable,{'17a0f96c3bcfb94fc72d31a429ef56e14ec028e4a6ed1f692cdd8efc0b762980'})
        random_address,type_address,tick_address=0x5c3a68,0x8b1ba8,0x853b5c
        initializer,movement,shelter=0x542610,0x542ff0,0x439b00
        position_address,history_address,clock_address=0x8b6748,0x8b1c48,0x8b1c28
    else:
        original = Oracle(args.executable)
        random_address,type_address,tick_address=0x5644e0,0x8ca1e8,0x7d3684
        initializer,movement,shelter=0x4dcdf0,0x4dd5e0,0x420d60
        position_address,history_address,clock_address=0x8c56e8,0x8c0be8,0x8c0be0
    native = c.CDLL(str(args.bridge.resolve()))
    create=native.createWeatherParticlesHS if args.game=='nfs4' else native.createWeatherParticles
    create.argtypes = [c.POINTER(c.c_uint), c.c_int]
    create.restype = c.c_void_p
    native.destroyWeatherParticles.argtypes = [c.c_void_p]
    native.advanceWeatherParticles.argtypes = [c.c_void_p, c.c_uint, c.c_int, c.POINTER(c.c_float), c.c_uint, c.c_bool]
    native.readWeatherParticles.argtypes = [c.c_void_p, c.POINTER(c.c_float), c.POINTER(c.c_float), c.POINTER(c.c_uint), c.POINTER(c.c_int)]
    sheltered = False
    def shelter_query(cpu, address, size, data):
        stack = cpu.reg_read(UC_X86_REG_ESP)
        target = struct.unpack('<I', cpu.mem_read(stack, 4))[0]
        cpu.reg_write(UC_X86_REG_EAX, int(sheltered))
        cpu.reg_write(UC_X86_REG_ESP, stack + 4)
        cpu.reg_write(UC_X86_REG_EIP, target)
    original.cpu.hook_add(UC_HOOK_CODE, shelter_query, begin=shelter, end=shelter)
    rng = random.Random(0x4dd5e0)
    failures = []
    compared = 0
    for scenario in range(16):
        seed = [rng.getrandbits(32) for _ in range(6)]
        original.put(random_address, '6I', *seed)
        original.put(type_address, 'I', kind)
        original.put(tick_address, 'i', 0)
        original.call(initializer, floating=False, instruction_limit=2000000)
        handle = create((c.c_uint * 6)(*seed), kind)
        try:
            tick = 0
            for step in range(128):
                tick += rng.choice([0,1,2,3,20])
                view = step % 2
                camera = (c.c_float * 3)(*[rng.uniform(-100,100) for _ in range(3)]) if step % 3 == 0 else (c.c_float * 3)(0,0,0)
                density = rng.choice([0,1,maximum//2,maximum-1,maximum])
                sheltered = bool(step % 2)
                original.put(CAR + 4, 'I', view)
                original.put(CAR + 8, '3f', *camera)
                original.put(tick_address, 'i', tick)
                original.call(movement, edx=density, floating=False, instruction_limit=2000000)
                native.advanceWeatherParticles(handle, view, tick, camera, density, sheltered)
                positions = (c.c_float * 4800)()
                history = (c.c_float * 6400)()
                state = (c.c_uint * 6)()
                clocks = (c.c_int * 2)()
                native.readWeatherParticles(handle, positions, history, state, clocks)
                expected = bytes(original.cpu.mem_read(position_address,19200))
                same_positions = bytes(positions) == expected
                same_state = bytes(state) == bytes(original.cpu.mem_read(random_address,24))
                same_clocks = bytes(clocks) == bytes(original.cpu.mem_read(clock_address,8))
                same_history = True
                for v in range(2):
                    raw = bytes(original.cpu.mem_read(history_address + v*9600,9600))
                    for i in range(800):
                        values = struct.unpack_from('<ffBB',raw,i*12)
                        offset = (v*800+i)*4
                        same_history &= tuple(history[offset:offset+4]) == values
                compared += 1
                if not (same_positions and same_state and same_clocks and same_history):
                    failures.append(dict(scenario=scenario, step=step, positions=same_positions, random=same_state, clocks=same_clocks, history=same_history))
                    break
        finally:
            native.destroyWeatherParticles(handle)
    report = dict(game=args.game,executable_sha256=original.sha256, type=kind, updates=compared, failed=len(failures), supplied_environment=f'{shelter:08x} camera shelter query only', failures=failures[:8])
    args.report.write_text(json.dumps(report, indent=2)+'\n')
    print(json.dumps(report, indent=2))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
