"""Compare shared CAN playback with NFS3 0040f4b0 or HS 0041ec50, without stubs."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct

from oracle import Oracle, CAR
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX


class Keyframe(c.Structure):
    _fields_ = [("position", c.c_int32 * 3), ("quaternion", c.c_int16 * 4)]


class Pose(c.Structure):
    _fields_ = [("position", c.c_float * 3), ("basis", c.c_float * 9)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("bridge", type=Path)
    parser.add_argument("--assets", type=Path)
    parser.add_argument("--high-stakes", action="store_true")
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, {"17a0f96c3bcfb94fc72d31a429ef56e14ec028e4a6ed1f692cdd8efc0b762980"}) if args.high_stakes else Oracle(args.executable)
    entry = 0x41EC50 if args.high_stakes else 0x40F4B0
    native = c.CDLL(str(args.bridge.resolve()))
    native.sampleCan.argtypes = [c.POINTER(Keyframe), c.c_uint, c.c_uint, c.c_uint, c.c_bool, c.POINTER(Pose)]
    native.sampleCan.restype = c.c_int
    output = CAR + 0xD000
    failures, counts = [], {"synthetic": 0, "asset": 0}

    def compare(raw, tick, loop, category, label):
        count, interval = struct.unpack_from("<HH", raw, 4)
        frames = (Keyframe * count).from_buffer_copy(raw[8:8 + count * 20])
        pose = Pose()
        c.memset(c.addressof(pose), 0xCD, c.sizeof(pose))
        original.cpu.mem_write(CAR, raw)
        original.cpu.mem_write(output, bytes(pose))
        original.call(entry, edx=0 if loop else 2, floating=False,
                      registers={UC_X86_REG_EBX: tick, UC_X86_REG_ECX: output},
                      stack_arguments=struct.pack("<I", output + 12))
        expected_active = original.cpu.reg_read(UC_X86_REG_EAX)
        active = native.sampleCan(frames, count, interval, tick, loop, pose)
        expected = bytes(original.cpu.mem_read(output, c.sizeof(pose)))
        counts[category] += 1
        if active != expected_active or bytes(pose) != expected:
            if len(failures) < 10:
                failures.append(dict(label=label, tick=tick, loop=loop, expected_active=expected_active,
                                     active=active, expected=expected.hex(), actual=bytes(pose).hex()))
            counts["failed"] = counts.get("failed", 0) + 1

    rng = random.Random(0x40F4B0)
    for case in range(5000):
        count = rng.randrange(2, 64)
        interval = rng.choice([0, 1, 6, 400, 401, 65535, rng.randrange(1, 401)])
        raw = struct.pack("<HBBHH", 8 + count * 20, 0, 0, count, interval)
        raw += b"".join(struct.pack("<3i4h", *[rng.randrange(-2**31, 2**31) for _ in range(3)],
                                   *[rng.randrange(-32768, 32768) for _ in range(4)]) for _ in range(count))
        duration = (count - 1) * (interval if 1 <= interval <= 400 else 6)
        tick = rng.choice([0, duration - 1, duration, duration + 1, rng.randrange(duration * 3)])
        compare(raw, tick, bool(rng.randrange(2)), "synthetic", case)
    if args.assets:
        for path in sorted(args.assets.rglob("*.can")):
            if path.name.startswith("."):
                continue
            raw = path.read_bytes()
            count, interval = struct.unpack_from("<HH", raw, 4)
            if count < 2 or len(raw) != 8 + count * 20:
                raise ValueError(f"Unexpected CAN structure: {path}")
            duration = (count - 1) * (interval if 1 <= interval <= 400 else 6)
            for tick in range(duration + 1):
                compare(raw, tick, False, "asset", str(path))
    report = dict(executable_sha256=original.sha256, counts=counts, failures=failures)
    args.report.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))
    if failures:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
