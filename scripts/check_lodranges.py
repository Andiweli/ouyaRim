#!/usr/bin/env python3
"""HOST: audit encoded centroid ownership and exact triangle preservation in a LOD overlay (no assets written)."""
import argparse
import collections
import json
import mmap
import struct
from pathlib import Path


def entries(mm):
    count, = struct.unpack_from('<I', mm, 8)
    toc, = struct.unpack_from('<Q', mm, 16)
    return {e[0]: e for e in (struct.unpack_from('<QQIIHHI', mm, toc + i * 32) for i in range(count))}


def audit(path, against=None):
    totals = collections.Counter()
    with path.open('rb') as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as mm:
        oldf = against.open('rb') if against else None
        old = mmap.mmap(oldf.fileno(), 0, access=mmap.ACCESS_READ) if oldf else None
        oldentries = entries(old) if old else {}
        try:
            for key, off, size, _, kind, flags, nameoff in entries(mm).values():
                assert not flags and kind == 1
                payload = mm[off:off + size]
                meshflags, = struct.unpack_from('<H', payload, 22)
                if not meshflags & 8:
                    continue
                names, = struct.unpack_from('<Q', mm, 24)
                start = names + nameoff
                name = mm[start:mm.find(b'\0', start)].decode()
                # Filename is authoritative; BTO positions are world-space, including negative block origins.
                _, level, bx, by, ext = Path(name).name.rsplit('.', 4)
                assert int(level) == 4 and ext == 'bto'
                bx, by = int(bx), int(by)
                nsub, _, stride = struct.unpack_from('<HHH', payload, 16)
                scale = struct.unpack_from('<3f', payload, 64)
                bias = struct.unpack_from('<3f', payload, 76)
                suboff, _, voff, ioff, toff = struct.unpack_from('<5I', payload, 88)
                magic, nlod, ns = struct.unpack_from('<IHH', payload, toff)
                assert magic == int.from_bytes(b'OSKD', 'little') and ns == nsub and nlod <= 2
                coff, = struct.unpack_from('<I', payload, toff + 16)
                assert not coff % 16 and coff + (1 + nlod) * ns * 68 <= size
                base = old[oldentries[key][1]:oldentries[key][1] + oldentries[key][2]] if old else None
                if base:
                    assert payload[voff:ioff] == base[voff:ioff], name + ': vertex data changed'
                for l in range(nlod + 1):
                    for s in range(ns):
                        vf, vc, first, count = struct.unpack_from('<4I', payload, suboff + s * 36)
                        if l:
                            first, count = struct.unpack_from('<II', payload, toff + 24 + ((l-1) * ns + s) * 8)
                        a = struct.unpack_from('<17I', payload, coff + (l * ns + s) * 68)
                        assert a[0] == first and a[16] == first + count
                        assert all(x <= y and x % 3 == 0 and y % 3 == 0 for x, y in zip(a, a[1:]))
                        xyz = []
                        # Force float32 multiply then addition as in the runtime's dequantization.
                        f32 = lambda x: struct.unpack('<f', struct.pack('<f', x))[0]
                        for v in range(vc):
                            q = struct.unpack_from('<3h', payload, voff + (vf + v) * stride)
                            xyz.append(tuple(f32(f32(q[k] * scale[k]) + bias[k]) for k in range(3)))
                        for c in range(16):
                            for t in range(a[c], a[c + 1], 3):
                                tri = struct.unpack_from('<3H', payload, ioff + 2 * t)
                                assert max(tri) < vc
                                pts = [xyz[i] for i in tri]
                                cell = lambda xy: tuple(max(0, min(3, int(x // 4096) - b)) for x, b in zip(xy, (bx, by)))
                                center = cell(tuple(sum(p[k] for p in pts) / 3 for k in (0, 1)))
                                assert c == center[1] * 4 + center[0], (name, l, s, c, center)
                                totals['straddling_triangles'] += any(cell(p[:2]) != center for p in pts)
                                totals['triangles_checked'] += 1
                        if base:
                            oldtoff, = struct.unpack_from('<I', base, 104)
                            ofirst, ocount = struct.unpack_from('<II', base, suboff + s * 36 + 8) if not l else struct.unpack_from('<II', base, oldtoff + 24 + ((l-1) * ns + s) * 8)
                            before = collections.Counter(base[ioff + 2*t:ioff + 2*t + 6] for t in range(ofirst, ofirst + ocount, 3))
                            after = collections.Counter(payload[ioff + 2*t:ioff + 2*t + 6] for t in range(first, first + count, 3))
                            assert before == after, name + ': triangle permutation differs'
                        totals['submesh_levels'] += 1
                totals['table_bytes'] += (nlod + 1) * ns * 68
                totals['meshes'] += 1
        finally:
            if old:
                old.close()
                oldf.close()
    return dict(label='HOST', pak=str(path), against=str(against) if against else None, **totals)


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('pak', type=Path)
    ap.add_argument('--against', type=Path)
    args = ap.parse_args()
    print(json.dumps(audit(args.pak, args.against), indent=2))
