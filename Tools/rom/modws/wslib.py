"""Korg Wavestation SysEx and records, for the Mod-WS tools (wsfactory.py, test/mkbanks.py).

Format (Korg Reference Guide appendix A3; field layouts also in Edisyn, Apache-2.0, and kwsed):
    F0 42 3n 28 ff [bank] [number] nibbles... checksum F7
data bytes as two nibbles, low first; checksum = sum of the nibble bytes & 0x7F.
    4D all performances: bank, 50 x 181      49 one performance: bank, number, 181
    4C all patches:      bank, 35 x 426      40 one patch:       bank, number, 426
    54 wave sequences:   bank, 8784 (32 headers x 16, 501 steps x 16, 32 names x 8)
    50 all data: system, multisets, tunings, performance map, then RAM1 / RAM2 performances, patches, sequences
Multi-byte fields are big-endian.

Bank numbers. Here (and in Mod-WS) a bank is 0-11: RAM1, RAM2, RAM3, ROM4 ... ROM11, CARD. On the wire and inside the
records they are numbered otherwise (WIRE, EXP below).
"""
BANK_NAMES = ["RAM1", "RAM2", "RAM3", "ROM4", "ROM5", "ROM6", "ROM7", "ROM8", "ROM9", "ROM10", "ROM11", "CARD"]
WIRE2BANK = [0, 1, 10, 11, 2, 3, 4, 5, 6, 7, 8, 9]     # the dump's bank byte -> bank
BANK2WIRE = [WIRE2BANK.index(b) for b in range(12)]
EXP2BANK = [0, 1, 10, 11, 3, 4, 2, 5, 6, 7, 8, 9]      # bank number in a record (2 bits + 2 expansion bits) -> bank
BANK2EXP = [EXP2BANK.index(b) for b in range(12)]

PERF, PATCH, SEQ = 181, 426, 8784
NPERF, NPATCH, NSEQ, NSTEP = 50, 35, 32, 501
PART_AT, PART = 37, 18
OSC_AT, OSC = 90, 84
STEP_AT, NAME_AT = 512, 512 + 501 * 16


def s8(v):
    return v - 256 if v > 127 else v


def u16(d, o):
    return d[o] << 8 | d[o + 1]


def put16(d, o, v):
    d[o] = (v >> 8) & 0xFF
    d[o + 1] = v & 0xFF


def name(rec, n=16):
    raw = bytes(rec[:n]).split(b"\0")[0]
    return "".join(chr(c) if 32 <= c < 127 else " " for c in raw).rstrip()


def norm(n):
    """a name for matching: letters and digits only (the lists have lost some characters)"""
    return "".join(c for c in n.lower() if c.isalnum())


def messages(data):
    i = 0
    while True:
        i = data.find(b"\xF0", i)
        if i < 0:
            return
        j = data.find(b"\xF7", i)
        if j < 0:
            return
        yield data[i:j + 1]
        i = j + 1


def denibble(body):
    return bytes(body[2 * i] | (body[2 * i + 1] & 15) << 4 for i in range(len(body) // 2))


def message(func, head, data, channel=0):
    nib = bytearray()
    for b in data:
        nib += bytes((b & 15, b >> 4))
    return bytes([0xF0, 0x42, 0x30 | channel, 0x28, func] + list(head)) + bytes(nib) + bytes([sum(nib) & 0x7F, 0xF7])


class Bank:
    def __init__(self):
        self.perf = None        # bytearray NPERF * PERF
        self.patch = None
        self.seq = None


def read_syx(path):
    """{bank: Bank} from the 4D / 4C / 54 dumps of a file"""
    banks = {}
    for m in messages(open(path, "rb").read()):
        if len(m) < 8 or m[1] != 0x42 or m[3] != 0x28:
            continue
        f = m[4]
        kind = {0x4D: ("perf", PERF * NPERF), 0x4C: ("patch", PATCH * NPATCH), 0x54: ("seq", SEQ)}.get(f)
        if not kind:
            continue
        data = denibble(m[6:-2])
        if len(data) != kind[1]:
            raise ValueError("%s: dump %02X is %d bytes" % (path, f, len(data)))
        b = banks.setdefault(WIRE2BANK[m[5] & 15], Bank())
        setattr(b, kind[0], bytearray(data))
    return banks


def write_syx(banks):
    out = bytearray()
    for b in sorted(banks):
        bk = banks[b]
        w = BANK2WIRE[b]
        if bk.perf is not None:
            out += message(0x4D, [w], bk.perf)
        if bk.patch is not None:
            out += message(0x4C, [w], bk.patch)
        if bk.seq is not None:
            out += message(0x54, [w], bk.seq)
    return bytes(out)


# ---- references ----

def part_ref(perf, k):
    """(bank, patch) of part k, or None"""
    q = perf[PART_AT + PART * k:PART_AT + PART * (k + 1)]
    if q[1] == 255 or q[1] >= NPATCH or q[0] > 3:
        return None
    return EXP2BANK[(q[0] & 3) + ((q[4] >> 6) & 3) * 4], q[1]


def set_part_ref(perf, k, bank, patch):
    at = PART_AT + PART * k
    e = BANK2EXP[bank]
    perf[at] = e & 3
    perf[at + 4] = (perf[at + 4] & 0x3F) | (e >> 2) << 6
    perf[at + 1] = patch


def osc_ref(patch, o):
    """(bank, wave number) of oscillator o: wave number < 32 is a wave sequence of that bank, else ROM wave n - 32"""
    q = patch[OSC_AT + OSC * o:OSC_AT + OSC * (o + 1)]
    be = patch[88]
    e = (q[2] & 3) + (8 if (be >> (o + 4)) & 1 else 4 if (be >> o) & 1 else 0)
    return EXP2BANK[e], (u16(q, 3) + s8(q[83])) & 0xFFFF


def set_osc_ref(patch, o, bank, wave):
    at = OSC_AT + OSC * o
    e = BANK2EXP[bank]
    patch[at + 2] = e & 3
    be = patch[88] & ~((1 << o) | (1 << (o + 4))) & 0xFF
    be |= (1 << (o + 4)) if e >= 8 else (1 << o) if e >= 4 else 0
    patch[88] = be
    put16(patch, at + 3, wave)
    patch[at + 83] = 0


def oscs_used(patch):
    return (1, 2, 4)[min(max(patch[86], 0), 2)]


# ---- wave sequences ----

def seq_steps(block, s):
    """the step records of sequence s, in order, and the indexes of its loop start / end and start-mod step"""
    h = block[16 * s:16 * s + 16]
    st, seen, out = u16(h, 0), set(), []
    while st and st < NSTEP and st not in seen:
        seen.add(st)
        out.append(st)
        st = u16(block, STEP_AT + 16 * st)
    return out


def copy_seq(src, s, dst, d, free):
    """sequence s of block src into slot d of block dst, its steps taken from the list of free step indexes"""
    chain = seq_steps(src, s)
    if len(chain) > len(free):
        raise ValueError("no room for the steps of %s" % name(src[NAME_AT + 8 * s:], 8))
    new = [free.pop(0) for _ in chain]
    remap = dict(zip(chain, new))
    for old, nw in zip(chain, new):
        rec = bytearray(src[STEP_AT + 16 * old:STEP_AT + 16 * old + 16])
        for off in (0, 2, 4):
            v = u16(rec, off)
            if v in remap:
                put16(rec, off, remap[v])
            elif off != 4 or v != 0xFFFF:
                put16(rec, off, 0)
        dst[STEP_AT + 16 * nw:STEP_AT + 16 * nw + 16] = rec
    h = bytearray(src[16 * s:16 * s + 16])
    for off in (0, 2):
        put16(h, off, remap.get(u16(h, off), new[0] if new else 0))
    dst[16 * d:16 * d + 16] = h
    dst[NAME_AT + 8 * d:NAME_AT + 8 * d + 8] = src[NAME_AT + 8 * s:NAME_AT + 8 * s + 8]
