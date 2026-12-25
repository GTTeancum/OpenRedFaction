"""Write an Xbox disc image (XDVDFS) from a folder.

python tools/xdvdfs.py <folder> <image.iso>

Layout, from the published format: 2048-byte sectors; the volume descriptor
at sector 32 (magic, root directory sector and size, file time, magic again
at the end). A directory is a binary tree of entries ordered by upper-case
name: left and right child as 4-byte-word offsets, start sector, byte size,
attributes, name length, name. Entries are 4-byte aligned, never cross a
sector, and unused bytes are 0xff."""
from pathlib import Path
import struct
import sys

SECTOR = 2048
MAGIC = b'MICROSOFT*XBOX*MEDIA'
FIRST_FREE = 33


def _sectors(size):
    return (size + SECTOR - 1) // SECTOR


class _Dir:
    def __init__(self, path):
        self.entries = []       # (name bytes, _Dir or (Path, size))
        for p in sorted(path.iterdir(), key=lambda p: p.name.upper()):
            name = p.name.encode('latin1')
            if len(name) > 255:
                raise ValueError('name too long: %s' % p)
            self.entries.append((name, _Dir(p) if p.is_dir() else (p, p.stat().st_size)))
        # Entries are stored parent before children: the console starts at
        # offset 0 and does not follow a link back to an earlier entry (it
        # then finds no default.xbe and goes to the dashboard).
        order, spans = [], [(0, len(self.entries))]
        while spans:
            lo, hi = spans.pop()
            if lo < hi:
                mid = (lo + hi) // 2
                order.append(mid)
                spans += [(mid + 1, hi), (lo, mid)]
        self.where, at = [0] * len(self.entries), 0
        for i in order:
            n = (14 + len(self.entries[i][0]) + 3) & ~3
            if at // SECTOR != (at + n - 1) // SECTOR:
                at = _sectors(at) * SECTOR
            self.where[i] = at
            at += n
        if at > 0xffff * 4:
            raise ValueError('too many files in %s' % path)
        self.size = max(1, _sectors(at)) * SECTOR
        self.sector = 0

    def place(self, at):
        """Give this folder and everything in it sectors; returns the next free one."""
        self.sector = at
        at += self.size // SECTOR
        self.sectors = []
        for _, what in self.entries:
            if isinstance(what, _Dir):
                self.sectors.append(at)
                at = what.place(at)
            else:
                self.sectors.append(at if what[1] else 0)
                at += _sectors(what[1])
        return at

    def table(self):
        out = bytearray(b'\xff' * self.size)

        def tree(lo, hi):
            """Balanced tree over entries lo..hi-1; its root's word offset (0 = none)."""
            if lo >= hi:
                return 0
            mid = (lo + hi) // 2
            left, right = tree(lo, mid), tree(mid + 1, hi)
            name, what = self.entries[mid]
            folder = isinstance(what, _Dir)
            struct.pack_into('<HHIIBB', out, self.where[mid], left, right, self.sectors[mid],
                             what.size if folder else what[1], 0x10 if folder else 0x80, len(name))
            out[self.where[mid] + 14:self.where[mid] + 14 + len(name)] = name
            return self.where[mid] // 4

        tree(0, len(self.entries))
        return bytes(out)

    def write(self, f):
        f.seek(self.sector * SECTOR)
        f.write(self.table())
        for (name, what), sector in zip(self.entries, self.sectors):
            if isinstance(what, _Dir):
                what.write(f)
                continue
            path, size = what
            if not size:
                continue
            f.seek(sector * SECTOR)
            left = size
            with open(path, 'rb') as source:
                while left:
                    block = source.read(min(left, 1 << 20))
                    if not block:
                        raise ValueError('%s changed while it was read' % path)
                    f.write(block)
                    left -= len(block)


def write(folder, image):
    root = _Dir(Path(folder))
    end = root.place(FIRST_FREE)
    with open(image, 'wb') as f:
        f.seek(32 * SECTOR)
        f.write((MAGIC + struct.pack('<IIQ', root.sector, root.size, 0)).ljust(SECTOR - len(MAGIC), b'\0') + MAGIC)
        root.write(f)
        end = (end + 31) & ~31  # whole 64 KiB blocks
        f.truncate(end * SECTOR)
    return end * SECTOR


if __name__ == '__main__':
    print(write(sys.argv[1], sys.argv[2]))
