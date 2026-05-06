"""Run original group ID selection and sequential grouped sample completion."""
import argparse
import ctypes as c
import json
from pathlib import Path
import random
from oracle_handling import Oracle, SUPPORTED_SHA256
from unicorn.x86_const import UC_X86_REG_EAX


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('bridge', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    original = Oracle(args.executable, SUPPORTED_SHA256)
    native = c.CDLL(str(args.bridge.resolve()))
    native.voiceGroup.argtypes = [c.POINTER(c.c_int), c.c_int, c.c_int, c.c_uint, c.c_int]
    native.voiceGroup.restype = c.c_int
    rng = random.Random(0x564e04)
    layout = [(0, 'i'), (12, 'B'), (55, 'B'), (54, 'B'), (16, 'i')]
    failures = []
    counts = dict(group_ids=0, completions=0, retained=0, paired_free=0)
    for scene in range(2000):
        data = []
        groups = rng.sample(range(1, 256), 4)
        tails = {group: rng.randrange(8) for group in groups}
        for i in range(32):
            group = groups[i // 8]
            values = [i + 32, 1, group, int(i % 8 == tails[group]), c.c_int(rng.getrandbits(32)).value]
            if scene % 4 == 0:
                values[2:4] = [0, 0]
            data.extend(values)
            original.cpu.mem_write(0x9ef3b8 + i * 100, bytes(100))
            for (offset, fmt), value in zip(layout, values): original.put(0x9ef3b8 + i * 100 + offset, fmt, value)
        actual = (c.c_int * len(data))(*data)
        order = list(range(32))
        rng.shuffle(order)
        previous = rng.choice([0, 254, 255, groups[0] - 1, rng.randrange(256)])
        original.put(0x5c6204, 'B', previous)
        # Keep tables alive across completion calls; ID reuse is checked at each
        # stage, including status-2 retained handles and entirely freed groups.
        for step, slot in enumerate(order):
            original.call(0x563d88, floating=False)
            expected_group = original.get(0x5c6204, 'B')
            group = native.voiceGroup(actual, 0, 0, 0, previous)
            counts['group_ids'] += 1
            if group != expected_group:
                failures.append(dict(scene=scene, step=step, group=group, expected_group=expected_group))
                break
            previous = group
            before = list(actual)
            clock = rng.getrandbits(32)
            original.put(0x9ef378, 'I', clock)
            original.call(0x564e04, floating=False, registers={UC_X86_REG_EAX: slot})
            native.voiceGroup(actual, 1, slot, clock, previous)
            expected = [original.get(0x9ef3b8 + i * 100 + offset, fmt) for i in range(32) for offset, fmt in layout]
            counts['completions'] += 1
            counts['retained'] += int(expected[slot * 5 + 1] == 2)
            counts['paired_free'] += int(sum(before[i * 5 + 1] != 0 and expected[i * 5 + 1] == 0 for i in range(32)) == 2)
            if list(actual) != expected:
                failures.append(dict(scene=scene, step=step, slot=slot, before=before, actual=list(actual), expected=expected))
                break
        if failures: break
    report = dict(executable_sha256=original.sha256, counts=counts, failed=len(failures), failures=failures)
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
