"""Compare installed EA music with FFmpeg, including partial final ADPCM groups."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory',type=Path)
    parser.add_argument('audio_tool',type=Path,help='Path to AudioTool')
    parser.add_argument('--ffmpeg',default='ffmpeg')
    parser.add_argument('--report',type=Path,required=True)
    args=parser.parse_args()
    results=[]
    with tempfile.TemporaryDirectory(prefix='opennfs-audio-') as temporary:
        temporary=Path(temporary)
        for source in sorted(args.directory.glob('*.ASF')):
            comparison=bytearray(source.read_bytes())
            cursor=frames=padding=0
            while cursor+8<=len(comparison):
                tag,size=struct.unpack_from('<4sI',comparison,cursor)
                if size<8 or cursor+size>len(comparison): raise ValueError('Invalid source chunk')
                if tag==b'SCDl':
                    count=struct.unpack_from('<I',comparison,cursor+8)[0]
                    frames+=count
                    if count%28:
                        if padding: raise ValueError('Multiple partial blocks need per-block comparison')
                        padding=28-count%28
                        if 12+((count+padding)//28)*30>size-8: raise ValueError('Partial group not padded in source')
                        struct.pack_into('<I',comparison,cursor+8,count+padding)
                    elif padding: raise ValueError('Partial block must be final')
                cursor+=size
            # Older FFmpeg rejects partial sample counts. Expose the already
            # stored padded group, then discard only its undeclared tail. No
            # compressed samples or histories are altered in this copy.
            reference_source=temporary/'reference.asf'
            reference_source.write_bytes(comparison)
            pcm=temporary/'native.pcm'
            reference=temporary/'reference.pcm'
            decoded=subprocess.run([str(args.audio_tool.resolve()), "decode",str(source),str(pcm)],capture_output=True,text=True,check=True)
            subprocess.run([args.ffmpeg,'-v','error','-xerror','-i',str(reference_source),
                            '-f','s16le','-acodec','pcm_s16le','-y',str(reference)],capture_output=True,check=True)
            actual=pcm.read_bytes()
            expected=reference.read_bytes()
            matched=len(actual)==frames*4 and len(expected)==(frames+padding)*4 and actual==expected[:frames*4]
            results.append(dict(file=source.name,frames=frames,padding_frames=padding,matched=matched,
                                pcm_sha256=hashlib.sha256(actual).hexdigest(),probe=decoded.stdout.strip()))
    report=dict(files=len(results),failed=sum(not item['matched'] for item in results),results=results)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(dict(files=report['files'],failed=report['failed'])))
    return int(not results or report['failed']!=0)


if __name__=='__main__': raise SystemExit(main())
