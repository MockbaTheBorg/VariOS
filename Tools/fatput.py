# put FILE into the FAT16 image IMG as an 8.3 NAME in the root (replaces one of that name). fatput.py IMG FILE NAME.EXT
import struct, sys
img, src, name = sys.argv[1], sys.argv[2], sys.argv[3].upper()
d = bytearray(open(img, "rb").read()); data = open(src, "rb").read()
bps, spc, res, nf, rootn, tot16, media, spf = struct.unpack_from("<HBHBHHBH", d, 11)
fat0 = res * bps; root = (res + nf * spf) * bps; first = root + rootn * 32; cl = bps * spc
nclus = (len(d) - first) // cl + 2
base, _, ext = name.partition("."); short = (base.ljust(8) + ext.ljust(3)).encode()
def fat(i): return struct.unpack_from("<H", d, fat0 + 2 * i)[0]
def setfat(i, v):
    for k in range(nf): struct.pack_into("<H", d, fat0 + k * spf * bps + 2 * i, v)
slot = None
for i in range(rootn):
    e = root + 32 * i
    if d[e:e + 11] == short:                                # free the old chain
        c = struct.unpack_from("<H", d, e + 26)[0]
        while 2 <= c < 0xFFF8: n = fat(c); setfat(c, 0); c = n
        slot = e; break
if slot is None:
    slot = next(root + 32 * i for i in range(rootn) if d[root + 32 * i] in (0, 0xE5))
need = max(1, -(-len(data) // cl)); chain = []
for c in range(2, nclus):
    if fat(c) == 0: chain.append(c)
    if len(chain) == need: break
assert len(chain) == need, "disk full"
for i, c in enumerate(chain):
    setfat(c, chain[i + 1] if i + 1 < need else 0xFFFF)
    part = data[i * cl:(i + 1) * cl]; o = first + (c - 2) * cl
    d[o:o + cl] = part.ljust(cl, b"\0")
d[slot:slot + 32] = short + bytes([0x20]) + bytes(14) + struct.pack("<HI", chain[0], len(data))
open(img, "wb").write(d)
print(f"{name}: {len(data)} bytes, clusters {chain[0]}..{chain[-1]}")
