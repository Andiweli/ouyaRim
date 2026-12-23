#!/usr/bin/env python3
"""Every texture a converted model names is in one of the converted texture files.

  python3 scripts/check_textures.py DATA_FOLDER [-v]

Reads the materials of every mesh in the folder's .osk files (shared/include/osk/mesh.h, OskMaterial) and lists the texture
keys no .osk file has: such a model is drawn white or without its glow. The names come from the converter's own lists."""
import glob, mmap, os, struct, sys

HDR, TOC = struct.Struct("<IHHIIQQQI"), struct.Struct("<QQIIHHI")
MESH_MAGIC, MAT_SIZE = b"OSKM", 112


def fnv(path):
    h = 0xCBF29CE484222325
    for c in path.encode("latin1", "replace"):
        h = ((h ^ c) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h & 0x7FFFFFFFFFFFFFFF


def main():
    root, verbose = sys.argv[1], "-v" in sys.argv
    have, used, meshes = set(), {}, 0
    for path in sorted(glob.glob(os.path.join(glob.escape(root), "*.osk"))):
        with open(path, "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as b:
            magic, _, _, n, _, toc, names, _, _ = HDR.unpack_from(b, 0)
            if magic != 0x504B534F:
                continue
            for i in range(n):
                key, off, size, _, _, _, noff = TOC.unpack_from(b, toc + i * TOC.size)
                have.add(key)
                if size < 112 or b[off:off + 4] != MESH_MAGIC:
                    continue
                meshes += 1
                mats, at = struct.unpack_from("<H", b, off + 18)[0], struct.unpack_from("<I", b, off + 92)[0]
                name = b[names + noff:b.find(b"\0", names + noff)].decode("latin1") if names and noff != 0xFFFFFFFF else hex(key)
                for m in range(mats):
                    for slot, k in enumerate(struct.unpack_from("<5Q", b, off + at + m * MAT_SIZE)):
                        if k >> 32:  # smaller: a water's record id
                            used.setdefault(k, set()).add((os.path.basename(path), name, slot))
    known = {}
    for path in glob.glob(os.path.join(glob.escape(root), "*textures*.txt")):
        with open(path, encoding="latin1") as f:
            for line in f:
                known[fnv(line.strip())] = line.strip()
    gone = sorted((k for k in used if k not in have), key=lambda k: -len(used[k]))
    print(f"{meshes} models use {len(used)} textures, {len(gone)} of them are missing")
    for k in gone:
        who = sorted(used[k])
        print(f"  {known.get(k, hex(k))}  slots {sorted({w[2] for w in who})}  {len(who)} uses:",
              "; ".join(f"{w[1]} ({w[0]})" for w in (who if verbose else who[:3])))
    return 1 if gone else 0


if __name__ == "__main__":
    sys.exit(main())
