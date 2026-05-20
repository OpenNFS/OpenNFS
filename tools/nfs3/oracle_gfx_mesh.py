"""Compare original flat-material geometric text triangles before rasterization.

Intercept only render-state setup and the triangle submission callback. Font
transformation, culling, projection and material evaluation execute unchanged.
"""
import argparse
import ctypes as c
import json
import math
import struct
from pathlib import Path
from oracle import Oracle, CAR, RETURN
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ESP, UC_X86_REG_EIP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("bridge", type=Path)
    parser.add_argument("font", type=Path)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable)
    native = c.CDLL(str(args.bridge.resolve()))
    native.projectGfx.argtypes = [c.c_char_p, c.c_char_p, c.c_int, c.c_int, c.c_float, c.c_float,
        c.POINTER(c.c_float), c.POINTER(c.c_float), c.c_uint, c.POINTER(c.c_float), c.POINTER(c.c_uint), c.c_uint]
    native.projectGfx.restype = c.c_int
    font_address, draw_address = 0x30000000, RETURN + 0x200
    font = bytearray(args.font.read_bytes())
    cursor = 0x2010
    for code in range(font[0], font[0] + font[1]):
        record = 16 + code * 32
        triangles, vertices = font[record + 1], font[record + 3]
        positions = cursor
        normals = positions + vertices * 12
        indices = normals + vertices * 12
        faces = indices + triangles * 3
        struct.pack_into("<4I", font, record + 16,
            font_address + positions, font_address + faces, font_address + normals, font_address + indices)
        cursor = faces + triangles * 12
    original.cpu.mem_map(font_address, (len(font) + 4095) & ~4095)
    original.cpu.mem_write(font_address, bytes(font))
    original.put(0x679010, "I", font_address)
    original.put(0x55B088, "i", 3)
    context = 0x55B08C + 3 * 0x238
    original.put(context, "2I", 3, 1)
    original.put(context + 44, "I", 0)
    original.put(0x9EF974, "I", draw_address)
    captured = []

    def hook(cpu, address, size, user):
        stack = cpu.reg_read(UC_X86_REG_ESP)
        if address == draw_address:
            triangle = []
            for i in range(3):
                pointer = original.get(stack + 4 + 4 * i, "I")
                triangle.append([original.get(pointer), original.get(pointer + 4),
                    original.get(pointer + 8), original.get(pointer + 16, "I")])
            captured.append(triangle)
        cpu.reg_write(UC_X86_REG_EIP, original.get(stack, "I"))
        cpu.reg_write(UC_X86_REG_ESP, stack + 4)

    for address in [0x431900, draw_address]:
        original.cpu.hook_add(UC_HOOK_CODE, hook, begin=address, end=address)
    failures, cases, maximum_error = [], 0, 0.
    for text in [b"1", b"2", b"3", b"GO"]:
        for angle in [0., .05, -.25, -.49, -.75, -.984375]:
            sine, cosine = math.sin(angle * 6.283184714), math.cos(angle * 6.283184714)
            matrix = (c.c_float * 9)(1, 0, 0, 0, cosine, sine, 0, -sine, cosine)
            light = (c.c_float * 3)(.2, -.3, -.9)
            for scale in [.03125, 1., 1.96875, 3.]:
                original.cpu.mem_write(CAR + 0x100, text + b"\0")
                original.cpu.mem_write(CAR + 0x200, bytes(matrix))
                original.cpu.mem_write(context + 32, bytes(light))
                original.put(context + 20, "I", 0xFFCF7700)
                captured.clear()
                original.call(0x475B50, 280, floating=False,
                    registers={UC_X86_REG_EAX: CAR + 0x100, UC_X86_REG_EBX: 160},
                    stack_arguments=struct.pack("<ffII", 30., scale, 0, CAR + 0x200), instruction_limit=1000000)
                vertices, colours = (c.c_float * 9000)(), (c.c_uint * 1000)()
                count = native.projectGfx(str(args.font.resolve()).encode(), text, 280, 160, scale, 30.,
                    matrix, light, 0xFFCF7700, vertices, colours, 1000)
                cases += 1
                mismatch = count != len(captured)
                for face in range(min(count, len(captured))):
                    for point in range(3):
                        expected = captured[face][point]
                        error = max(abs(vertices[face * 9 + point * 3 + axis] - expected[axis]) for axis in range(3))
                        maximum_error = max(maximum_error, error)
                        mismatch |= error > .0001 or colours[face] != expected[3]
                if mismatch and len(failures) < 8:
                    failures.append(dict(text=text.decode(), angle=angle, scale=scale,
                        original_triangles=len(captured), native_triangles=count,
                        first_original=captured[:1], first_native=list(vertices[:9]), colour=colours[0]))
    report = dict(executable_sha256=original.sha256, cases=cases, maximum_error=maximum_error,
        failures=failures, intercepted=["render state setup", "triangle submission"])
    args.report.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))
    if failures:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
