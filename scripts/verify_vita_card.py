#!/usr/bin/env python3
"""Compare the paks on a Vita mounted over USB with their sources, byte for byte. Reads only, on both sides.

    scripts/verify_vita_card.py /Volumes/<vita>/data/opensk_full ~/OpenSK-Vita-data-full5 [NAME.osk ...]

The card side is read past the computer's file cache (macOS F_NOCACHE, elsewhere the cached pages dropped first): right
after a copy a plain `cmp` would be answered from memory and say nothing about the card. Prints every file that differs, is missing or cannot be read (with the first bad offset).
Exit status: 0 all good, 1 otherwise. Needed because 2026-12-10 a pak copied over USB had the right size and an index the
Vita could not read ("TOC read failed").
"""
import fcntl
import os
import sys
import time

F_NOCACHE = getattr(fcntl, "F_NOCACHE", 48) if sys.platform == "darwin" else None
CHUNK = 4 << 20


def uncached(fd):
    """Ask for this file to be read from the device, not from memory. F_NOCACHE is a Mac command: on Linux the cached
    pages are dropped instead, which empties them once they are clean, and _copy writes each file with fsync."""
    try:
        if F_NOCACHE is not None:
            fcntl.fcntl(fd, F_NOCACHE, 1)
        elif hasattr(os, "posix_fadvise"):
            os.posix_fadvise(fd, 0, 0, os.POSIX_FADV_DONTNEED)
    except OSError:
        pass


def pread_exact(fd, n, off):
    """The n bytes at off, or what is left of the file. A read of a card can come back short without the file ending, and
    comparing a short read against a full one reports a difference that is not there."""
    out = b""
    while len(out) < n:
        part = os.pread(fd, n - len(out), off + len(out))
        if not part:
            break
        out += part
    return out


def compare(card, src):
    """'' when equal, else what is wrong."""
    try:
        a = os.open(card, os.O_RDONLY)
    except OSError as e:
        return f"cannot open: {e.strerror}"
    b = os.open(src, os.O_RDONLY)
    try:
        uncached(a)
        uncached(b)
        size, want = os.fstat(a).st_size, os.fstat(b).st_size
        if size != want:
            return f"size {size}, should be {want}"
        off = 0
        while off < size:
            try:
                x = pread_exact(a, CHUNK, off)
            except OSError as e:
                return f"READ ERROR near byte {off}: {e.strerror}"
            y = pread_exact(b, CHUNK, off)
            if x != y:
                n = next((i for i in range(min(len(x), len(y))) if x[i] != y[i]), min(len(x), len(y)))
                return f"differs at byte {off + n}"
            off += len(x)
        return ""
    finally:
        os.close(a)
        os.close(b)


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    card, src = sys.argv[1], os.path.expanduser(sys.argv[2])
    names = sys.argv[3:] or sorted(n for n in os.listdir(card) if n.endswith(".osk"))
    bad = skipped = 0
    for n in names:
        s = os.path.join(src, n)
        if not os.path.exists(s):
            print(f"skip  {n}: not in {src}", flush=True)
            skipped += 1
            continue
        t = time.time()
        why = compare(os.path.join(card, n), s)
        mb = os.path.getsize(s) / 1e6
        print(f"{'BAD ' if why else 'ok  '}  {n}  {mb:.1f} MB  {time.time() - t:.1f} s  {why}", flush=True)
        bad += bool(why)
    print(f"{len(names) - bad - skipped} good, {bad} bad, {skipped} skipped")
    sys.exit(1 if bad else 0)


main()
