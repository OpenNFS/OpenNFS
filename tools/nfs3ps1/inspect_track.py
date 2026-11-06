"""Audit PS1 TRK/COL records without interpreting unknown bytes as geometry.

Writes a JSON inventory, raw unknown extra blocks, and separate OBJ files for
each road LOD. The OBJ files are diagnostic meshes, without scenery/materials.
Usage: python tools/nfs3ps1/inspect_track.py resources/NFS_3_PS1/zzztr02b.trk --output build/tr02b-audit
For NFS2 PS1 (PC-layout vertices/polygons), add --game nfs2.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct


class Audit:
    def __init__(self, path, output, nfs2=False):
        self.path, self.output = path, output
        self.data = path.read_bytes()
        self.covered = bytearray(len(self.data))
        self.records = []
        self.vertex_bytes, self.polygon_bytes = (6, 8) if nfs2 else (8, 6)

    def unpack(self, fmt, offset):
        return struct.unpack_from('<' + fmt, self.data, offset)

    def mark(self, start, size):
        if start < 0 or size < 0 or start + size > len(self.data):
            raise ValueError(f'{self.path}: invalid extent {start:#x}+{size:#x}')
        self.covered[start:start + size] = b'\1' * size

    def extra(self, offset, owner):
        size, kind, count = self.unpack('IHH', offset)
        if size < 8:
            raise ValueError(f'Invalid extra block at {offset:#x}')
        self.mark(offset, size)
        record = dict(owner=owner, offset=offset, size=size, kind=kind, count=count)
        if kind not in (2, 4, 5, 6, 7, 8, 9, 13, 15, 18, 19):
            name = f'{self.path.stem}-{offset:08x}-xb{kind}.bin'
            (self.output / name).write_bytes(self.data[offset:offset + size])
            record['raw_file'] = name
            record['payload_hex'] = self.data[offset + 8:offset + size].hex()
        if kind in (7, 18, 19):
            references, cursor = [], offset + 8
            for _ in range(count):
                length, ref_type, index = self.unpack('HBB', cursor)
                if length < 4 or cursor + length > offset + size:
                    raise ValueError(f'Invalid structure reference at {cursor:#x}')
                reference = dict(offset=cursor, size=length, type=ref_type, structure=index)
                if ref_type in (1, 4):
                    reference['position'] = self.unpack('3i', cursor + 4)
                    reference['tail_hex'] = self.data[cursor + 16:cursor + length].hex()
                elif ref_type == 3:
                    reference['frames'], reference['delay'] = self.unpack('HH', cursor + 4)
                references.append(reference)
                cursor += length
            record['references'] = references
        if kind == 8:
            meshes, cursor = [], offset + 8
            for index in range(count):
                length, vertices, polygons = self.unpack('IHH', cursor)
                if length < 8 + vertices * self.vertex_bytes + polygons * self.polygon_bytes or cursor + length > offset + size:
                    raise ValueError(f'Invalid structure at {cursor:#x}')
                meshes.append(dict(index=index, offset=cursor, size=length, vertices=vertices, polygons=polygons))
                cursor += length
            record['structures'] = meshes
        self.records.append(record)

    def report(self):
        gaps, cursor = [], 0
        while cursor < len(self.data):
            if self.covered[cursor]:
                cursor += 1
                continue
            start = cursor
            while cursor < len(self.data) and not self.covered[cursor]:
                cursor += 1
            gaps.append(dict(offset=start, size=cursor-start, nonzero=sum(bool(b) for b in self.data[start:cursor])))
        kinds = {}
        for r in self.records:
            totals = kinds.setdefault(r['kind'], dict(blocks=0, records=0, bytes=0))
            totals['blocks'] += 1
            totals['records'] += r['count']
            totals['bytes'] += r['size']
        return dict(file=self.path.name, size=len(self.data), sha256=hashlib.sha256(self.data).hexdigest(),
                    extra_blocks=kinds, gaps=gaps, records=self.records)


def inspect(path, output, nfs2=False):
    output.mkdir(parents=True, exist_ok=True)
    trk = Audit(path, output, nfs2)
    if trk.data[:4] != b'TRAC':
        raise ValueError('Expected a PS1 TRAC file')
    supers, blocks = trk.unpack('II', 24)
    offsets = trk.unpack(f'{supers}I', 32)
    centres = [trk.unpack('3i', 32 + 4*supers + 12*i) for i in range(blocks)]
    trk.mark(0, 32 + 4*supers + 12*blocks)
    geometry, colours = [], Counter()
    obj = {lod: [] for lod in ('low', 'medium', 'high')}
    vertex_base = 1
    block_to_super = [None] * blocks
    for super_index, super_offset in enumerate(offsets):
        _, count, _ = trk.unpack('III', super_offset)
        trk.mark(super_offset, 12 + 4*count)
        for relative in trk.unpack(f'{count}I', super_offset + 12):
            base = super_offset + relative
            size, duplicate, extras, _, serial = trk.unpack('IIHHI', base)
            if size != duplicate or serial >= blocks:
                raise ValueError('Invalid track block')
            block_to_super[serial] = super_index
            table, = trk.unpack('I', base + 64)
            stick, low_vertices, medium_vertices, high_vertices = trk.unpack('4H', base + 68)
            counts = trk.unpack('6H', base + 76)
            low, medium, high = (sum(counts[i:i+2]) for i in (0,2,4))
            vertices = stick + high_vertices
            trk.mark(base, 88 + vertices*trk.vertex_bytes + (low+medium+high)*trk.polygon_bytes)
            trk.mark(base + 64 + table, extras*4)
            for extra in trk.unpack(f'{extras}I', base + 64 + table):
                trk.extra(base + extra, serial)
            vertex_lines = []
            for i in range(vertices):
                vertex_offset = base + 88 + i*trk.vertex_bytes
                x, y, z = trk.unpack('3h', vertex_offset)
                if not nfs2:
                    fourth, = trk.unpack('H', vertex_offset+6)
                    colours[f'{fourth:04x}'] += 1
                centre = centres[(serial + 1) % blocks] if i < stick else centres[serial]
                world = [(centre[j] + value*256)*scale for j, (value, scale) in enumerate(zip((x,y,z),(-1/65536,1/65536,1/65536)))]
                vertex_lines.append('v ' + ' '.join(f'{v:.6f}' for v in world))
            poly_base = base + 88 + vertices*trk.vertex_bytes
            invalid = 0
            for lod, start, count in (('low',0,low),('medium',low,medium),('high',low+medium,high)):
                obj[lod].append(f'g block_{serial}')
                obj[lod].extend(vertex_lines)
                for p in range(start, start + count):
                    polygon_offset = poly_base + p*trk.polygon_bytes
                    indices = list(trk.unpack('4B', polygon_offset + (4 if nfs2 else 2)))
                    if any(i >= vertices for i in indices):
                        invalid += 1
                        continue
                    if indices[2] == indices[3]:
                        indices.pop()
                    obj[lod].append('f ' + ' '.join(str(vertex_base+i) for i in indices))
            geometry.append(dict(block=serial, offset=base, size=size, vertices=vertices,
                                 polygon_groups=counts, low_polygons=low, medium_polygons=medium,
                                 high_polygons=high, invalid_polygons=invalid))
            vertex_base += vertices
    for lod, lines in obj.items():
        (output / f'{path.stem}-{lod}.obj').write_text('\n'.join(lines) + '\n')
    lookup_offset = 32 + 4*supers + 12*blocks
    has_lookup = list(trk.unpack(f'{blocks}H', lookup_offset)) == block_to_super
    if has_lookup:
        trk.mark(lookup_offset, 2*blocks)
    report = trk.report()
    report['block_to_super_table'] = dict(offset=lookup_offset, matches=has_lookup)
    report['geometry'] = geometry
    report['vertex_fourth_component'] = dict(colours.most_common())
    col_path = path.with_name(path.stem.replace('zzztr', 'ztr') + '.col')
    if col_path.exists():
        col = Audit(col_path, output, nfs2)
        if col.data[:4] != b'COLL':
            raise ValueError('Expected COLL companion')
        count, = col.unpack('I', 12)
        col.mark(0, 16 + 4*count)
        for offset in col.unpack(f'{count}I', 16):
            col.extra(16 + offset, 'COL')
        report['catalogue'] = col.report()
    (output / 'inventory.json').write_text(json.dumps(report, indent=2))
    print(json.dumps(dict(file=path.name, blocks=blocks,
                          polygons={lod:sum(b[f'{lod}_polygons'] for b in geometry) for lod in obj},
                          invalid_polygons=sum(b['invalid_polygons'] for b in geometry),
                          extra_blocks=report['extra_blocks'], gaps=report['gaps']), indent=2))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('track', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--game', choices=('nfs2','nfs3'), default='nfs3')
    args = parser.parse_args()
    inspect(args.track, args.output, args.game=='nfs2')
