"""Compare original 004c95a0 cloud generation, including its RNG and math calls."""
import argparse
import ctypes as c
import configparser
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, SUPPORTED_SHA256


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    parser.add_argument('--tracks', type=Path, help='Also exercise every installed tr*.ini cloud configuration')
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    fp, ip = c.POINTER(c.c_float), c.POINTER(c.c_uint)
    native.cloudDome.argtypes = [c.c_uint, c.c_uint, fp, ip, fp, fp, ip]
    rng = random.Random(0x4c95a0)
    failures, max_position_error = [], 0.
    cases = []
    for case in range(200):
        bright = rng.randrange(1, 256)
        variance = rng.randrange(bright + 1) if case else 0
        cases.append((f'random-{case}', bright, variance, [rng.random(), rng.uniform(-500, 500),
                      rng.uniform(200, 1400), rng.uniform(.1, 3), rng.uniform(.1, 3)]))
    if args.tracks:
        for path in sorted(args.tracks.glob('*/tr*.ini')):
            ini = configparser.ConfigParser(strict=False)
            ini.read(path)
            if not ini.has_section('clouds'): continue
            cloud = ini['clouds']
            bright = max(0, min(255, cloud.getint('cloudBright')))
            variance = max(0, min(bright, cloud.getint('cloudVariance')))
            cases.append((str(path), bright, variance, [cloud.getfloat(key) for key in
                          ['cloudNimbus', 'cloudYOffset', 'cloudHeight', 'cloudUscale', 'cloudVscale']]))
    for case, bright, variance, values in cases:
        settings = (c.c_float * 5)(*values)
        seed = (c.c_uint * 6)(*[rng.getrandbits(32) for _ in range(6)])
        original.put(0x5c3a68, '6I', *seed)
        original.put(0x7c8584, 'I', bright)
        original.put(0x7c858c, 'I', variance)
        for address, value in zip([0x7c8588, 0x7c85b8, 0x7c85bc, 0x7c85d0, 0x7c85d4], settings):
            original.put(address, 'f', value)
        original.call(0x4c95a0, floating=False, instruction_limit=15000000)
        positions, uv, colours = (c.c_float * 507)(), (c.c_float * 507)(), (c.c_uint * 169)()
        native.cloudDome(bright, variance, settings, seed, positions, uv, colours)
        expected = struct.unpack('<507f', original.cpu.mem_read(0x7c8b68, 507*4))
        error = max(abs(a-b) for a,b in zip(expected, positions))
        max_position_error = max(max_position_error, error)
        colour_errors = [i for i in range(169) if original.get(0x7c9354+i*12+8, 'I') != colours[i]]
        uv_errors = [i for i in range(169) if original.get(0x7c9354+i*12, 'f') != uv[i*3]
                     or original.get(0x7c9354+i*12+4, 'f') != uv[i*3+1]]
        rng_matches = list(seed) == list(struct.unpack('<6I', original.cpu.mem_read(0x5c3a68, 24)))
        if error > .002 or colour_errors or uv_errors or not rng_matches:
            failures.append(dict(case=case, position_error=error, colour_errors=colour_errors[:8],
                                 uv_errors=uv_errors[:8], rng_matches=rng_matches))
    report = dict(cases=len(cases), vertices=len(cases)*169, maximum_position_error=max_position_error, failures=failures)
    args.report.write_text(json.dumps(report, indent=2))
    print(json.dumps(report, indent=2))
    return bool(failures)


if __name__ == '__main__':
    raise SystemExit(main())
