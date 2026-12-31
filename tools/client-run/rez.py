#!/usr/bin/env python3
"""Read a LithTech .rez archive and pull text files out of it.

The client keeps its ui layout in SA_SCRIPTS\\Layout.txt, which is not a file
on disk: it lives inside one of the game's .rez archives. This reads those.

    python rez.py list  <archive.rez>
    python rez.py get   <archive.rez> <name-inside-archive> [outfile]
    python rez.py find  <dir-or-archive> <name-substring> [outfile]

`find` is the one to use when you do not know which archive holds the file: it
scans every .rez under the directory and prints the entry it matched.

The directory of a LithTech rez is a run of entries:
    uint8  nameLen   (bit 0x80 set means the entry is compressed)
    char   name[nameLen & 0x7f]
    uint32 size
    uint32 offset
    uint32 time
Header is 'REZ1' (or 'LithTech'), uint32 version, char desc[128],
uint32 numEntries. Some builds differ in small ways, so when the header walk
fails this falls back to scanning the raw bytes for the name, which works
because the names are stored as plain text in the directory.
"""
import os
import struct
import sys
import zlib


def walk_header(data):
    """Yield (name, size, offset, compressed) from the archive header."""
    magic = data[:4]
    if magic not in (b'REZ1', b'LITH', b'Lith'):
        return
    # REZ1: id, version, desc[128], numEntries
    p = 4 + 4 + 128
    if magic == b'REZ1':
        num = struct.unpack_from('<I', data, p)[0]
        p += 4
    else:
        # 'LithTech' build: id[8], version, numEntries
        num = struct.unpack_from('<I', data, 8 + 4)[0]
        p = 8 + 4 + 4
    if not (0 < num < 200000):
        return
    for _ in range(num):
        if p >= len(data):
            return
        nlen = data[p]
        p += 1
        comp = bool(nlen & 0x80)
        n = nlen & 0x7F
        name = data[p:p + n].decode('latin-1')
        p += n
        if p + 12 > len(data):
            return
        size, off, _t = struct.unpack_from('<III', data, p)
        p += 12
        yield name, size, off, comp


def scan_for(data, needle):
    """Fallback: find the name in the raw bytes and read size/offset after it.

    The name in the directory is followed by size and offset, so a match that
    is followed by a plausible (size, offset) pair pointing inside the file is
    the entry we want.
    """
    start = 0
    out = []
    low = needle.lower().encode('latin-1')
    while True:
        i = data.lower().find(low, start)
        if i < 0:
            return out
        start = i + 1
        for back in (0,):
            j = i + len(needle) + back
            if j + 8 > len(data):
                continue
            size, off = struct.unpack_from('<II', data, j)
            if size and off and off + size <= len(data) and size < 200 * 1024 * 1024:
                out.append((data[max(0, i - 4):i].split(b'\0')[-1].decode('latin-1', 'replace') + needle,
                            size, off, False))


def entries(path):
    data = open(path, 'rb').read()
    got = list(walk_header(data))
    if not got:
        got = scan_for(data, 'SA_SCRIPTS\\Layout.txt') or scan_for(data, 'Layout.txt')
    return data, got


def payload(data, size, off, comp):
    blob = data[off:off + size]
    if comp:
        try:
            return zlib.decompress(blob)
        except Exception:
            try:
                return zlib.decompress(blob, -15)
            except Exception:
                return blob
    return blob


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    cmd = argv[1]
    src = argv[2]
    if cmd == 'list':
        files = [src] if os.path.isfile(src) else [
            os.path.join(r, f) for r, _d, fs in os.walk(src) for f in fs if f.lower().endswith('.rez')]
        for f in files:
            try:
                data, got = entries(f)
            except Exception as e:
                print('%s: %s' % (f, e))
                continue
            print('== %s (%d bytes, %d entries)' % (f, len(data), len(got)))
            for name, size, off, comp in got:
                print('   %-60s %8d %s' % (name, size, 'compressed' if comp else ''))
        return 0

    needle = argv[3] if len(argv) > 3 else 'Layout.txt'
    out = argv[4] if len(argv) > 4 else None
    files = [src] if os.path.isfile(src) else [
        os.path.join(r, f) for r, _d, fs in os.walk(src) for f in fs if f.lower().endswith('.rez')]
    hits = 0
    for f in files:
        try:
            data, got = entries(f)
        except Exception as e:
            print('%s: %s' % (f, e))
            continue
        for name, size, off, comp in got:
            if needle.lower() not in name.lower():
                continue
            blob = payload(data, size, off, comp)
            hits += 1
            print('== %s :: %s (%d bytes)' % (f, name, len(blob)))
            if cmd == 'get' or out:
                dst = out or os.path.basename(name.replace('\\', '/'))
                open(dst, 'wb').write(blob)
                print('   written to %s' % dst)
            else:
                sys.stdout.write(blob.decode('latin-1', 'replace'))
                print()
    if not hits:
        print('no entry matching %r in %d archive(s)' % (needle, len(files)))
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
