"""Compare real original road-search and aerodynamic code with the C++ port."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct

from oracle import Oracle, CAR, ARGUMENT, PERFORMANCE, f32
from oracle_dynamics import Vector, Motion
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX


class Polygon(c.Structure):
    _fields_ = [("vertices", Vector * 4), ("frame", c.c_float * 9), ("flags", c.c_uint8)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("bridge", type=Path)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.aerodynamics.argtypes = [c.POINTER(Motion), c.POINTER(c.c_float)] + [c.c_float] * 3 + [c.c_int] * 3
    cpp.overturned.argtypes = [c.POINTER(Motion), c.POINTER(c.c_float), c.POINTER(Vector), c.c_float, c.c_float, c.c_int]
    cpp.wheelContactPoints.argtypes = [c.POINTER(Vector), c.POINTER(c.c_float), c.POINTER(Vector), c.POINTER(Vector)] + [c.c_float] * 3 + [c.POINTER(Vector)]
    cpp.normalizeFixed.argtypes = [c.POINTER(c.c_int32)]
    cpp.rotationIncrement.argtypes = [c.POINTER(Vector), c.POINTER(c.c_float), c.POINTER(c.c_float)]
    cpp.blendRoadFrames.argtypes = [c.POINTER(c.c_float), c.POINTER(c.c_float), c.c_float, c.POINTER(c.c_float)]
    cpp.queryRoad.argtypes = [c.POINTER(Vector), c.POINTER(c.c_int32), c.POINTER(Polygon)] + [c.c_uint] * 3 + [c.c_int, c.POINTER(c.c_uint), c.POINTER(c.c_int)]
    cpp.roadWalls.argtypes = [c.POINTER(Vector), c.POINTER(Motion), c.POINTER(c.c_float), c.POINTER(Vector),
                             c.POINTER(c.c_int32), c.POINTER(Polygon)] + [c.c_uint] * 3 + [c.c_int] * 2 + [c.c_float] * 3
    cpp.roadWalls.restype = c.c_float
    cpp.surfaceProbes.argtypes = [c.POINTER(Vector), c.POINTER(Vector), c.POINTER(c.c_float), c.POINTER(Vector),
                                  c.POINTER(c.c_int32), c.POINTER(Polygon)] + [c.c_uint] * 3 + [c.POINTER(c.c_int)] * 2
    cpp.roadCeiling.argtypes = [c.POINTER(Vector), c.POINTER(c.c_int32), c.POINTER(Vector), c.c_uint]
    cpp.roadBounds.argtypes = [c.POINTER(Vector), c.POINTER(c.c_float), c.POINTER(Vector), c.POINTER(c.c_int32),
                              c.POINTER(Vector), c.c_uint, c.c_float, c.c_float]
    rng = random.Random(0x41F6E0)
    counts, failures = {}, []
    def check(name, expected, actual, case):
        counts[name] = counts.get(name, 0) + 1
        if struct.pack("<f", expected) != struct.pack("<f", actual):
            counts[name + "_failed"] = counts.get(name + "_failed", 0) + 1
            if len(failures) < 20: failures.append(dict(field=name, expected=expected, actual=actual, case=case))
    for case in range(5000):
        a, b, blend = [(c.c_float * 9)() for _ in range(3)]
        for matrix in [a, b]:
            cpp.rotationIncrement(Vector(*[rng.uniform(-.5, .5) for _ in range(3)]), c.c_float(), matrix)
        fraction = f32(rng.random())
        original.put(ARGUMENT, "9f", *a)
        original.put(ARGUMENT + 64, "9f", *b)
        original.call(0x4B7680, edx=ARGUMENT+64, floating=False,
                      stack_arguments=struct.pack("<fI", fraction, ARGUMENT+128), registers={UC_X86_REG_EAX: ARGUMENT})
        cpp.blendRoadFrames(a, b, fraction, blend)
        for index in range(9): check("blend_" + str(index), original.get(ARGUMENT+128+index*4), blend[index], case)
        fixed = (c.c_int32 * 3)(*[rng.randrange(-0x10000000, 0x10000001) for _ in range(3)])
        original.put(ARGUMENT, "3i", *fixed)
        original.call(0x4970C0, floating=False, registers={UC_X86_REG_EAX: ARGUMENT})
        cpp.normalizeFixed(fixed)
        for axis in range(3): check("fixed_normal_" + str(axis), original.get(ARGUMENT + axis*4, "i"), fixed[axis], case)
        body = (c.c_float * 9)(*[rng.uniform(-1, 1) for _ in range(9)])
        state = Motion(Vector(*[rng.uniform(-100, 100) for _ in range(3)]), Vector())
        alignment, speed, force = map(f32, [rng.uniform(-1, 1), rng.uniform(0, 100), rng.uniform(0, .1)])
        airborne, player, traffic = [rng.randrange(2) for _ in range(3)]
        original.put(CAR + 0xC0, "9f", *body)
        original.put(CAR + 0xA4, "3f", state.velocity.x, state.velocity.y, state.velocity.z)
        original.put(CAR + 0x10C, "f", alignment)
        original.put(CAR + 0xB8, "f", speed)
        original.put(PERFORMANCE + 0x24C, "f", force)
        original.put(CAR + 0x164, "h", airborne)
        original.put(CAR + 0x200, "I", 4 * player + 16 * traffic)
        original.call(0x4A2260, floating=False)
        cpp.aerodynamics(state, body, alignment, speed, force, airborne, player, traffic)
        for axis, name in enumerate("xyz"):
            check("aerodynamics_" + name, original.get(CAR + 0xA4 + axis * 4), getattr(state.velocity, name), case)
        normal = Vector(a[3], a[4], a[5])
        clearance = f32(rng.uniform(0, .3))
        state.angularVelocity = Vector(*[rng.uniform(-2, 2) for _ in range(3)])
        original.put(CAR + 0x130, "3f", normal.x, normal.y, normal.z)
        original.put(CAR + 0x15C, "f", clearance)
        original.put(CAR + 0xE4, "3f", state.angularVelocity.x, state.angularVelocity.y, state.angularVelocity.z)
        original.call(0x4AA8E7, floating=False)
        cpp.overturned(state, body, normal, alignment, clearance, airborne)
        for member, offset in [("velocity", 0xA4), ("angularVelocity", 0xE4)]:
            for axis, name in enumerate("xyz"):
                check("overturned_" + member + name, original.get(CAR + offset + axis * 4), getattr(getattr(state, member), name), case)
        position = Vector(*[rng.uniform(-1000, 1000) for _ in range(3)])
        half = Vector(*[rng.uniform(.3, 3) for _ in range(3)])
        height = f32(rng.uniform(-100, 100))
        points = (Vector * 4)()
        original.put(CAR + 0x98, "3f", position.x, position.y, position.z)
        original.put(CAR + 0x114, "3f", half.x, half.y, half.z)
        original.put(CAR + 0x158, "f", height)
        original.put(CAR + 0x190, "9f", *b)
        original.call(0x4A1090, floating=False)
        cpp.wheelContactPoints(position, b, normal, half, alignment, clearance, height, points)
        for wheel in range(4):
            for axis, name in enumerate("xyz"):
                check("wheel_contact_" + str(wheel) + name, original.get(CAR + 0x1B4 + wheel * 12 + axis * 4), getattr(points[wheel], name), case)

    # Eight road rows and four contiguous polygons per row, represented in the
    # original block/polygon/position layouts. No query routines are stubbed.
    block, virtual, vertices, polygons, metadata, positions, frames = 0x571370, ARGUMENT+256, ARGUMENT+1024, ARGUMENT+4096, ARGUMENT+4608, ARGUMENT+5120, ARGUMENT+5248
    centers = (c.c_int32 * 24)()
    native = (Polygon * 32)()
    original.put(0x5DD940, "I", 8)
    original.put(0x5DD948, "I", virtual)
    for offset, pointer in [(0x3C, polygons), (0x70, vertices), (0x58C, positions), (0x594, metadata), (0x59C, frames)]:
        original.put(block + offset, "I", pointer)
    original.put(block + 0x584, "I", 0)
    original.put(frames, "6h", 0, 32767, 0, 0, 0, 32767)
    for row in range(8):
        centers[row*3+2] = row * 20 * 65536
        original.put(virtual + row*36, "3i", 0, 0, row*20*65536)
        original.put(positions + row*8, "HBBhh", row*4, 4, 0, -1, -1)
        for column in range(4):
            index = row*4+column
            x, z = -20+column*10, row*20
            # Source FRD order, followed by the original 1,0,3,2 collision order.
            source = [(x, 0, z+10), (x+10, 0, z+10), (x+10, 0, z-10), (x, 0, z-10)]
            original.put(vertices + index*48, "12f", *[v for p in source for v in p])
            original.put(polygons + index*14, "4H", *[index*4+i for i in range(4)])
            original.put(metadata + index*8, "BB", 0, column+1)
            native[index].vertices = (Vector * 4)(*[Vector(*source[i]) for i in [1, 0, 3, 2]])
            native[index].frame = (c.c_float * 9)(1, 0, 0, 0, 32767 / 32768, 0, 0, 0, 32767 / 32768)
            native[index].flags = column+1
    for case in range(5000):
        point = Vector(rng.uniform(-29.99, 29.99), 0, rng.uniform(-9.99, 149.99))
        previous_row, previous_polygon = rng.randrange(8), rng.randrange(-1, 4)
        original.cpu.mem_write(CAR, bytes(0x78))
        original.put(CAR + 0x10, "i", previous_row)
        original.put(CAR + 0x70, "i", previous_polygon)
        original.put(ARGUMENT, "3i", *[round(f32(v*65536)) for v in [point.x, point.y, point.z]])
        original.call(0x41F6E0, edx=CAR, floating=False, registers={UC_X86_REG_EAX: ARGUMENT, UC_X86_REG_EBX: 1})
        row, polygon = c.c_uint(), c.c_int()
        cpp.queryRoad(point, centers, native, 8, 4, previous_row, previous_polygon, row, polygon)
        check("row", original.get(CAR + 0x10, "i"), row.value, case)
        check("polygon", original.get(CAR + 0x70, "i") if original.get(CAR + 0x14, "I") else -1, polygon.value, case)
    for case in range(5000):
        position = Vector(rng.uniform(-19.9, 19.9), rng.uniform(.3, 2), rng.uniform(10.1, 129.9))
        original.cpu.mem_write(CAR, bytes(0x300))
        original.put(ARGUMENT, "3i", *[round(f32(v * 65536)) for v in [position.x, position.y, position.z]])
        original.call(0x41F6E0, edx=CAR + 12, floating=False,
                      registers={UC_X86_REG_EAX: ARGUMENT, UC_X86_REG_EBX: 1})
        row, polygon = original.get(CAR + 0x1C, "i"), original.get(CAR + 0x7C, "i")
        state = Motion(Vector(*[rng.uniform(-80, 80) for _ in range(3)]), Vector(*[rng.uniform(-.1, .1) for _ in range(3)]))
        basis = (c.c_float * 9)()
        cpp.rotationIncrement(Vector(0, rng.uniform(-.5, .5), 0), c.c_float(), basis)
        half = Vector(1, .7, 2)
        airborne, mass = rng.randrange(2), f32(rng.uniform(700, 3000))
        inverse_mass, inertia = f32(1 / mass), f32(2.35)
        original.put(CAR + 0x98, "3f", position.x, position.y, position.z)
        original.put(CAR + 0xA4, "3f", state.velocity.x, state.velocity.y, state.velocity.z)
        original.put(CAR + 0xE4, "3f", state.angularVelocity.x, state.angularVelocity.y, state.angularVelocity.z)
        original.put(CAR + 0xC0, "9f", *basis)
        original.put(CAR + 0xB0, "2f", mass, inverse_mass)
        original.put(CAR + 0x114, "3f", half.x, half.y, half.z)
        original.put(CAR + 0x120, "f", inertia)
        original.put(CAR + 0x164, "h", airborne)
        original.call(0x4304B0, floating=False)
        impact = cpp.roadWalls(position, state, basis, half, centers, native, 8, 4, row, polygon, airborne, mass, inverse_mass, inertia)
        check("wallImpact", original.get(CAR + 0x168), impact, case)
        for member, offset in [("velocity", 0xA4), ("angularVelocity", 0xE4)]:
            for axis, name in enumerate("xyz"):
                check("wall_" + member + name, original.get(CAR + offset + axis * 4), getattr(getattr(state, member), name), case)
        for axis, name in enumerate("xyz"):
            check("wall_position" + name, original.get(CAR + 0x98 + axis * 4), getattr(position, name), case)
        original.call(0x4299A0, floating=False)
        probe_rows, probe_polygons = (c.c_int * 4)(), (c.c_int * 4)()
        cpp.surfaceProbes(position, state.velocity, basis, half, centers, native, 8, 4, row, probe_rows, probe_polygons)
        for probe in range(4):
            base = CAR + 0x300 + probe * 0x78
            check("surface_probe_row" + str(probe), original.get(base + 0x10, "i"), probe_rows[probe], case)
            check("surface_probe_polygon" + str(probe), original.get(base + 0x70, "i") if original.get(base + 0x14, "I") else -1,
                  probe_polygons[probe], case)
    for case in range(5000):
        position = Vector(*[rng.uniform(-50, 50) for _ in range(3)])
        center = (c.c_int32 * 3)(*[rng.randrange(-2000000, 2000000) for _ in range(3)])
        raw_right = [rng.randrange(-128, 128) for _ in range(3)]
        right = Vector(*[v / 128 for v in raw_right])
        flags = rng.randrange(256)
        original.put(virtual, "3i", *center)
        original.put(virtual + 14, "B", flags)
        original.put(virtual + 24, "3b", *raw_right)
        original.call(0x420BF0, floating=False, stack_arguments=struct.pack("<3fi", position.x, position.y, position.z, 0))
        check("ceilingSide", original.cpu.reg_read(UC_X86_REG_EAX), cpp.roadCeiling(position, center, right, flags), case)
        limits = [rng.randrange(65536, 20 * 65536) for _ in range(2)]
        original.put(virtual + 28, "2i", *limits)
        original.put(CAR + 0x98, "3f", position.x, position.y, position.z)
        original.put(CAR + 0x1C, "i", 0)
        original.call(0x4A0140, floating=False)
        cpp.roadBounds(position, basis, half, center, right, flags, limits[0] / 65536, limits[1] / 65536)
        for axis, name in enumerate("xyz"):
            check("bounds_position" + name, original.get(CAR + 0x98 + axis * 4), getattr(position, name), case)
    report = dict(executable_sha256=original.sha256, counts=counts, failures=failures)
    args.report.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))
    return int(bool(failures))


if __name__ == "__main__":
    raise SystemExit(main())
