"""Compare a real race field's per-tick state across rendering frame rates.

Build NFS3RaceFieldProbe first. Its working directory must contain assets/ and
resolve ../resources to the installation used by OpenNFS.
"""
import argparse
from pathlib import Path
import re
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("--workdir", type=Path, required=True)
    parser.add_argument("--track", default="trk000")
    parser.add_argument("--car", default="corv")
    args = parser.parse_args()
    expected = None
    for rate in (32, 60, 64, 128, 144):
        result = subprocess.run(
            [str(args.executable.resolve()), "3", args.track, args.car, str(rate)],
            cwd=args.workdir, capture_output=True, text=True, errors="replace",
        )
        output = result.stdout + result.stderr
        match = re.search(r"^Field trace (\d+) ticks (\d+)$", output, re.MULTILINE)
        if result.returncode or not match:
            raise RuntimeError(f"{rate} FPS probe failed:\n{output[-6000:]}")
        actual = match.groups()
        if expected is not None and actual != expected:
            raise RuntimeError(f"{rate} FPS differs: {actual}, expected {expected}")
        expected = actual
        print(f"{rate} FPS: trace {actual[0]}, {actual[1]} ticks")


if __name__ == "__main__":
    main()
