"""Extract an InstallShield 6 cabinet set (data1.hdr + dataN.cab) without running Setup.

Used to rebuild Installed_Game from the user's own Red Faction PC disc. Layout
follows the public description of the format used by the open-source unshield
project (header 'ISc(', file descriptors of 0x57 bytes, raw-deflate chunks with
a 16-bit length prefix). Written from that description; no unshield code copied.

usage: python tools/extract_is6_cab.py <folder with data1.hdr> <output folder>
"""
import hashlib
import struct
import sys
import zlib
from pathlib import Path

FILE_SPLIT, FILE_OBFUSCATED, FILE_COMPRESSED, FILE_INVALID = 1, 2, 4, 8


def u32(b, o):
    return struct.unpack_from('<I', b, o)[0]


def cstr(b, o):
    return b[o:b.index(b'\0', o)].decode('cp1252')


class Volume:
    def __init__(self, name, data):
        self.data = data
        d = self.data
        if d[:4] != b'ISc(':
            raise ValueError('%s is not an InstallShield cabinet' % name)
        v = struct.unpack_from('<15I', d, 20)
        (self.data_offset, _, self.first_index, self.last_index,
         fo_lo, fo_hi, _fe_lo, _fe_hi, fc_lo, fc_hi,
         lo_lo, lo_hi, _le_lo, _le_hi, lc_lo) = v
        lc_hi = u32(d, 20 + 15 * 4)
        self.first_offset = fo_lo | fo_hi << 32
        self.first_compressed = fc_lo | fc_hi << 32
        self.last_offset = lo_lo | lo_hi << 32
        self.last_compressed = lc_lo | lc_hi << 32


def main():
    src = Path(sys.argv[1])
    extract(lambda name: (src / name).read_bytes(), sys.argv[2])


def extract(read, out, wanted=None, progress=None):
    """Extract every file (or the lower-case names in wanted, straight into
    out). read(name) returns the bytes (or a memoryview) of data1.hdr or a
    dataN.cab. progress, if given, is called with the bytes written so far.
    Returns the names written."""
    out = Path(out)
    names = []
    hdr = bytes(read('data1.hdr'))
    if hdr[:4] != b'ISc(':
        raise SystemExit('data1.hdr has no InstallShield signature')
    desc = u32(hdr, 12)
    table = desc + u32(hdr, desc + 0x0c)
    dir_count = u32(hdr, desc + 0x1c)
    file_count = u32(hdr, desc + 0x28)
    table2 = u32(hdr, desc + 0x2c)
    dirs = [cstr(hdr, table + u32(hdr, table + i * 4)) for i in range(dir_count)]

    volumes = {}

    def volume(n):
        if n not in volumes:
            name = 'data%d.cab' % n
            volumes[n] = Volume(name, read(name))
        return volumes[n]

    written = total = 0
    for index in range(file_count):
        o = table + table2 + index * 0x57
        flags = struct.unpack_from('<H', hdr, o)[0]
        expanded, compressed, offset = struct.unpack_from('<QQQ', hdr, o + 2)
        md5 = hdr[o + 0x1a:o + 0x2a]
        name = cstr(hdr, table + u32(hdr, o + 0x3a))
        dir_index = struct.unpack_from('<H', hdr, o + 0x3e)[0]
        vol = struct.unpack_from('<H', hdr, o + 0x55)[0]
        if flags & FILE_INVALID or not name:
            continue
        if wanted is not None and name.lower() not in wanted:
            continue
        # Setup-support entries (setup.inx) live loose on the disc: no stored data.
        if not flags & FILE_COMPRESSED and offset == 0:
            continue
        if flags & FILE_OBFUSCATED:
            raise SystemExit('obfuscated entry %s is not supported' % name)
        # Gather the stored bytes, following a split across volume files.
        v = volume(vol)
        remaining = compressed if flags & FILE_COMPRESSED else expanded
        chunks = []
        pos = offset
        while remaining:
            if index == v.last_index and v.last_compressed and pos == v.last_offset and v.last_compressed < remaining:
                take = v.last_compressed
            else:
                take = remaining
            chunks.append(v.data[pos:pos + take])
            remaining -= take
            if remaining:
                vol += 1
                v = volume(vol)
                pos = v.first_offset
        stored = chunks[0] if len(chunks) == 1 else b''.join(chunks)
        if flags & FILE_COMPRESSED:
            data, p = bytearray(), 0
            while p < len(stored) and len(data) < expanded:
                n = struct.unpack_from('<H', stored, p)[0]
                p += 2
                data += zlib.decompressobj(-15).decompress(stored[p:p + n])
                p += n
            data = bytes(data)
        else:
            data = stored
        if len(data) != expanded:
            raise SystemExit('%s: expanded %d bytes, expected %d' % (name, len(data), expanded))
        if any(md5) and hashlib.md5(data).digest() != md5:
            raise SystemExit('%s: MD5 mismatch' % name)
        folder = dirs[dir_index].replace('\\', '/').strip('/') if dir_index < len(dirs) else ''
        target = out / folder / name if wanted is None else out / name.lower()
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
        written += 1
        total += expanded
        if progress:
            progress(total)
        names.append(name.lower())
        print('%10d  %s' % (expanded, (Path(folder) / name).as_posix()))
    print('%d files' % written)
    return names


if __name__ == '__main__':
    main()
