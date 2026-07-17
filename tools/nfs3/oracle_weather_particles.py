"""Compare both initialized NFS3 particle fields and the consumed random state."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
from oracle import Oracle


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
        position_address,history_address=0x8b6748,0x8b1c48
    else:
        original = Oracle(args.executable)
        random_address,type_address,initializer=0x5644e0,0x8ca1e8,0x4dcdf0
        position_address,history_address=0x8c56e8,0x8c0be8
    native = c.CDLL(str(args.bridge.resolve()))
    native.initializeWeatherParticles.argtypes = [c.c_int, c.POINTER(c.c_uint), c.POINTER(c.c_float), c.POINTER(c.c_float)]
    native.initializeWeatherParticles.restype = None
    rng = random.Random(0x4dcdf0)
    failures = []
    compared = 0
    for case in range(128):
        kind = 1 + case % 2
        seed = [rng.getrandbits(32) for _ in range(6)]
        original.put(random_address, '6I', *seed)
        original.put(type_address, 'I', kind)
        original.call(initializer, floating=False, instruction_limit=2000000)
        state = (c.c_uint * 6)(*seed)
        positions = (c.c_float * 4800)()
        history = (c.c_float * 6400)()
        native.initializeWeatherParticles(kind, state, positions, history)
        expected = bytes(original.cpu.mem_read(position_address, 19200))
        expected_state = bytes(original.cpu.mem_read(random_address, 24))
        positions_match = bytes(positions) == expected
        state_match = bytes(state) == expected_state
        histories_match = True
        for view in range(2):
            raw = bytes(original.cpu.mem_read(history_address + view * 9600, 9600))
            for i in range(800):
                x, y, sheltered, projected = struct.unpack_from('<ffBB', raw, i * 12)
                offset = (view * 800 + i) * 4
                histories_match &= tuple(history[offset:offset+4]) == (x,y,sheltered,projected)
        compared += 1600
        if not (positions_match and state_match and histories_match):
            failures.append(dict(case=case, type=kind, positions=positions_match, state=state_match, history=histories_match))
    report = dict(game=args.game,executable_sha256=original.sha256, cases=128, particles=compared, failed=len(failures), failures=failures[:8])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
