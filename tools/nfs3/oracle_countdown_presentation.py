"""Run original 00482620 through its final draw call.

Only formatting/localization and the final renderer are intercepted. Original
viewport lookup, text measurement and rotation run unchanged. This validates
draw arguments, not rasterization, shading or the localization database.
"""
import argparse
import ctypes as c
import json
import struct
from pathlib import Path
from oracle import Oracle, CAR, RETURN
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_EDX, UC_X86_REG_ESP, UC_X86_REG_EIP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("bridge", type=Path)
    parser.add_argument("font", type=Path)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable)
    native = c.CDLL(str(args.bridge.resolve()))
    native.countdownPresentation.argtypes = [c.c_int] * 7 + [c.POINTER(c.c_float), c.c_uint, c.POINTER(c.c_int), c.POINTER(c.c_float)]
    native.countdownPresentation.restype = None
    font = args.font.read_bytes()
    original.cpu.mem_write(CAR + 0x3000, font[:0x2010])
    original.put(0x679010, "I", CAR + 0x3000)
    original.cpu.mem_write(CAR + 0x9000, b"GO\0")
    captured = []

    def hook(cpu, address, size, user):
        stack = cpu.reg_read(UC_X86_REG_ESP)
        if address == 0x475B50:
            rotation = original.get(stack + 16, "I")
            captured.append(([cpu.reg_read(UC_X86_REG_EDX), cpu.reg_read(UC_X86_REG_EBX)],
                [original.get(stack + 8), original.get(stack + 4)] +
                list(struct.unpack("<9f", cpu.mem_read(rotation, 36)))))
            cpu.reg_write(UC_X86_REG_EIP, RETURN + 6)
            return
        if address == 0x4DF690:
            destination = original.get(stack + 4, "I")
            digit = original.get(stack + 12, "I")
            cpu.mem_write(destination, str(digit).encode() + b"\0")
        else:
            if cpu.reg_read(UC_X86_REG_EAX) != 0x150:
                raise RuntimeError("Unexpected localization key")
            cpu.reg_write(UC_X86_REG_EAX, CAR + 0x9000)
        cpu.reg_write(UC_X86_REG_EIP, original.get(stack, "I"))
        cpu.reg_write(UC_X86_REG_ESP, stack + 4)

    for address in [0x475B50, 0x4DF690, 0x4D1850]:
        original.cpu.hook_add(UC_HOOK_CODE, hook, begin=address, end=address)
    count, failures, maximum_rotation_error = 0, [], 0.
    for viewport in [(0, 0, 640, 480), (0, 0, 1920, 1080), (13, 21, 853, 477)]:
        for split in [0, 1]:
            for tick in range(280, 550):
                for signal in range(5):
                    original.put(0x7CDA70, "4i", *viewport)
                    original.put(0x7D3684, "i", tick)
                    original.put(0x552858, "B", signal)
                    original.put(0x6FD3B0, "i", split)
                    captured.clear()
                    original.call(0x482620, floating=False)
                    text = "GO" if signal == 0 else str(signal)
                    advances = [struct.unpack_from("<f", font, 16 + ord(ch) * 32 + 4)[0] for ch in text]
                    placement, values = (c.c_int * 3)(), (c.c_float * 11)()
                    native.countdownPresentation(tick, signal, *viewport, split,
                        (c.c_float * len(advances))(*advances), len(advances), placement, values)
                    count += 1
                    mismatch = bool(placement[0]) != bool(captured)
                    if captured:
                        xy, expected = captured[0]
                        rotation_error = max(abs(a - b) for a, b in zip(values[2:], expected[2:]))
                        maximum_rotation_error = max(maximum_rotation_error, rotation_error)
                        mismatch |= list(placement[1:]) != xy or list(values[:2]) != expected[:2] or rotation_error > 0.000001
                    if mismatch and len(failures) < 10:
                        failures.append(dict(tick=tick, signal=signal, viewport=viewport, split=split,
                            expected=captured, actual=[list(placement), list(values)]))
    report = dict(executable_sha256=original.sha256, cases=count,
        maximum_rotation_error=maximum_rotation_error, failures=failures,
        intercepted=["sprintf", "localization", "final glyph renderer"])
    args.report.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))
    if failures:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
