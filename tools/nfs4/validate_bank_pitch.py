"""Load bank pitch controls and evaluate all 128 input codes for every variant."""
import argparse
import json
from pathlib import Path
import subprocess


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory',type=Path)
    parser.add_argument('audio_tool',type=Path,help='Path to AudioTool')
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    banks=variants=pitch_curves=modulation_curves=0
    failures=[]
    for source in sorted(args.directory.rglob('*.bnk')):
        if source.name.startswith('._'): continue
        result=subprocess.run([str(args.audio_tool.resolve()), "pitch",str(source)],capture_output=True,text=True)
        banks+=1
        if result.returncode:
            failures.append(dict(file=str(source),error=result.stderr.strip()))
            continue
        for line in result.stdout.splitlines():
            slot,variant,root,cents,depth,pitch_length,modulation_length=map(int,line.split())
            variants+=1
            pitch_curves+=bool(pitch_length)
            modulation_curves+=bool(modulation_length)
    report=dict(banks=banks,variants=variants,pitch_curves=pitch_curves,modulation_curves=modulation_curves,
                failed=len(failures),failures=failures)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report))
    return int(not banks or bool(failures))


if __name__=='__main__': raise SystemExit(main())
