"""Compare connected road/handling/contact/integration ticks with original x86."""
import argparse
import ctypes as c
import json
import math
from pathlib import Path
import random
import struct
from oracle import Oracle, CAR, PERFORMANCE, ARGUMENT, f32
from oracle_powertrain import Parameters, Derived, SETTINGS
from oracle_dynamics import Vector
from oracle_vehicle import VehicleParameters, VehicleState, Input
from oracle_road import Polygon


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("bridge", type=Path)
    parser.add_argument("--report", type=Path, required=True)
    parser.add_argument("--height", type=float, default=.5)
    parser.add_argument("--slope", type=float, default=0)
    parser.add_argument("--transition-slope", type=float, help="Change from level road to this gradient at z=10 metres")
    parser.add_argument("--roll", type=float, default=0, help="Initial roll in turns")
    parser.add_argument("--ceiling", type=float, default=0, help="Tunnel height; zero disables the ceiling")
    parser.add_argument("--object-z", type=float, help="Place a solid one-metre-radius object on the centreline")
    parser.add_argument("--automatic", action="store_true")
    parser.add_argument("--prestart", action="store_true", help="Run from tick zero through the countdown and first eight driving seconds")
    args = parser.parse_args()
    original = Oracle(args.executable)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.prepare.argtypes = [c.POINTER(Parameters), c.POINTER(Derived)]
    cpp.simulationCreate.argtypes = [c.POINTER(VehicleParameters), c.POINTER(Vector), c.POINTER(Vector), c.POINTER(c.c_float),
                                     c.POINTER(c.c_int32), c.POINTER(Polygon), c.c_uint, c.c_uint, c.c_float, c.POINTER(Vector), c.c_bool]
    cpp.simulationCreate.restype = c.c_void_p
    cpp.rotationIncrement.argtypes = [c.POINTER(Vector), c.POINTER(c.c_float), c.POINTER(c.c_float)]
    cpp.simulationDestroy.argtypes = [c.c_void_p]
    cpp.simulationTick.argtypes = [c.c_void_p, c.POINTER(Input), c.c_int, c.c_int, c.POINTER(VehicleState),
                                   c.POINTER(Vector), c.POINTER(c.c_float), c.POINTER(c.c_int)]
    rng = random.Random(0x4C48D0)
    p = VehicleParameters()
    p.automatic = args.automatic
    original.put(0x6FD548, "i", int(args.automatic))
    p.powertrain.mass, p.powertrain.maximumVelocity, p.powertrain.gasOffFactor = 1625, 93.055557, 0.35
    p.powertrain.minimumRPM, p.powertrain.redlineRPM, p.powertrain.gearCount = 1030, 7300, 7
    p.powertrain.shiftDelay, p.powertrain.serialNumber = 6, 16
    p.powertrain.velocityToRPM[:] = [-224.831268, 0, 244.404800, 160.820480, 118.499298, 93.106590, 71.946007, 0]
    p.powertrain.efficiency[:] = [0.8, 0, 0.98, 0.94, 0.8, 0.9, 1.1, 0]
    p.powertrain.shiftBlip[:] = [0, 0, 250, 250, 200, 150, 100, 100]
    p.powertrain.brakeBlip[:] = [0, 0, 270, 250, 200, 150, 100, 100]
    p.powertrain.torque[:] = [rng.uniform(100, 650) for _ in range(41)]
    p.inputs.brakeIncrease[:] = [64, 32, 16, 8, 4, 2, 1, 1]
    p.inputs.brakeDecrease[:] = [32] * 8
    p.inputs.turnIn, p.inputs.turnOut, p.inputs.steeringTune = 18, 32, 1
    p.inputs.digitalBrake = p.inputs.digitalSteering = True
    p.inverseYawInertia, p.frontDriveRatio, p.maximumBrakingDeceleration = f32(1 / f32(f32(p.powertrain.mass * 0.0833333) * 5)), 0.25, 12
    p.frontBrakeBias, p.frontGripBias, p.lateralGripMultiplier = 0.6, 0.5, 3.5
    p.minimumSteeringAcceleration, p.downforceMultiplier, p.loadTransferFactor, p.turningCircleRadius = 24, 0.002, 0.1, 12
    for offset, fmt, values in [(4, "f", [p.powertrain.mass]), (8, "i", [p.powertrain.gearCount]), (0x10, "i", [p.powertrain.shiftDelay]),
                                (0x14, "8i", p.powertrain.shiftBlip), (0x34, "8i", p.powertrain.brakeBlip),
                                (0x94, "8f", p.powertrain.velocityToRPM), (0xD4, "8f", p.powertrain.efficiency), (0x114, "41f", p.powertrain.torque),
                                (0x1C0, "ii", [p.powertrain.minimumRPM, p.powertrain.redlineRPM]), (0x1C8, "f", [p.powertrain.maximumVelocity]),
                                (0x250, "f", [p.powertrain.gasOffFactor]), (0x29C, "i", [p.powertrain.serialNumber]),
                                (0x1F0, "8f", p.inputs.brakeIncrease), (0x210, "8f", p.inputs.brakeDecrease),
                                (0x240, "2f", [p.inputs.turnIn, p.inputs.turnOut])]:
        original.put(PERFORMANCE + offset, fmt, *values)
    for name, offset in [("frontDriveRatio", 0x1D0), ("maximumBrakingDeceleration", 0x1D8), ("frontBrakeBias", 0x1DC),
                         ("frontGripBias", 0x234), ("minimumSteeringAcceleration", 0x23C), ("lateralGripMultiplier", 0x248),
                         ("downforceMultiplier", 0x24C), ("loadTransferFactor", 0x254), ("turningCircleRadius", 0x258)]:
        original.put(PERFORMANCE + offset, "f", getattr(p, name))
    original.put(SETTINGS + 0x40, "7f", 1, 0, 1, 1, 1, 1, 1)
    original.put(SETTINGS + 0x24, "i", 1)
    original.put(SETTINGS + 0x2C, "i", 1)
    original.put(0x7D3680, "i", 1)
    original.put(0x6FD3B0, "i", 2)
    original.put(0x6FD4F4, "i", 1)
    derived = Derived()
    cpp.prepare(p.powertrain, derived)
    block, virtual, vertices, polygons, metadata, positions, frames = 0x571370, ARGUMENT+256, ARGUMENT+1024, ARGUMENT+4096, ARGUMENT+4608, ARGUMENT+5120, ARGUMENT+5248
    centers, native = (c.c_int32 * 24)(), (Polygon * 8)()
    original.put(0x5DD940, "I", 8)
    original.put(0x5DD948, "I", virtual)
    ceiling_table = ARGUMENT + 6000
    original.put(0x552E54, "I", ceiling_table)
    original.put(ceiling_table, "8f", *([args.ceiling] * 8))
    for offset, pointer in [(0x3C, polygons), (0x70, vertices), (0x58C, positions), (0x594, metadata), (0x59C, frames)]:
        original.put(block + offset, "I", pointer)
    original.put(block + 0x584, "I", 0)
    obstacle = None if args.object_z is None else Vector(0, 0, args.object_z)
    if obstacle is not None:
        original.put(block + 0x5A0, "II", 1, ARGUMENT + 6100)
        original.put(ARGUMENT + 6100, "3i3HBB", 0, 0, round(args.object_z * 65536), 256, 0, 0, 0, 0)
    polygon_flags = 1 if obstacle is None else 0x41
    quantize = lambda value: max(-32768, min(32767, round(value * 32768)))
    fixed_multiply = lambda a,b: (a*b >> 16) + ((a*b >> 15) & 1)
    spacing = 1000 if args.transition_slope is None else 20
    def road_height(z):
        return z * args.slope if args.transition_slope is None else max(0, z - 10) * args.transition_slope
    for row in range(8):
        slope = args.slope if args.transition_slope is None else (0 if row == 0 else args.transition_slope)
        normal_scale = 1 / math.sqrt(1 + slope ** 2)
        ny, nz, fy, fz = quantize(normal_scale), quantize(-slope * normal_scale), quantize(slope * normal_scale), quantize(normal_scale)
        original.put(frames + row*12, "6h", 0, ny, nz, 0, fy, fz)
        right_x = (fixed_multiply(ny*2,fz*2) - fixed_multiply(nz*2,fy*2)) / 65536
        z = row * spacing
        centers[row*3+2] = z * 65536
        centers[row*3+1] = round(road_height(z) * 65536)
        original.put(virtual + row*36, "3i", *centers[row*3:row*3+3])
        original.put(virtual + row*36 + 14, "B", 0x22 if args.ceiling > 0 else 0)
        original.put(virtual + row*36 + 28, "2i", 1000 * 65536, 1000 * 65536)
        original.put(virtual + row*36 + 16, "12b", 0,127,0,0,0,0,127,0,127,0,0,0)
        original.put(positions + row*8, "HBBhh", row, 1, 0, -1, -1)
        front, rear = z + spacing/2, z - spacing/2
        if args.transition_slope is not None:
            if row == 0: rear = -1000
            if row == 7: front = 1000
        source = [(-1000,road_height(front),front),(1000,road_height(front),front),
                  (1000,road_height(rear),rear),(-1000,road_height(rear),rear)]
        original.put(vertices + row*48, "12f", *[v for point in source for v in point])
        original.put(polygons + row*14, "4H", *[row*4+i for i in range(4)])
        original.put(metadata + row*8, "BB", row, polygon_flags)
        native[row].vertices = (Vector * 4)(*[Vector(*source[i]) for i in [1,0,3,2]])
        native[row].frame = (c.c_float * 9)(right_x,0,0,0,ny/32768,nz/32768,0,fy/32768,fz/32768)
        native[row].flags = polygon_flags
    half, position = Vector(1,.5,2), Vector(0,args.height,0)
    basis = (c.c_float * 9)(1,0,0,0,1,0,0,0,1)
    cpp.rotationIncrement(Vector(0,0,args.roll),c.c_float(),basis)
    simulation = cpp.simulationCreate(p,half,position,basis,centers,native,8,1,args.ceiling,obstacle,args.prestart)
    original.cpu.mem_write(CAR, bytes(0x1000))
    original.put(CAR + 0x528, "I", PERFORMANCE)
    original.put(CAR + 0x220, "I", SETTINGS)
    original.put(CAR + 0x54C, "8f", *derived.rpmToVelocity)
    original.put(CAR + 0x56C, "8f", *derived.effectiveRatio)
    original.put(CAR + 0x58C, "f", derived.dragCoefficient)
    original.put(CAR + 0xB0, "2f", p.powertrain.mass, f32(1/p.powertrain.mass))
    original.put(CAR + 0x100, "f", p.inverseYawInertia)
    original.put(CAR + 0x114, "4f", 1,.5,2,f32(5.25**.5))
    original.put(CAR + 0x98, "3f", 0,args.height,0)
    original.put(CAR + 0xC0, "9f", *basis)
    original.put(CAR + 0x89, "B", 1)
    original.put(CAR + 0x8C, "B", 64)
    original.put(CAR + 0x200, "I", 4)
    original.put(CAR + 0x50A, "2B", 1,1)
    original.put(CAR + 0x590, "i", p.powertrain.minimumRPM)
    original.put(PERFORMANCE + 0x2E0, "f", 1)
    original.put(0x5EFDD8, "2f", .87,.5)
    original.put(0x7D3684, "i", 512)
    original.call(0x4A08C0, floating=False)
    original.call(0x4A2690, floating=False)
    original.call(0x4299A0, floating=False)
    counts, failures = {}, []
    object_impacts = 0
    def check(name, expected, actual, tick):
        counts[name] = counts.get(name, 0) + 1
        if struct.pack("<f", expected) != struct.pack("<f", actual):
            counts[name + "_failed"] = counts.get(name + "_failed", 0) + 1
            if len(failures)<20: failures.append(dict(field=name,expected=expected,actual=actual,tick=tick))
    state, airborne = VehicleState(), c.c_int()
    try:
        for tick in range(1024 if args.prestart else 512):
            driving_tick = tick - 512 if args.prestart else tick
            requested = Input(255 if driving_tick<320 else 0,255 if driving_tick>=384 else 0,
                              0 if driving_tick<128 else 64 if driving_tick<256 else -64)
            race_tick = tick if args.prestart else 512 + tick
            original.put(0x7D3684, "i", race_tick)
            original.put(0x7D3680, "i", int(race_tick >= 512))
            if tick%2==0:
                original.put(CAR + 0x504,"BBB",requested.throttle,requested.brake,2)
                original.put(CAR + 0x518,"i",requested.steering)
                stages = [0x4A08C0,0x4A2830,0x4AE4C1]
                if obstacle is not None:
                    stages.append(0x430DA0)
                for address in stages + [0x4A0140,0x4299A0]:
                    if address == 0x430DA0:
                        original.put(CAR + 0x168, "f", 0)
                    try:
                        original.call(address,floating=False)
                    except RuntimeError as error:
                        error.add_note(f"tick={tick}, position={original.get(CAR+0x98)}, {original.get(CAR+0x9C)}, {original.get(CAR+0xA0)}")
                        raise
                    if address == 0x430DA0 and original.get(CAR + 0x168) != 0:
                        object_impacts += 1
            original.call(0x4A2C60,floating=False)
            original.call(0x4A2E20,edx=64,floating=False)
            cpp.simulationTick(simulation,requested,2,0,state,position,basis,airborne)
            for name,offset,vector in [("position",0x98,position),("velocity",0xA4,state.motion.velocity),("angular",0xE4,state.motion.angularVelocity)]:
                for axis,letter in enumerate("xyz"): check(name+letter,original.get(CAR+offset+axis*4),getattr(vector,letter),tick)
            for i in range(9): check("basis"+str(i),original.get(CAR+0xC0+i*4),basis[i],tick)
            check("rpm",original.get(CAR+0x590,"i"),state.powertrain.rpm,tick)
            check("airborne",bool(original.get(CAR+0x164,"H")),airborne.value,tick)
    finally:
        cpp.simulationDestroy(simulation)
    if obstacle is not None and object_impacts == 0:
        failures.append(dict(field="object_coverage", expected="at least one impulse", actual=0))
    report=dict(counts=counts,failures=failures,object_impacts=object_impacts,
                scenario=dict(height=args.height,slope=args.slope,transition_slope=args.transition_slope,
                              roll=args.roll,ceiling=args.ceiling,object_z=args.object_z),
                final_position=[position.x,position.y,position.z],executable_sha256=original.sha256)
    args.report.write_text(json.dumps(report,indent=2)+"\n")
    print(json.dumps(report,indent=2))
    return int(bool(failures))


if __name__ == "__main__":
    raise SystemExit(main())
