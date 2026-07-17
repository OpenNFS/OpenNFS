"""Execute the installed Voodoo2 driver's fog table generator without stubs."""
import argparse
import ctypes as c
import json
import struct
from pathlib import Path
from oracle import Oracle, CAR
from unicorn.x86_const import UC_X86_REG_EAX


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('driver', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.driver, {'f15f4f574ddd94b057c7b6e43c17c290d12baf9f362d34004c488487033c689b'})
    native = c.CDLL(str(args.bridge.resolve()))
    native.glideFog.argtypes = [c.c_float,c.POINTER(c.c_ubyte)]
    native.glideFog.restype = None
    failures = []
    # World ranges plus sky scales up to 15 (the installed 1500-unit horizons).
    for distance in range(5,7501,5):
        density = c.c_float(1/distance).value
        original.call(0x600015d0,floating=False,stack_arguments=struct.pack('<f',density),
                      registers={UC_X86_REG_EAX:CAR})
        expected = list(original.cpu.mem_read(CAR,64))
        output = (c.c_ubyte*64)()
        native.glideFog(density,output)
        if expected != list(output):
            failures.append(dict(distance=distance,differences=[
                [i,expected[i],output[i]] for i in range(64) if expected[i]!=output[i]]))
    report = dict(driver_sha256=original.sha256,tables=1500,entries=96000,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report))
    return bool(failures)


if __name__ == '__main__':
    raise SystemExit(main())
