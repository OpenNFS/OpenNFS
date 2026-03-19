"""Execute original NFS3 x86 routines with synthetic state and compare C++ results.

The game and extracted code are never redistributed. Only the allowlisted local
executable is accepted. No OS imports are stubbed: unexpected calls fail closed.
"""
import argparse
import ctypes
import hashlib
import json
from pathlib import Path
import random
import struct

import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UcError
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EDX, UC_X86_REG_ESP, UC_X86_REG_FPCW, UC_X86_REG_EIP

SUPPORTED_SHA256 = {
    "6b2173a5eb9b7915d51496c40eb4e4299a06cfcc8d25c9ef106d08f7370025dc",
    "07e987193ebeb4b30ac3912f90d8b98f2a34b37632dbad232ecfcea12fdb7c0a",
    "240a083a78ac3b836f0bdf3fe643a1c6568c12eefa5a186a2f6edd808596dca6",
}
CAR = 0x10000000
PERFORMANCE = CAR + 0x1000
ARGUMENT = CAR + 0x2000
STACK = CAR + 0xF000
RETURN = 0x20000000
RESULT = RETURN + 0x100


def f32(value):
    return struct.unpack("<f", struct.pack("<f", value))[0]


class Oracle:
    def __init__(self, executable, allowed_hashes=SUPPORTED_SHA256):
        raw = Path(executable).read_bytes()
        self.sha256 = hashlib.sha256(raw).hexdigest()
        if self.sha256 not in allowed_hashes:
            raise ValueError(f"Unsupported executable SHA256: {self.sha256}")
        pe = pefile.PE(data=raw)
        self.cpu = Uc(UC_ARCH_X86, UC_MODE_32)
        self.cpu.mem_map(pe.OPTIONAL_HEADER.ImageBase, (pe.OPTIONAL_HEADER.SizeOfImage + 4095) & ~4095)
        self.cpu.mem_write(pe.OPTIONAL_HEADER.ImageBase, pe.get_memory_mapped_image())
        self.cpu.mem_map(CAR, 0x10000)
        self.cpu.mem_map(RETURN, 0x1000)
        # fstp dword ptr [RESULT]; nop. Store ST(0) exactly once as the game caller does.
        self.cpu.mem_write(RETURN, b"\xd9\x1d" + struct.pack("<I", RESULT) + b"\x90")
        self.put(CAR + 0x528, "I", PERFORMANCE)
        self.initial_registers = self.cpu.context_save()

    def put(self, address, fmt, *values):
        self.cpu.mem_write(address, struct.pack("<" + fmt, *values))

    def get(self, address, fmt="f"):
        return struct.unpack("<" + fmt, self.cpu.mem_read(address, struct.calcsize("<" + fmt)))[0]

    def call(self, address, edx=0, floating=True, stack_arguments=b"", registers=None, instruction_limit=100000):
        self.cpu.context_restore(self.initial_registers)
        self.cpu.reg_write(UC_X86_REG_EAX, CAR)
        self.cpu.reg_write(UC_X86_REG_EDX, edx & 0xFFFFFFFF)
        self.cpu.reg_write(UC_X86_REG_ESP, STACK)
        for register, value in (registers or {}).items():
            self.cpu.reg_write(register, value)
        # 0x004955d4: FNINIT, then clear PC and RC bits (24-bit, nearest).
        self.cpu.reg_write(UC_X86_REG_FPCW, 0x007F)
        self.put(STACK, "I", RETURN if floating else RETURN + 6)
        if stack_arguments:
            self.cpu.mem_write(STACK + 4, stack_arguments)
        end = RETURN + 6
        try:
            self.cpu.emu_start(address, end, count=instruction_limit)
        except UcError as error:
            raise RuntimeError(f"Original routine {address:#x} failed at {self.cpu.reg_read(UC_X86_REG_EIP):#x}") from error
        if self.cpu.reg_read(UC_X86_REG_EIP) != end:
            raise RuntimeError(f"Original routine {address:#x} exceeded instruction budget at {self.cpu.reg_read(UC_X86_REG_EIP):#x}")
        return self.get(RESULT) if floating else None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("bridge", type=Path)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable)
    cpp = ctypes.CDLL(str(args.bridge.resolve()))
    signatures = {
        "torque": [ctypes.POINTER(ctypes.c_float), ctypes.c_int],
        "slip": [ctypes.c_float, ctypes.c_float],
        "planar": [ctypes.c_float, ctypes.c_float],
        "steering": [ctypes.c_int, ctypes.c_float, ctypes.c_float, ctypes.c_float, ctypes.c_int, ctypes.c_int],
        "tire": [ctypes.c_float, ctypes.c_int, ctypes.c_int],
        "lateral": [ctypes.c_float],
        "handbrake": [ctypes.c_float, ctypes.c_int, ctypes.c_int, ctypes.c_int],
        "transfer": [ctypes.c_float, ctypes.c_int, ctypes.c_int],
    }
    for name, signature in signatures.items():
        getattr(cpp, name).argtypes = signature
        getattr(cpp, name).restype = ctypes.c_float
    cpp.roadGrip.argtypes = [ctypes.c_uint, ctypes.c_float, ctypes.c_float, ctypes.c_float,
                             ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.POINTER(ctypes.c_float)]
    cpp.roadGrip.restype = None
    rng = random.Random(0x4E465333)
    counts, failures = {}, []

    def check(name, inputs, expected, actual):
        counts[name] = counts.get(name, 0) + 1
        # Bitwise binary32 comparison, including signed zero.
        if struct.pack("<f", expected) != struct.pack("<f", actual):
            if sum(f["routine"] == name for f in failures) < 5:
                failures.append(dict(routine=name, inputs=inputs, expected=expected, actual=actual))
            counts[name + "_failed"] = counts.get(name + "_failed", 0) + 1

    for _ in range(10):
        curve = [f32(rng.uniform(0, 800)) for _ in range(41)]
        original.put(PERFORMANCE + 0x114, "41f", *curve)
        native_curve = (ctypes.c_float * 41)(*curve)
        for rpm in list(range(-1, 10501, 13)) + [0, 255, 256, 257, 10239, 10240, 10241]:
            check("torque", [rpm], original.call(0x4A8A99, rpm), cpp.torque(native_curve, rpm))

    for _ in range(3000):
        x, z = f32(rng.uniform(-100, 100)), f32(rng.uniform(-120, 120))
        original.put(CAR + 0x4EC, "f", x)
        original.put(CAR + 0x4F4, "f", z)
        original.call(0x4AD672, floating=False)
        check("slip", [x, z], original.get(CAR + 0x5B0), cpp.slip(x, z))
        original.call(0x4AD6EB, floating=False)
        check("planar", [x, z], original.get(CAR + 0x5A4), cpp.planar(x, z))
        v = f32(rng.uniform(-3, 3))
        original.put(CAR + 0x4EC, "f", v)
        original.call(0x4AE85B, floating=False)
        check("lateral", [v], original.get(CAR + 0x4EC), cpp.lateral(v))

        weather, gear, enabled = rng.randrange(3), rng.randrange(8), rng.randrange(2)
        original.put(CAR + 0x160, "i", weather)
        original.put(CAR + 0x5BC, "f", x)
        original.put(CAR + 0x594, "i", enabled)
        original.call(0x4AE5C2, floating=False)
        check("transfer", [x, enabled, weather], original.get(CAR + 0x5BC), cpp.transfer(x, enabled, weather))
        original.put(CAR + 0x50B, "B", gear)
        original.put(CAR + 0x50D, "B", enabled)
        original.put(CAR + 0x4F4, "f", v)
        original.call(0x4AE98B, floating=False)
        check("handbrake", [v, enabled, gear, weather], original.get(CAR + 0x4F4), cpp.handbrake(v, enabled, gear, weather))

        factor, special = f32(rng.uniform(0, 2)), rng.randrange(2)
        original.put(0x6FD4FC, "I", 0x20 if special else 0)
        original.put(ARGUMENT, "f", factor)
        check("tire", [factor, weather, special], original.call(0x4ABD9C, ARGUMENT), cpp.tire(factor, weather, special))

        command, airborne = rng.randrange(-128, 129), rng.randrange(2)
        slip, acceleration = f32(rng.uniform(-1, 1)), f32(rng.uniform(10, 30))
        original.put(CAR + 0x164, "h", airborne)
        original.put(CAR + 0x51C, "i", command)
        original.put(CAR + 0x4F4, "f", z)
        original.put(CAR + 0x5B0, "f", slip)
        original.put(PERFORMANCE + 0x23C, "f", acceleration)
        inputs = [command, z, slip, acceleration, enabled, airborne]
        check("steering", inputs, original.call(0x4AD2E1), cpp.steering(*inputs))

        surface, assisted, cheat = rng.randrange(16), rng.randrange(2), rng.randrange(2)
        normal, downforce = f32(rng.uniform(-1, 1)), f32(rng.uniform(0, 0.01))
        original.put(CAR + 0x18C, "i", surface)
        original.put(CAR + 0x134, "f", normal)
        original.put(PERFORMANCE + 0x24C, "f", downforce)
        original.put(0x6FD4A4, "i", assisted)
        original.put(0x6FD4FC, "I", cheat)
        original.call(0x4AAB41, floating=False)
        road = (ctypes.c_float * 8)()
        cpp.roadGrip(surface, normal, z, downforce, weather, assisted, cheat, road)
        for wheel in range(4):
            check("roadGrip", [surface, normal, z, downforce, weather, assisted, cheat, wheel],
                  original.get(CAR + 0x5D8 + 4 * wheel), road[wheel])
            check("downforce", [z, downforce, assisted, wheel], original.get(CAR + 0x5C8 + 4 * wheel), road[4 + wheel])

    report = dict(executable_sha256=original.sha256, seed=0x4E465333, comparison="binary32 bitwise", counts=counts, failures=failures)
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(counts, indent=2))
    if failures:
        print(json.dumps(failures[:3], indent=2))
        raise SystemExit(1)


if __name__ == "__main__":
    main()
