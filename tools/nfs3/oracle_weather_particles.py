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
    args = parser.parse_args()
    original = Oracle(args.executable)
    native = c.CDLL(str(args.bridge.resolve()))
    native.initializeWeatherParticles.argtypes = [c.c_int, c.POINTER(c.c_uint), c.POINTER(c.c_float), c.POINTER(c.c_float)]
    native.initializeWeatherParticles.restype = None
    rng = random.Random(0x4dcdf0)
    failures = []
    compared = 0
    for case in range(128):
        kind = 1 + case % 2
        seed = [rng.getrandbits(32) for _ in range(6)]
        original.put(0x5644e0, '6I', *seed)
        original.put(0x8ca1e8, 'B', kind)
        original.call(0x4dcdf0, floating=False, instruction_limit=2000000)
        state = (c.c_uint * 6)(*seed)
        positions = (c.c_float * 4800)()
        history = (c.c_float * 6400)()
        native.initializeWeatherParticles(kind, state, positions, history)
        expected = bytes(original.cpu.mem_read(0x8c56e8, 19200))
        expected_state = bytes(original.cpu.mem_read(0x5644e0, 24))
        positions_match = bytes(positions) == expected
        state_match = bytes(state) == expected_state
        histories_match = True
        for view in range(2):
            raw = bytes(original.cpu.mem_read(0x8c0be8 + view * 9600, 9600))
            for i in range(800):
                x, y, sheltered, projected = struct.unpack_from('<ffBB', raw, i * 12)
                offset = (view * 800 + i) * 4
                histories_match &= tuple(history[offset:offset+4]) == (x,y,sheltered,projected)
        compared += 1600
        if not (positions_match and state_match and histories_match):
            failures.append(dict(case=case, type=kind, positions=positions_match, state=state_match, history=histories_match))
    report = dict(executable_sha256=original.sha256, cases=128, particles=compared, failed=len(failures), failures=failures[:8])
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
