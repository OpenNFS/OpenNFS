"""Validate bank PCM against vgmstream while retaining original sparse slot IDs."""
import argparse
import array
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import wave


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory',type=Path)
    parser.add_argument('audio_tool',type=Path,help='Path to AudioTool')
    parser.add_argument('vgmstream',type=Path)
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    results=[]
    codecs={}
    failures=[]
    differences={}
    for source in sorted(args.directory.rglob('*.BNK')):
        if source.name.startswith('._'): continue # macOS resource-fork sidecars are not banks.
        with tempfile.TemporaryDirectory(prefix='opennfs-bank-') as temporary:
            output=Path(temporary)
            result=subprocess.run([str(args.audio_tool.resolve()), "bank",str(source),str(output)],capture_output=True,text=True)
            if result.returncode:
                failures.append(dict(file=str(source),error=result.stderr.strip()))
                continue
            sounds=[list(map(int,line.split())) for line in result.stdout.splitlines()]
            decoded=0
            for subsong,(slot,codec,rate,channels,frames,start,end) in enumerate(sounds,1):
                codecs[str(codec)]=codecs.get(str(codec),0)+1
                if codec not in (0,7,9): continue
                reference=output/'reference.wav'
                subprocess.run([str(args.vgmstream.resolve()),'-i','-s',str(subsong),'-o',str(reference),str(source)],capture_output=True,check=True)
                with wave.open(str(reference),'rb') as wav:
                    format_matches=(wav.getframerate()==rate and wav.getnchannels()==channels and wav.getnframes()==frames)
                    expected=wav.readframes(wav.getnframes())
                actual=(output/(str(slot)+'.pcm')).read_bytes()
                if not format_matches or len(actual)!=len(expected):
                    failures.append(dict(file=str(source),slot=slot,error='PCM format or length mismatch'))
                elif actual!=expected:
                    native=array.array('h',actual)
                    reference_pcm=array.array('h',expected)
                    if sys.byteorder!='little':
                        native.byteswap()
                        reference_pcm.byteswap()
                    errors=[abs(a-b) for a,b in zip(native,reference_pcm) if a!=b]
                    stats=differences.setdefault(str(codec),dict(samples=0,values=0,max_absolute_error=0))
                    stats['samples']+=1
                    stats['values']+=len(errors)
                    stats['max_absolute_error']=max(stats['max_absolute_error'],max(errors))
                    failures.append(dict(file=str(source),slot=slot,error='PCM mismatch',
                                         differing_values=len(errors),max_absolute_error=max(errors)))
                decoded+=1
            results.append(dict(file=str(source.relative_to(args.directory)),sounds=len(sounds),pcm_samples=decoded))
    report=dict(banks=len(results),codecs=codecs,pcm_samples=sum(r['pcm_samples'] for r in results),
                failed=len(failures),differences=differences,failures=failures,results=results)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps({k:v for k,v in report.items() if k not in ('results','failures')}))
    return int(not results or bool(failures))


if __name__=='__main__': raise SystemExit(main())
