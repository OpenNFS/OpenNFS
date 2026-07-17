"""Compare original fog density state transitions, stopping at the driver boundary.

Executes 00470ad0 and 00472158 without stubs. Only the nfs3_ori.exe reference is
accepted: the Keiiko executable changes zero-density and disabled-state behaviour.
No claim about driver rasterization follows from this command-boundary check.
"""
import argparse
import ctypes as c
import json
import random
from pathlib import Path
from oracle import Oracle, STACK, RETURN
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EDX, UC_X86_REG_ESP, UC_X86_REG_EIP
from unicorn import UC_HOOK_CODE


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, {'07e987193ebeb4b30ac3912f90d8b98f2a34b37632dbad232ecfcea12fdb7c0a'})
    native = c.CDLL(str(args.bridge.resolve()))
    native.fogDistance.argtypes = [c.POINTER(c.c_int), c.POINTER(c.c_int), c.c_uint, c.POINTER(c.c_int)]
    native.fogDistance.restype = None
    rng = random.Random(0x470ad0)
    requests = [(50,1),(0,1),(0,0),(80,0),(0,1),(100,1),(101,1),(-1,1),(-2147483648,1),(2147483647,1)]
    requests += [(rng.choice([0,0,rng.randrange(-1000,1001)]),rng.randrange(2)) for _ in range(10000)]
    count = len(requests)
    densities = (c.c_int*count)(*(d for d,e in requests))
    enabled = (c.c_int*count)(*(e for d,e in requests))
    output = (c.c_int*(count*3))()
    native.fogDistance(densities,enabled,count,output)
    original.put(0x678b40,'i',-1)
    # Stop before the cached driver dispatcher; observe EAX/EDX, never replace
    # its result or skip any instructions inside the density conversion.
    original.cpu.hook_add(UC_HOOK_CODE,lambda cpu,address,size,data: cpu.emu_stop(),begin=0x431900,end=0x431900)
    failures = []
    commands = 0
    for i,(density,active) in enumerate(requests):
        cpu = original.cpu
        cpu.context_restore(original.initial_registers)
        cpu.reg_write(UC_X86_REG_ESP,STACK)
        cpu.reg_write(UC_X86_REG_EAX,density & 0xffffffff)
        original.put(STACK,'I',RETURN+6)
        original.put(0x7a3a64,'I',active)
        cpu.emu_start(0x470ad0,RETURN+6,count=1000)
        end = cpu.reg_read(UC_X86_REG_EIP)
        if end not in (0x431900,RETURN+6):
            raise RuntimeError(f'Unexpected stop at {end:#x}')
        command = end == 0x431900
        if command and cpu.reg_read(UC_X86_REG_EAX) != 14:
            raise RuntimeError('Unexpected renderer command')
        expected = [int(command),cpu.reg_read(UC_X86_REG_EDX) if command else 0,original.get(0x678b40,'i')]
        actual = list(output[i*3:i*3+3])
        commands += command
        if expected != actual:
            failures.append(dict(index=i,request=[density,active],expected=expected,actual=actual))
    report = dict(executable_sha256=original.sha256,cases=count,commands=commands,failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report))
    return bool(failures)


if __name__ == '__main__':
    raise SystemExit(main())
