#!/usr/bin/env python3
"""gxpstat: print cost statistics from compiled GXP headers (psp2cgc output).

psp2cgc has no -showinfo flag, so the numbers come from the SceGxmProgram header the compiler writes:
  0x30 u16 primary attribute regs (PA)      0x32 u16 secondary attribute regs (SA)
  0x34 u32 temp regs (selective-rate phase) 0x38 u16 temp regs (normal rate) 0x3A u16 phase count
  0x3C u32 primary program instructions     0x44 u32 secondary program instructions
  0x18 u32 buffer flags, 0x1C/0x20 u32 tex-unit flags (4 bits/unit: 1 = non-dependent, 2 = dependent)
  0x24 u32 parameter count, 0x28 i32 parameter table offset (relative to 0x28)
Offsets 0x30/0x32/0x3C are the ones the user's earlier projects already read on device
(~/vita-pbr-demo src/renderer.c g[13]/g[15], ~/Skyrim-Vita tools/gxpbuild); the rest follow the
public Vita3K reverse-engineering of SceGxmProgram. Usage: gxpstat.py [--md] file.gxp...
"""
import struct, sys, os

CAT = {0: 'attr', 1: 'uniform', 2: 'sampler', 3: 'aux', 4: 'ubuf'}

def stat(path):
    d = open(path, 'rb').read()
    if d[:4] != b'GXP\0':
        raise ValueError('%s: not a GXP' % path)
    u16 = lambda o: struct.unpack_from('<H', d, o)[0]
    u32 = lambda o: struct.unpack_from('<I', d, o)[0]
    i32 = lambda o: struct.unpack_from('<i', d, o)[0]
    r = dict(file=os.path.basename(path), bytes=u32(0x08), pa=u16(0x30), sa=u16(0x32),
             temps=max(u32(0x34), u16(0x38)), phases=u16(0x3A), instr=u32(0x3C), sec_instr=u32(0x44))
    tf = u32(0x1C) | (u32(0x20) << 32)
    nondep = dep = 0
    for unit in range(16):
        f = (tf >> (unit * 4)) & 0xF
        if f & 1: nondep += 1
        if f & 2: dep += 1
    r['tex_nondep'], r['tex_dep'] = nondep, dep
    n, base = u32(0x24), 0x28 + i32(0x28)
    params = []
    for k in range(n):
        o = base + 16 * k
        name_off = i32(o)
        bits = u16(o + 4)
        cat, comps, cont = bits & 0xF, (bits >> 8) & 0xF, (bits >> 12) & 0xF
        arr = u32(o + 8)
        e = d.index(b'\0', o + name_off)
        params.append((CAT.get(cat, str(cat)), d[o + name_off:e].decode(), comps, arr, cont))
    r['params'] = params
    return r

def main():
    args = sys.argv[1:]
    md = '--md' in args
    files = [a for a in args if a != '--md']
    rows = [stat(f) for f in files]
    if md:
        print('| program | USSE instr (primary) | secondary instr | temps | PA | SA | tex non-dep | tex dep | uniforms (default buffer) |')
        print('|---|---|---|---|---|---|---|---|---|')
        for r in rows:
            uni = ', '.join('%s[%d]' % (p[1], p[3]) if p[3] > 1 else p[1] for p in r['params'] if p[0] == 'uniform' and p[4] == 14)
            print('| %s | %d | %d | %d | %d | %d | %d | %d | %s |' % (r['file'], r['instr'], r['sec_instr'], r['temps'], r['pa'], r['sa'], r['tex_nondep'], r['tex_dep'], uni or '-'))
    else:
        for r in rows:
            print('%-28s instr %3d  sec %3d  temps %2d  PA %2d  SA %3d  tex nondep %d dep %d' % (r['file'], r['instr'], r['sec_instr'], r['temps'], r['pa'], r['sa'], r['tex_nondep'], r['tex_dep']))
            for p in r['params']:
                print('    %-8s %-20s comps %d array %d container %d' % p)

if __name__ == '__main__':
    main()
