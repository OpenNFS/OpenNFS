"""Verify original AI CARP descriptors and adapt every installed car's curve."""
import argparse
import json
import struct
import subprocess
from pathlib import Path
from oracle_handling import Oracle, SUPPORTED_SHA256


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('executable',type=Path)
    ap.add_argument('cars',type=Path)
    ap.add_argument('native_test',type=Path)
    ap.add_argument('--extract',type=Path,required=True)
    ap.add_argument('--report',type=Path,required=True)
    args=ap.parse_args()
    original=Oracle(args.executable,SUPPORTED_SHA256)
    descriptors=[]
    for section in range(8):
        address=0x5bd9c8+section*20
        entry=original.get(address+4,'I'); offset=original.get(address+8,'I')
        kind=original.get(address+12,'H'); count=original.get(address+14,'H')
        if (entry,offset,kind,count)!=(67+section,0x2a4+section*56,4,14):
            raise RuntimeError(f'Unexpected original AI descriptor at {address:#x}')
        descriptors.append(dict(entry=entry,offset=hex(offset),element_type=kind,samples=count))
    results=[]
    for archive in sorted(args.cars.glob('*/CAR.VIV')):
        raw=archive.read_bytes()
        if raw[:4]!=b'BIGF': raise ValueError(f'Unsupported archive: {archive}')
        count=struct.unpack_from('>I',raw,8)[0]
        cursor=16
        contents=None
        for _ in range(count):
            offset,size=struct.unpack_from('>II',raw,cursor); cursor+=8
            end=raw.index(b'\0',cursor); name=raw[cursor:end].decode('ascii'); cursor=end+1
            if name.lower()=='carp.txt':
                if offset+size>len(raw): raise ValueError(f'Truncated CARP in {archive}')
                contents=raw[offset:offset+size]
        if contents is None: raise ValueError(f'Missing CARP in {archive}')
        destination=args.extract/archive.parent.name/'carp.txt'
        destination.parent.mkdir(parents=True,exist_ok=True)
        destination.write_bytes(contents)
        run=subprocess.run([str(args.native_test.resolve()),str(destination.resolve())],capture_output=True,text=True)
        results.append(dict(car=archive.parent.name,passed=run.returncode==0,output=(run.stdout+run.stderr).strip()))
    if not results: raise ValueError('No installed car archives found')
    report=dict(executable_sha256=original.sha256,descriptors=descriptors,cars=len(results),
                failed=sum(not result['passed'] for result in results),results=results)
    args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(dict(cars=report['cars'],failed=report['failed']),indent=2))
    return int(report['failed']!=0)


if __name__=='__main__': raise SystemExit(main())
