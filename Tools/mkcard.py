#!/usr/bin/env python3
"""Builds a FAT16 (or, with --fat32, FAT32) PC-card image (default 2 GB, the size of the SD adapter in the unit) from a folder, with long file
names, so that the unit's own FAT driver can read it in the emulator. usage: mkcard.py FOLDER IMAGE [--size-mb N] [--spc N] [--label L]
The folder's whole content is copied; an existing image is replaced. FAT16 with 32 KB clusters tops out at about 2 GB."""
import os, struct, subprocess, sys, time

SECTOR = 512


def short_name(name, used):
    base, dot, ext = name.upper().rpartition(".")
    if not dot:
        base, ext = name.upper(), ""
    clean = lambda s: "".join(c if (c.isalnum() or c in "_$~!#%&-{}()@'`^") else "_" for c in s.replace(" ", ""))
    b, e = clean(base)[:8], clean(ext)[:3]
    if len(base) <= 8 and len(ext) <= 3 and base == clean(base) and name == name.upper() and " " not in name:
        alias = (b, e)
        if alias not in used:
            used.add(alias)
            return alias, False
    n = 1
    while True:
        tail = "~%d" % n
        alias = (clean(base)[:8 - len(tail)] + tail, e)
        if alias not in used:
            used.add(alias)
            return alias, True
        n += 1


def lfn_checksum(raw):
    s = 0
    for c in raw:
        s = ((s >> 1) | ((s & 1) << 7)) + c & 0xFF
    return s


def dos_time(t):
    tm = time.localtime(t)
    return ((tm.tm_hour << 11) | (tm.tm_min << 5) | (tm.tm_sec // 2)) & 0xFFFF, (((max(tm.tm_year, 1980) - 1980) << 9) | (tm.tm_mon << 5) | tm.tm_mday) & 0xFFFF


class Image:
    def __init__(self, path):
        self.f = open(path, "r+b")
        bs = self.f.read(SECTOR)
        (self.bps, self.spc, self.reserved, self.nfats, self.root_entries, _, _, self.fat_sectors) = struct.unpack_from("<HBHBHHBH", bs, 11)
        self.total = struct.unpack_from("<I", bs, 32)[0] or struct.unpack_from("<H", bs, 19)[0]
        assert self.bps == SECTOR
        self.fat32 = self.root_entries == 0
        if self.fat32:
            self.fat_sectors = struct.unpack_from("<I", bs, 36)[0]
            self.root_cluster = struct.unpack_from("<I", bs, 44)[0]
        self.eoc = 0x0FFFFFFF if self.fat32 else 0xFFFF
        self.fat_start = self.reserved
        self.root_start = self.fat_start + self.nfats * self.fat_sectors
        self.data_start = self.root_start + (self.root_entries * 32 + SECTOR - 1) // SECTOR
        self.clusters = (self.total - self.data_start) // self.spc
        self.cluster_bytes = self.spc * SECTOR
        self.fat = [0] * (self.clusters + 2)
        self.fat[0], self.fat[1] = (0x0FFFFFF8, 0x0FFFFFFF) if self.fat32 else (0xFFF8, 0xFFFF)
        self.next = 2
        self.root = None

    def alloc(self, nbytes):
        n = max(1, (nbytes + self.cluster_bytes - 1) // self.cluster_bytes)
        if self.next + n > self.clusters + 2:
            raise SystemExit("image full")
        first = self.next
        for i in range(n):
            self.fat[first + i] = first + i + 1 if i + 1 < n else self.eoc
        self.next += n
        return first, n

    def write_chain(self, first, data):
        self.f.seek((self.data_start + (first - 2) * self.spc) * SECTOR)
        self.f.write(data)

    def entries(self, folder):
        used, out = set(), []
        # the user's launcher keeps its choice in launcher.cfg and reads it by sector: it must be the first file of the
        # card, in cluster 2 (the first data sector); the loader looks for VPI-NN in the first entries of the root
        for name in sorted(os.listdir(folder), key=lambda n: (0 if folder == self.root and n.lower() == "launcher.cfg" else 1 if folder == self.root and n.startswith("VPI-") else 2, n.lower())):
            full = os.path.join(folder, name)
            st = os.stat(full)
            isdir = os.path.isdir(full)
            (b, e), needs_lfn = short_name(name, used)
            raw = b.ljust(8).encode("ascii") + e.ljust(3).encode("ascii")
            ent = bytearray()
            if needs_lfn:
                chars = name.encode("utf-16-le")
                units = [chars[i:i + 2] for i in range(0, len(chars), 2)] + [b"\x00\x00"]
                units += [b"\xff\xff"] * (-len(units) % 13)
                parts = [units[i:i + 13] for i in range(0, len(units), 13)]
                cs = lfn_checksum(raw)
                for idx in range(len(parts), 0, -1):
                    u = parts[idx - 1]
                    seq = idx | (0x40 if idx == len(parts) else 0)
                    ent += struct.pack("<B", seq) + b"".join(u[0:5]) + b"\x0f\x00" + struct.pack("<B", cs) + b"".join(u[5:11]) + b"\x00\x00" + b"".join(u[11:13])
            t, d = dos_time(st.st_mtime)
            if isdir:
                first, _ = self.alloc(0)         # filled in by the caller
                self.fat[first] = self.eoc
                size = 0
            else:
                size = st.st_size
                first, n = self.alloc(size) if size else (0, 0)
                if size:
                    with open(full, "rb") as src:
                        for c in range(n):
                            chunk = src.read(self.cluster_bytes)
                            self.write_chain(first + c, chunk)
            ent += raw + struct.pack("<BBBHHHHHHHI", 0x10 if isdir else 0x20, 0, 0, t, d, d, first >> 16, t, d, first & 0xFFFF, size)
            out.append((bytes(ent), full if isdir else None, first))
        return out

    def build_dir(self, folder, parent_cluster):
        """returns the bytes of the directory (and fills in subfolders)"""
        data = bytearray()
        for ent, sub, first in self.entries(folder):
            data += ent
            if sub:
                body = self.build_dir(sub, first)
                dots = bytearray()
                t, d = dos_time(os.stat(sub).st_mtime)
                dots += b".          " + struct.pack("<BBBHHHHHHHI", 0x10, 0, 0, t, d, d, first >> 16, t, d, first & 0xFFFF, 0)
                dots += b"..         " + struct.pack("<BBBHHHHHHHI", 0x10, 0, 0, t, d, d, parent_cluster >> 16, t, d, parent_cluster & 0xFFFF, 0)
                body = bytes(dots) + body
                need = max(1, (len(body) + self.cluster_bytes - 1) // self.cluster_bytes)
                for i in range(need - 1):               # more clusters than the one allocated
                    extra, _ = self.alloc(0)
                    self.fat[first + i] = extra if i == 0 else self.fat[first + i]
                    break
                if need > 1:
                    # contiguous allocation: re-chain from `first`
                    last = first
                    for i in range(1, need):
                        nxt, _ = self.alloc(0)
                        self.fat[last] = nxt
                        self.fat[nxt] = self.eoc
                        last = nxt
                chain, c = [], first
                while True:
                    chain.append(c)
                    if self.fat[c] >= (0x0FFFFFF8 if self.fat32 else 0xFFF8):
                        break
                    c = self.fat[c]
                for i, c in enumerate(chain):
                    self.write_chain(c, body[i * self.cluster_bytes:(i + 1) * self.cluster_bytes].ljust(self.cluster_bytes, b"\0"))
        return bytes(data)

    def finish(self, root):
        if self.fat32:                              # the root folder is a cluster chain starting at the root cluster
            need = max(1, (len(root) + self.cluster_bytes - 1) // self.cluster_bytes)
            chain = [self.root_cluster]
            self.fat[self.root_cluster] = self.eoc
            for _ in range(need - 1):
                c, _n = self.alloc(0)
                self.fat[chain[-1]] = c
                chain.append(c)
            for i, c in enumerate(chain):
                self.write_chain(c, root[i * self.cluster_bytes:(i + 1) * self.cluster_bytes].ljust(self.cluster_bytes, b"\0"))
        else:
            if len(root) > self.root_entries * 32:
                raise SystemExit("too many files in the root folder")
            self.f.seek(self.root_start * SECTOR)
            self.f.write(root.ljust(self.root_entries * 32, b"\0"))
        fat = struct.pack(("<%dI" if self.fat32 else "<%dH") % len(self.fat), *self.fat).ljust(self.fat_sectors * SECTOR, b"\0")
        for i in range(self.nfats):
            self.f.seek((self.fat_start + i * self.fat_sectors) * SECTOR)
            self.f.write(fat)
        self.f.close()


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    folder, path = argv[1], argv[2]
    size_mb = int(argv[argv.index("--size-mb") + 1]) if "--size-mb" in argv else 1907      # 2,000,000,000 bytes
    label = argv[argv.index("--label") + 1] if "--label" in argv else "VARIOS"
    # default clusters: 32 KB for FAT16; 4 KB for FAT32 (as mkfs.vfat picks for 2 GB), so that a FAT32 card has at least
    # 65525 clusters, as the FAT specification requires (fewer, and a driver that goes by the count reads it as FAT16)
    spc = argv[argv.index("--spc") + 1] if "--spc" in argv else "8" if "--fat32" in argv else "64"
    if os.path.exists(path):
        os.remove(path)
    subprocess.run(["mkfs.fat", "-C", "-F", "32" if "--fat32" in argv else "16", "-s", spc, "-n", label, path, str(size_mb * 1024)], check=True, capture_output=True)
    img = Image(path)
    if img.fat32:
        img.next = img.root_cluster + 1                # the root folder owns its cluster
    img.root = folder
    root = struct.pack("<11sBBBHHHHHHHI", label.upper().ljust(11).encode("ascii"), 0x08, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0) + img.build_dir(folder, 0)
    img.finish(root)
    print("%s: %d files, %.1f MB used of %.0f MB" % (path, sum(len(f) for _, _, f in os.walk(folder)),
          img.next * img.cluster_bytes / 1e6, size_mb * 1.048576))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
