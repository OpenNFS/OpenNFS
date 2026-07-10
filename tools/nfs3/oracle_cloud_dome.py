"""Compare NFS3's complete cloud generator and both original vertex-alpha branches."""
import argparse
import ctypes as c
import json
import random
import struct
from pathlib import Path
from oracle import Oracle


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable',type=Path)
    parser.add_argument('bridge',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    original=Oracle(args.executable)
    native=c.CDLL(str(args.bridge.resolve()))
    fp,ip=c.POINTER(c.c_float),c.POINTER(c.c_uint)
    native.cloudDomeNFS3.argtypes=[c.c_uint,c.c_uint,fp,ip,fp,ip,c.c_bool]
    rng=random.Random(0x47ae10)
    failures=[]
    maximum_error=0.
    for case in range(100):
        bright=rng.randrange(1,256)
        variance=rng.randrange(bright+1)
        nimbus=rng.randrange(3)
        settings=(c.c_float*3)(nimbus,rng.uniform(-500,500),rng.uniform(100,1500))
        seed=(c.c_uint*6)(*[rng.getrandbits(32) for _ in range(6)])
        original.put(0x5644e0,'6I',*seed)
        original.put(0x55d1f8,'I',bright)
        original.put(0x55d200,'I',variance)
        original.put(0x55d1fc,'i',nimbus)
        original.put(0x55d248,'2f',settings[1],settings[2])
        original.put(0x7a3a58,'H',0x20 if case%2 else 0)
        original.call(0x47ae10,floating=False,instruction_limit=15000000)
        positions,colours=(c.c_float*507)(),(c.c_uint*169)()
        native.cloudDomeNFS3(bright,variance,settings,seed,positions,colours,bool(case%2))
        expected=struct.unpack('<507f',original.cpu.mem_read(0x6ff9fc,507*4))
        error=max(abs(a-b) for a,b in zip(expected,positions))
        maximum_error=max(maximum_error,error)
        colours_differ=[i for i in range(169) if original.get(0x6ff170+i*12+8,'I')!=colours[i]]
        rng_matches=list(seed)==list(struct.unpack('<6I',original.cpu.mem_read(0x5644e0,24)))
        if error>.002 or colours_differ or not rng_matches:
            failures.append(dict(case=case,error=error,colours=colours_differ[:8],rng_matches=rng_matches))
    report=dict(cases=100,vertices=16900,maximum_position_error=maximum_error,failures=failures)
    args.report.write_text(json.dumps(report,indent=2))
    print(json.dumps(report,indent=2))
    return bool(failures)


if __name__=='__main__': raise SystemExit(main())
