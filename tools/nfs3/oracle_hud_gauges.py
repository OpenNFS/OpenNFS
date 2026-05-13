"""Compare NFS3 small-gauge vertices before tachometer clipping/submission."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
import struct
from oracle import Oracle, CAR, STACK, RETURN, f32
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_ESP, UC_X86_REG_FPCW, UC_X86_REG_EIP


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable)
    cpp = c.CDLL(str(args.bridge.resolve()))
    cpp.nfs3HudNeedle.argtypes = [c.c_int] + [c.c_float] * 5 + [c.POINTER(c.c_float)]
    cpp.nfs3HudNeedle.restype = None
    vertices = CAR + 0x1000
    original.put(0x791b38, 'I', vertices)
    original.put(0x791b2c, 'I', vertices)
    original.put(0x791b34, 'I', CAR + 0x2000)
    original.put(0x6fd3b0, 'I', 0)
    original.put(0x5e10b0, 'I', CAR + 0x3000)
    original.put(CAR + 0x3008, 'I', CAR)
    original.put(0x6fbc6c, 'I', 3)  # Fixed-face analog tachometer.
    rng = random.Random(0x48a220)
    maximum_error = 0.
    cases = 10000
    for kind in (0, 1):
        for case in range(cases):
            reading = float(rng.randrange(12001)) if kind else f32(rng.uniform(0, 130))
            if case == 0: reading = 0.
            left, top = f32(rng.uniform(0, 3000)), f32(rng.uniform(0, 1500))
            right, bottom = f32(left + rng.uniform(32, 256)), f32(top + rng.uniform(32, 256))
            scale = f32(f32(right - left) / 64)
            centre = [f32(f32(left + right) * .5), f32(f32(top + bottom) * .5)]
            original.put(vertices + 0xc0, '2f', *centre)
            original.put(0x791b14, 'f', scale)
            original.put(0x724768, '2f', *centre)
            original.put(0x724758, 'f', f32(scale * f32(21.33333396911621)))
            original.put(0x724778, 'f', f32(scale * 4))
            if not kind:
                original.call(0x48a220, floating=False, registers={UC_X86_REG_EAX: 0},
                              stack_arguments=struct.pack('<fI', reading, 0xffffffff))
                offsets = (0x80, 0xa0, 0xe0)
            else:
                original.cpu.context_restore(original.initial_registers)
                for register, value in [(UC_X86_REG_EAX,0), (UC_X86_REG_EDX,int(reading)),
                                        (UC_X86_REG_EBX,9000), (UC_X86_REG_ECX,0xffffffff),
                                        (UC_X86_REG_ESP,STACK), (UC_X86_REG_FPCW,0x7f)]:
                    original.cpu.reg_write(register,value)
                original.put(STACK,'I',RETURN+6)
                original.cpu.emu_start(0x489e00,0x487a30,count=10000)
                if original.cpu.reg_read(UC_X86_REG_EIP) != 0x487a30:
                    raise RuntimeError('Did not reach triangle clipping boundary')
                offsets = (0x80,0xa0,0xc0)
            expected = [original.get(vertices + offset + axis*4) for offset in offsets for axis in (0,1)]
            actual = (c.c_float*6)()
            cpp.nfs3HudNeedle(kind,reading,left,top,right,bottom,actual)
            error = max(abs(a-b) for a,b in zip(expected,actual))
            maximum_error = max(maximum_error,error)
            if error > .002: raise AssertionError((kind,case,reading,expected,list(actual),error))
    report = dict(executable_sha256=original.sha256,cases_per_gauge=cases,maximum_pixel_error=maximum_error,
                  tolerance_pixels=.002,mismatches=0,stubs=[],
                  scope='small fixed-face gauge vertices; prepared size/centre; before tachometer clipping')
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report))


if __name__ == '__main__':
    main()
