"""Compare the complete original car-to-car narrow phase and response."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
from oracle import Oracle, CAR, ARGUMENT, f32
from oracle_dynamics import Vector, Motion
from unicorn.x86_const import UC_X86_REG_EBX


class Vehicle(c.Structure):
    _fields_ = [("position", Vector), ("basis", c.c_float * 9), ("halfExtents", Vector),
                ("motion", Motion), ("mass", c.c_float), ("inverseMass", c.c_float),
                ("rotationInertia", c.c_float), ("airborne", c.c_uint16), ("impact", c.c_float)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("bridge", type=Path)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.vehicleCollision.argtypes = [c.POINTER(Vehicle)] * 2
    cpp.trackObject.argtypes = [c.POINTER(Vehicle), c.POINTER(Vector), c.c_float, c.c_uint, c.c_float, c.c_float]
    cpp.trackObject.restype = c.c_float
    cpp.rotationIncrement.argtypes = [c.POINTER(Vector), c.POINTER(c.c_float), c.POINTER(c.c_float)]
    rng = random.Random(0x430C80)
    counts, failures = {}, []
    def values(v): return [v.x, v.y, v.z]
    def check(name, expected, actual, case):
        counts[name] = counts.get(name, 0) + 1
        if struct.pack("<f", expected) != struct.pack("<f", actual):
            counts[name + "_failed"] = counts.get(name + "_failed", 0) + 1
            if len(failures) < 20: failures.append(dict(field=name, expected=expected, actual=actual, case=case))
    for case in range(5000):
        vehicles = [Vehicle(), Vehicle()]
        for index, body in enumerate(vehicles):
            address = CAR + index * 0x1000
            body.position = Vector(*[rng.uniform(-3, 3) for _ in range(3)])
            cpp.rotationIncrement(Vector(*[rng.uniform(-.2, .2) for _ in range(3)]), c.c_float(), body.basis)
            body.halfExtents = Vector(rng.uniform(.8, 1.5), rng.uniform(.4, .9), rng.uniform(1.7, 2.6))
            body.mass = rng.uniform(700, 3000)
            body.inverseMass = 1 / body.mass
            body.rotationInertia = sum(v * v for v in values(body.halfExtents)) ** .5
            body.motion = Motion(Vector(*[rng.uniform(-40, 40) for _ in range(3)]), Vector(*[rng.uniform(-1, 1) for _ in range(3)]))
            original.cpu.mem_write(address, bytes(0x300))
            original.put(address + 0x98, "3f", *values(body.position))
            original.put(address + 0xC0, "9f", *body.basis)
            original.put(address + 0x114, "3f", *values(body.halfExtents))
            original.put(address + 0xB0, "2f", body.mass, body.inverseMass)
            original.put(address + 0x120, "f", body.rotationInertia)
            original.put(address + 0xA4, "3f", *values(body.motion.velocity))
            original.put(address + 0xE4, "3f", *values(body.motion.angularVelocity))
        original.call(0x430C80, edx=CAR + 0x1000, floating=False)
        cpp.vehicleCollision(*vehicles)
        for index, body in enumerate(vehicles):
            address = CAR + index * 0x1000
            for member, offset, vector in [("position", 0x98, body.position), ("velocity", 0xA4, body.motion.velocity),
                                           ("angular", 0xE4, body.motion.angularVelocity)]:
                for axis, name in enumerate("xyz"):
                    check(str(index) + member + name, original.get(address + offset + axis * 4), getattr(vector, name), case)
            check(str(index) + "impact", original.get(address + 0x168), body.impact, case)
            check(str(index) + "airborne", original.get(address + 0x164, "H"), body.airborne, case)
        body = vehicles[0]
        original.put(CAR + 0xC, "I", ARGUMENT)
        original.put(ARGUMENT + 0x5A0, "II", 1, ARGUMENT + 0x800)
        object_point = [rng.randrange(-4*65536, 4*65536) for _ in range(3)]
        raw_radius, kind = rng.randrange(32, 1024), rng.choice([0, 1, 3, 0x12])
        original.put(ARGUMENT + 0x800, "3i3HBB", *object_point, raw_radius, 0, 0, 0, kind)
        clearance, speed = f32(rng.uniform(0, 2)), f32(rng.uniform(0, 40))
        original.put(CAR + 0x15C, "f", clearance)
        original.put(CAR + 0xB8, "f", speed)
        original.put(CAR + 0x168, "f", 0)
        original.call(0x430DA0, floating=False)
        radius = raw_radius >> 1 if kind & 15 == 1 else raw_radius * 2 if kind & 15 == 2 else raw_radius
        impact = cpp.trackObject(body, Vector(*[v/65536 for v in object_point]), radius/256, kind, clearance, speed)
        check("objectImpact", original.get(CAR + 0x168), impact, case)
        for member, offset, vector in [("position", 0x98, body.position), ("velocity", 0xA4, body.motion.velocity),
                                       ("angular", 0xE4, body.motion.angularVelocity)]:
            for axis, name in enumerate("xyz"):
                check("object_" + member + name, original.get(CAR + offset + axis*4), getattr(vector, name), case)
    report = dict(executable_sha256=original.sha256, counts=counts, failures=failures)
    args.report.write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))
    return int(bool(failures))


if __name__ == "__main__":
    raise SystemExit(main())
