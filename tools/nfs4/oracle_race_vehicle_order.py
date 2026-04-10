"""Compare complete original road/progress ordering, including persistent ties."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle_handling import Oracle, CAR, SUPPORTED_SHA256


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.raceVehicleOrder.argtypes = [c.POINTER(c.c_int), c.POINTER(c.c_uint), c.POINTER(c.c_uint), c.c_uint, c.c_int]
    cpp.raceVehicleOrder.restype = None
    rng = random.Random(0x44ee00)
    failures = []
    failed = 0
    cases = 0
    for trial in range(2500):
        count = trial % 17
        reverse = trial % 2
        roads = list(range(count)); rng.shuffle(roads)
        progress = list(range(count)); rng.shuffle(progress)
        road_order = (c.c_uint * count)(*roads)
        progress_order = (c.c_uint * count)(*progress)
        original.put(0x661a60, 'i', count)
        original.put(0x7c4cf0, 'i', reverse)
        if count:
            original.put(0x661d18, f'{count}I', *[CAR+i*0x900 for i in roads])
            original.put(0x661d58, f'{count}I', *[CAR+i*0x900 for i in progress])
        # Keep both permutations across four updates. Small key ranges create
        # ties, while signed extrema exercise the original signed comparisons.
        for tick in range(4):
            raw = bytearray(count*0x900)
            values = (c.c_int * (count*3))()
            for i in range(count):
                row = rng.choice([0, 0, 1, 2, 3, 2147483647, -2147483648])
                distance = rng.choice([0, 0, 1, -1, 2147483647, -2147483648])
                if tick % 2: row = 2
                values[i*3:i*3+3] = [row, distance, -99]
                struct.pack_into('<ii', raw, i*0x900+0xf4, distance, row)
                struct.pack_into('<i', raw, i*0x900+0x1f4, -99)
            if count: original.cpu.mem_write(CAR, bytes(raw))
            original.call(0x44ee00, floating=False)
            cpp.raceVehicleOrder(values, road_order, progress_order, count, reverse)
            for i in range(count): struct.pack_into('<i', raw, i*0x900+0x1f4, values[i*3+2])
            def original_order(address):
                return [(p-CAR)//0x900 for p in struct.unpack(f'<{count}I', original.cpu.mem_read(address,count*4))] if count else []
            mismatch = (list(road_order) != original_order(0x661d18) or
                        list(progress_order) != original_order(0x661d58) or
                        (count and bytes(raw) != bytes(original.cpu.mem_read(CAR,len(raw)))))
            cases += 1
            if mismatch:
                failed += 1
                if len(failures) < 5: failures.append(dict(trial=trial,tick=tick,count=count,reverse=reverse))
    report = dict(executable_sha256=original.sha256,cases=cases,failed=failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(failed != 0)


if __name__ == '__main__': raise SystemExit(main())
