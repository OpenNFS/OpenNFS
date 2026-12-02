"""Load volume controls and exercise up to 1024 envelope ticks per bank variant."""
import argparse
import json
from pathlib import Path
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    parser.add_argument('audio_tool', type=Path, help='Path to AudioTool')
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    report = dict(banks=0, variants=0, multi_point_envelopes=0, volume_curves=0, modulation_curves=0, failures=[])
    for path in sorted(args.directory.rglob('*.bnk')):
        if path.name.startswith('._'):
            continue
        report['banks'] += 1
        result = subprocess.run([str(args.audio_tool.resolve()), "volume", str(path)], capture_output=True, text=True)
        if result.returncode:
            report['failures'].append(dict(file=str(path), error=result.stderr.strip()))
            continue
        for line in result.stdout.splitlines():
            slot, variant, points, curve, modulation = map(int, line.split())
            report['variants'] += 1
            report['multi_point_envelopes'] += points > 1
            report['volume_curves'] += bool(curve)
            report['modulation_curves'] += bool(modulation)
    args.report.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report))
    return int(not report['banks'] or bool(report['failures']))


if __name__ == '__main__':
    raise SystemExit(main())
