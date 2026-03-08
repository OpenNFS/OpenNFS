"""Compare original High Stakes wheel contact geometry, including its alignment boundary."""
import argparse
import ctypes as c
import json
import math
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
    cpp.wheelContacts.argtypes = [c.POINTER(c.c_float), c.POINTER(c.c_float)]
    cpp.wheelContacts.restype = None
    cpp.handlingFrame.argtypes = [c.POINTER(c.c_float),c.POINTER(c.c_float),c.c_float,c.c_int,c.POINTER(c.c_float)]
    cpp.handlingFrame.restype = None
    rng = random.Random(0x4F4D90)
    failed, failures, frame_failed = 0, [], 0
    for case in range(5000):
        yaw, roll = rng.uniform(-math.pi, math.pi), rng.uniform(-math.pi, math.pi)
        s, co, sr, cr = math.sin(yaw), math.cos(yaw), math.sin(roll), math.cos(roll)
        frame = [co*cr,sr,-s*cr,-co*sr,cr,s*sr,s,0,co]
        alignment = rng.uniform(-1,1)
        if case < 5:
            alignment = struct.unpack('<f', struct.pack('<I',0x3f4cccce+case-2))[0]
        data = (c.c_float*21)(
            *[rng.uniform(-1000,1000) for _ in range(3)],
            *[rng.uniform(.1,4) for _ in range(3)],
            alignment,rng.uniform(-2,5),rng.uniform(-100,100),*frame,*frame[3:6])
        body = (c.c_float*9)(*frame)
        normal_values = [rng.uniform(-1,1) for _ in range(3)]
        length = math.sqrt(sum(v*v for v in normal_values))
        normal = (c.c_float*3)(*[v/length for v in normal_values])
        frame_alignment = c.c_float(alignment).value
        if case < 6:
            boundary = 0x3f666666 if case < 3 else 0x3f000000
            frame_alignment = struct.unpack('<f',struct.pack('<I',boundary+case%3-1))[0]
        player = case % 2
        original.put(CAR+0x34,'9f',*body)
        original.put(CAR+0xB0,'3f',*normal)
        original.put(CAR+6,'B',1)
        original.put(CAR+0x1F8,'I',4 if player else 0)
        original.call(0x4F4C00,edx=CAR+0xB0,floating=False,stack_arguments=struct.pack('<f',frame_alignment))
        output_frame = (c.c_float*9)()
        cpp.handlingFrame(body,normal,frame_alignment,player,output_frame)
        expected_frame = original.cpu.mem_read(CAR+0x148,36)
        if bytes(output_frame) != expected_frame:
            frame_failed += 1
            if len(failures) < 10:
                failures.append(dict(case=case,routine='frame',expected=struct.unpack('<9f',expected_frame),actual=list(output_frame)))
        # Feed the original frame into both wheel routines so frame and geometry
        # failures remain independently diagnosable.
        data[9:18] = struct.unpack('<9f',expected_frame)
        data[18:21] = normal
        for index, offset, count in [(0,8,3),(3,0x90,3),(6,0x80,1),(7,0xDC,1),
                                     (8,0xD8,1),(9,0x148,9),(18,0xB0,3)]:
            original.put(CAR+offset,str(count)+'f',*data[index:index+count])
        original.call(0x4F4D90,floating=False)
        output = (c.c_float*12)()
        cpp.wheelContacts(data,output)
        expected = original.cpu.mem_read(CAR+0x16C,48)
        if bytes(output) != expected:
            failed += 1
            if len(failures) < 10:
                failures.append(dict(case=case,expected=struct.unpack('<12f',expected),actual=list(output)))
    report = dict(executable_sha256=original.sha256,cases=5000,failed=failed,frame_failed=frame_failed,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
    return int(failed != 0 or frame_failed != 0)


if __name__ == '__main__':
    raise SystemExit(main())
