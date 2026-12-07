#!/usr/bin/env python3
"""Build FACTORY.syx, the Wavestation SR's factory banks for Mod-WS (B:\\ROM\\WS\\FACTORY.syx): RAM1, RAM2, RAM3 and
the ROM banks 4-11, each as the hardware's own dumps (4D performances, 4C patches, 54 wave sequences) with its bank
number.

Sources, in the folder given with --syx (README.md):
    RAM1, RAM2   factory/fact_ram1.syx, fact_ram2.syx     (Korg's factory RAM; RAM2 has no wave sequences)
    RAM3         srallram/sr_ram3.syx                     (the SR's; = the EX RAM3 card)
    ROM11        bb/ROM/-SYSEX-/ROM.SYX                   (the Wavestation's internal ROM bank, sent as RAM1)
    ROM4-ROM10   sr_rom/sr_01.syx ... sr_18.syx           (the SR's ROM sounds, repacked by Ben Hall into RAM1
                                                           banks; sr_00 is RAM3 again)
The repacked banks point at themselves (RAM1). Each performance, patch and wave sequence is put back in its ROM bank
by its name (the per-bank name lists of Edisyn, edisyn_names.json), and every reference is pointed at the new place:
a performance's parts at their patches, a patch's oscillators at their wave sequences. The wave sequences of a bank
share one pool of 501 steps: they are copied in with their steps renumbered.

The factory RAM banks name ROM11 (and RAM3 the ROM banks): with this file Mod-WS plays them as the SR does.

    ./wsfactory.py --syx FOLDER
"""
import argparse
import json
import os
import sys

from wslib import (BANK_NAMES, NPATCH, NPERF, NSEQ, NAME_AT, PATCH, PERF, SEQ, Bank, copy_seq, name, norm,
                   osc_ref, oscs_used, part_ref, read_syx, seq_steps, set_osc_ref, set_part_ref, write_syx)

RAM1, RAM3, ROM4, ROM10, ROM11 = 0, 2, 3, 9, 10
ALIAS = {"dxep1": "ep1"}        # repack name -> list name (ROM9 patch 12)


def only(path, bank):
    b = read_syx(path)
    if bank not in b:
        sys.exit("%s: no %s dump" % (path, BANK_NAMES[bank]))
    return b[bank]


def rebank_self(bk, to, own=RAM1):
    """a bank sent as `own` (RAM1): its references to itself now point at bank `to`"""
    for i in range(NPERF):
        p = bk.perf[i * PERF:(i + 1) * PERF]
        for k in range(8):
            r = part_ref(p, k)
            if r and r[0] == own:
                set_part_ref(p, k, to, r[1])
        bk.perf[i * PERF:(i + 1) * PERF] = p
    for i in range(NPATCH):
        p = bk.patch[i * PATCH:(i + 1) * PATCH]
        for o in range(4):
            b, w = osc_ref(p, o)
            if w < 32 and b == own:
                set_osc_ref(p, o, to, w)
        bk.patch[i * PATCH:(i + 1) * PATCH] = p
    return bk


def rom_banks(repacks, names):
    """ROM4-ROM10 from the repacked banks"""
    want = {kind: {} for kind in ("perf", "patch", "seq")}       # normalised name -> [(bank, slot)]
    for kind, key, n in (("perf", "PERFORMANCES", NPERF), ("patch", "PATCHES", NPATCH), ("seq", "WAVE_SEQUENCES", NSEQ)):
        for b in range(ROM4, ROM10 + 1):
            for i, nm in enumerate(names[key][b][:n]):
                if norm(nm):
                    want[kind].setdefault(norm(nm), []).append((b, i))
    out = {b: Bank() for b in range(ROM4, ROM10 + 1)}
    for bk in out.values():
        bk.perf, bk.patch, bk.seq = bytearray(PERF * NPERF), bytearray(PATCH * NPATCH), bytearray(SEQ)
        bk.free = list(range(1, 501))
        bk.filled = {"perf": set(), "patch": set(), "seq": set()}
    placed = {}                 # (file, kind, index) -> [(bank, slot)]

    def place(f, kind, i, nm):
        slots = want[kind].get(ALIAS.get(norm(nm), norm(nm)), [])
        placed[(f, kind, i)] = slots
        return slots

    # where everything goes
    for f, bk in enumerate(repacks):
        for i in range(NPERF):
            place(f, "perf", i, name(bk.perf[i * PERF:]))
        for i in range(NPATCH):
            place(f, "patch", i, name(bk.patch[i * PATCH:]))
        for i in range(NSEQ):
            if seq_steps(bk.seq, i):
                place(f, "seq", i, name(bk.seq[NAME_AT + 8 * i:], 8))

    def target(f, kind, i, prefer):
        slots = placed.get((f, kind, i), [])
        for s in slots:
            if s[0] == prefer:
                return s
        return slots[0] if slots else None

    missing = []
    for f, bk in enumerate(repacks):
        for i in range(NSEQ):
            for b, s in placed.get((f, "seq", i), []):
                if s in out[b].filled["seq"]:
                    continue
                copy_seq(bk.seq, i, out[b].seq, s, out[b].free)
                out[b].filled["seq"].add(s)
        for i in range(NPATCH):
            for b, s in placed[(f, "patch", i)]:
                if s in out[b].filled["patch"]:
                    continue
                p = bytearray(bk.patch[i * PATCH:(i + 1) * PATCH])
                for o in range(oscs_used(p)):
                    wb, w = osc_ref(p, o)
                    if w < 32 and wb == RAM1:
                        t = target(f, "seq", w, b)
                        if t:
                            set_osc_ref(p, o, t[0], t[1])
                        else:
                            missing.append("%s: patch %s osc %d: sequence %s" % (BANK_NAMES[b], name(p), o, name(bk.seq[NAME_AT + 8 * w:], 8)))
                out[b].patch[s * PATCH:(s + 1) * PATCH] = p
                out[b].filled["patch"].add(s)
        for i in range(NPERF):
            for b, s in placed[(f, "perf", i)]:
                if s in out[b].filled["perf"]:
                    continue
                p = bytearray(bk.perf[i * PERF:(i + 1) * PERF])
                for k in range(8):
                    r = part_ref(p, k)
                    if r and r[0] == RAM1:
                        t = target(f, "patch", r[1], b)
                        if t:
                            set_part_ref(p, k, t[0], t[1])
                        else:
                            missing.append("%s: performance %s part %d: patch %s" % (BANK_NAMES[b], name(p), k, name(bk.patch[r[1] * PATCH:])))
                out[b].perf[s * PERF:(s + 1) * PERF] = p
                out[b].filled["perf"].add(s)
    for b, bk in out.items():
        for kind, n in (("perf", NPERF), ("patch", NPATCH)):
            gaps = [i for i in range(n) if i not in bk.filled[kind]]
            if gaps:                        # ROM7 patch 2 (Air Choir) is in no repack: no performance plays it
                missing.append("%s: %s %s not found" % (BANK_NAMES[b], kind, gaps))
    return out, missing


def check(banks):
    """every reference must land on something that exists"""
    bad = []
    for b, bk in sorted(banks.items()):
        for i in range(NPERF):
            p = bk.perf[i * PERF:(i + 1) * PERF]
            for k in range(8):
                r = part_ref(p, k)
                if r and (r[0] not in banks or not name(banks[r[0]].patch[r[1] * PATCH:])):
                    bad.append("%s %s part %d -> %s %d" % (BANK_NAMES[b], name(p), k, BANK_NAMES[r[0]], r[1]))
        for i in range(NPATCH):
            p = bk.patch[i * PATCH:(i + 1) * PATCH]
            for o in range(oscs_used(p)):
                wb, w = osc_ref(p, o)
                if w < 32 and (wb not in banks or banks[wb].seq is None or not seq_steps(banks[wb].seq, w)):
                    bad.append("%s patch %s osc %d -> %s seq %d" % (BANK_NAMES[b], name(p), o, BANK_NAMES[wb], w))
                elif w >= 32 + 484:
                    bad.append("%s patch %s osc %d -> wave %d" % (BANK_NAMES[b], name(p), o, w))
    return bad


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--syx", required=True, help="the folder of factory dumps")
    ap.add_argument("-o", "--out", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "RomCard", "ROM", "WS", "FACTORY.syx"))
    a = ap.parse_args()
    d = a.syx
    names = json.load(open(os.path.join(d, "edisyn_names.json")))
    banks = {
        0: only(os.path.join(d, "factory/fact_ram1.syx"), 0),
        1: only(os.path.join(d, "factory/fact_ram2.syx"), 1),
        2: only(os.path.join(d, "srallram/sr_ram3.syx"), 2),
        10: rebank_self(only(os.path.join(d, "bb/ROM/-SYSEX-/ROM.SYX"), 0), ROM11),
    }
    if banks[1].seq is None:
        banks[1].seq = bytearray(SEQ)           # Korg left RAM2's wave sequences empty
    repacks = []
    for k in range(1, 19):                      # sr_18 was sent to RAM2: each points at the bank it was sent to
        (own, bk), = read_syx(os.path.join(d, "sr_rom/sr_%02d.syx" % k)).items()
        if bk.seq is None:
            bk.seq = bytearray(SEQ)
        repacks.append(rebank_self(bk, RAM1, own) if own != RAM1 else bk)
    roms, missing = rom_banks(repacks, names)
    banks.update(roms)
    for m in missing:
        print("note:", m)
    bad = check(banks)
    for m in bad:
        print("unresolved:", m)
    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
    open(a.out, "wb").write(write_syx(banks))
    print("%s: %s, %d unresolved references" % (a.out, " ".join(BANK_NAMES[b] for b in sorted(banks)), len(bad)))


if __name__ == "__main__":
    main()
