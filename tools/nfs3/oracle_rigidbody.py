"""Compare collision impulses, body clearance and integration with NFS3 x86."""
import argparse
import ctypes as c
import json
import math
from pathlib import Path
import random
import struct

from oracle import Oracle, CAR, ARGUMENT, f32
from oracle_dynamics import Vector, Motion
from unicorn.x86_const import UC_X86_REG_EBX, UC_X86_REG_ECX


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("bridge", type=Path)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable)
    cpp = c.CDLL(str(args.bridge.resolve()))
    vp = c.POINTER(Vector)
    cpp.collisionImpulse.argtypes = [c.POINTER(Motion), vp, vp] + [c.c_float] * 4
    cpp.collisionImpulse.restype = c.c_float
    cpp.integratePosition.argtypes, cpp.integratePosition.restype = [vp, vp], None
    cpp.boxClearance.argtypes, cpp.boxClearance.restype = [vp, c.POINTER(c.c_float), vp, vp, vp], c.c_float
    cpp.roadHeight.argtypes, cpp.roadHeight.restype = [vp, c.POINTER(c.c_float), vp], c.c_float
    cpp.rotationIncrement.argtypes = [vp, c.POINTER(c.c_float), c.POINTER(c.c_float)]
    cpp.rotationIncrement.restype = None
    cpp.roadBasis.argtypes = [c.POINTER(c.c_float), vp, c.c_float, c.c_int, c.POINTER(c.c_float)]
    cpp.roadBasis.restype = None
    cpp.pointContact.argtypes = [vp, c.POINTER(Motion), c.POINTER(c.c_float), vp, vp, vp] + [c.c_float] * 3
    cpp.pointContact.restype = c.c_float
    cpp.bodyPlane.argtypes = cpp.pointContact.argtypes + [c.c_int, c.c_float]
    cpp.bodyPlane.restype = c.c_float
    cpp.orthonormalize.argtypes, cpp.orthonormalize.restype = [c.POINTER(c.c_float)], None
    cpp.orientation.argtypes = [c.POINTER(c.c_float), vp, c.POINTER(c.c_float), c.POINTER(c.c_uint8)]
    cpp.orientation.restype = None
    rng = random.Random(0x42E820)
    counts, failures = {}, []
    def check(name, expected, actual, case):
        counts[name] = counts.get(name, 0) + 1
        if struct.pack("<f", expected) != struct.pack("<f", actual):
            counts[name + "_failed"] = counts.get(name + "_failed", 0) + 1
            if sum(f["field"] == name for f in failures) < 2:
                failures.append(dict(field=name, expected=expected, actual=actual, case=case))
    def vector(scale): return Vector(*[rng.uniform(-scale, scale) for _ in range(3)])
    def values(v): return [v.x, v.y, v.z]
    for case in range(5000):
        state = Motion(vector(100), vector(2))
        impulse, lever = vector(20000), vector(3)
        if case % 10 == 0: lever = Vector()
        mass = f32(rng.uniform(700, 3000))
        inverse_mass, inertia, scale = f32(1 / mass), f32(rng.uniform(.1, 8)), f32(rng.uniform(.1, 2))
        original.put(CAR + 0xA4, "3f", *values(state.velocity))
        original.put(CAR + 0xE4, "3f", *values(state.angularVelocity))
        original.put(CAR + 0xB0, "2f", mass, inverse_mass)
        original.put(CAR + 0x120, "f", inertia)
        expected = original.call(0x42E820, stack_arguments=struct.pack("<7f", *values(impulse), *values(lever), scale))
        check("impact", expected, cpp.collisionImpulse(state, impulse, lever, mass, inverse_mass, inertia, scale), case)
        for name, offset in [("velocity", 0xA4), ("angularVelocity", 0xE4)]:
            for index, axis in enumerate("xyz"):
                check(name + axis, original.get(CAR + offset + index * 4), getattr(getattr(state, name), axis), case)
        position, velocity, point = vector(1000), vector(100), vector(1000)
        original.put(CAR + 0x98, "3f", *values(position))
        original.put(CAR + 0xA4, "3f", *values(velocity))
        original.put(CAR + 0x89, "B", 1)
        original.call(0x4A2C60, floating=False)
        cpp.integratePosition(position, velocity)
        for index, axis in enumerate("xyz"):
            check("position" + axis, original.get(CAR + 0x98 + index * 4), getattr(position, axis), case)
        roll, pitch, yaw = [rng.uniform(-.5, .5) for _ in range(3)]
        cr, sr, cp, sp, cy, sy = math.cos(roll), math.sin(roll), math.cos(pitch), math.sin(pitch), math.cos(yaw), math.sin(yaw)
        basis = (c.c_float * 9)(cy*cr+sy*sp*sr, cp*sr, -sy*cr+cy*sp*sr,
                                -cy*sr+sy*sp*cr, cp*cr, sy*sr+cy*sp*cr, sy*cp, -sp, cy*cp)
        normal, half = Vector(basis[3], basis[4], basis[5]), Vector(1, .7, 2)
        original.put(CAR + 0xC0, "9f", *basis)
        original.put(CAR + 0x124, "9f", *basis)
        original.put(CAR + 0x148, "3f", *values(point))
        original.put(CAR + 0x114, "3f", *values(half))
        check("height", original.call(0x4A00D0), cpp.roadHeight(position, basis, point), case)
        # Use another plane normal so the clearance isn't always axis-aligned.
        normal = vector(1)
        original.put(CAR + 0x130, "3f", *values(normal))
        check("clearance", original.call(0x4A0440), cpp.boxClearance(position, basis, half, point, normal), case)
        player, alignment = rng.randrange(2), f32(rng.uniform(-1, 1))
        original.put(CAR + 0x200, "i", player * 4)
        original.put(ARGUMENT, "3f", *values(normal))
        original.call(0x4A0F30, edx=ARGUMENT, floating=False, stack_arguments=struct.pack("<f", alignment))
        result = (c.c_float * 9)()
        cpp.roadBasis(basis, normal, alignment, player, result)
        for index in range(9): check("roadBasis", original.get(CAR + 0x190 + index * 4), result[index], case)
        turns, accumulator = vector(.05), c.c_float(rng.uniform(0, .1))
        original.put(ARGUMENT, "f", accumulator.value)
        original.call(0x4A2CC0, floating=False, stack_arguments=struct.pack("<3fI", *values(turns), ARGUMENT))
        cpp.rotationIncrement(turns, accumulator, result)
        for index in range(9): check("rotationIncrement", original.get(CAR + index * 4), result[index], case)
        check("accumulatedTurns", original.get(ARGUMENT), accumulator.value, case)
        state = Motion(vector(100), vector(2))
        contact = Vector(position.x + rng.uniform(-2, 2), position.y + rng.uniform(-1, 1), position.z + rng.uniform(-2, 2))
        depth = rng.uniform(-.5, .5)
        point = Vector(contact.x - normal.x * depth, contact.y - normal.y * depth, contact.z - normal.z * depth)
        original.put(CAR + 0x98, "3f", *values(position))
        original.put(CAR + 0xA4, "3f", *values(state.velocity))
        original.put(CAR + 0xE4, "3f", *values(state.angularVelocity))
        original.put(CAR + 0x168, "f", 0)
        original.put(ARGUMENT, "3f", *values(contact))
        original.put(ARGUMENT + 16, "3f", *values(normal))
        original.put(ARGUMENT + 32, "3f", *values(point))
        original.call(0x42EE10, edx=ARGUMENT, floating=False,
                      registers={UC_X86_REG_EBX: ARGUMENT + 16, UC_X86_REG_ECX: ARGUMENT + 32})
        impact = cpp.pointContact(position, state, basis, contact, point, normal, mass, inverse_mass, inertia)
        check("contactImpact", original.get(CAR + 0x168), impact, case)
        for name, offset in [("velocity", 0xA4), ("angularVelocity", 0xE4)]:
            for index, axis in enumerate("xyz"):
                check("contact_" + name + axis, original.get(CAR + offset + index * 4), getattr(getattr(state, name), axis), case)
        for index, axis in enumerate("xyz"):
            check("contact_position" + axis, original.get(CAR + 0x98 + index * 4), getattr(position, axis), case)
        original.put(CAR, "9f", *basis)
        result = (c.c_float * 9)(*basis)
        original.call(0x4B7840, edx=10, floating=False)
        cpp.orthonormalize(result)
        for index in range(9): check("orthonormalize", original.get(CAR + index * 4), result[index], case)
        ticks = c.c_uint8(rng.choice([1, 32, 64]))
        accumulator = c.c_float(rng.uniform(0, .1))
        original.put(CAR + 0xC0, "9f", *basis)
        original.put(CAR + 0x88, "4B", 0, 1, 0, 0)
        original.put(CAR + 0x8C, "B", ticks.value)
        original.put(CAR + 0x94, "f", accumulator.value)
        original.put(CAR + 0x1C, "i", 0)
        original.put(0x5DD948, "I", ARGUMENT + 128) # One synthetic virtual-road record.
        original.put(0x7D3684, "i", 1000)
        original.call(0x4A2E20, edx=64, floating=False)
        result = (c.c_float * 9)(*basis)
        cpp.orientation(result, state.angularVelocity, accumulator, ticks)
        for index in range(9): check("orientation", original.get(CAR + 0xC0 + index * 4), result[index], case)
        check("orientationAccumulator", original.get(CAR + 0x94), accumulator.value, case)
        check("orientationTicks", float(original.get(CAR + 0x8C, "B")), float(ticks.value), case)
        airborne, threshold = rng.randrange(2), f32(rng.uniform(-.2, 2))
        original.put(CAR + 0xC0, "9f", *basis)
        original.put(CAR + 0x164, "h", airborne)
        original.put(CAR + 0x168, "f", 0)
        original.call(0x42EFE0, edx=ARGUMENT + 16, floating=False,
                      stack_arguments=struct.pack("<f", threshold), registers={UC_X86_REG_EBX: ARGUMENT + 32})
        impact = cpp.bodyPlane(position, state, basis, half, point, normal, mass, inverse_mass, inertia, airborne, threshold)
        check("bodyPlaneImpact", original.get(CAR + 0x168), impact, case)
        for name, offset in [("velocity", 0xA4), ("angularVelocity", 0xE4)]:
            for index, axis in enumerate("xyz"):
                check("bodyPlane_" + name + axis, original.get(CAR + offset + index * 4), getattr(getattr(state, name), axis), case)
        for index, axis in enumerate("xyz"):
            check("bodyPlane_position" + axis, original.get(CAR + 0x98 + index * 4), getattr(position, axis), case)
    args.report.write_text(json.dumps(dict(executable_sha256=original.sha256, counts=counts, failures=failures), indent=2) + "\n")
    print(json.dumps(counts, indent=2))
    if failures:
        print(json.dumps(failures[:6], indent=2))
        raise SystemExit(1)


if __name__ == "__main__":
    main()
