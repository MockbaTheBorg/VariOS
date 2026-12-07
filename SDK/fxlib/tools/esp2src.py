#!/usr/bin/env python3
"""Turn effects chip (ESP-4) program words into espasm.py source that assembles back to the same words.

usage: esp2src.py IMAGE.bin ADDRESS WORDS ESP_ADDRESS [-o OUT.esp] [--title TEXT]
  IMAGE.bin    firmware image based at 0x8C000000 (ADDRESS is an SH-4 address in it)
  ESP_ADDRESS  where the words go in the chip: 0x000-0x2FF core 0, 0x400-0x6FF core 1

As a module: source(words, esp_address) -> (text, generic_count). Every statement is checked by assembling it
again; a word no readable form reproduces is written as a generic "w op, m, sb, c" statement. One statement per
word (two-word idioms such as macp stay as their two words), so word numbers in comments are exact.
"""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import espasm

SHIFT = [7, 6, 5, 3]
CONST = {1: '#10', 2: '#400', 3: '#10000', 4: '#400000'}
ERAM = {0x08: 'rd', 0x10: 'wr', 0x18: 'vrd'}


def src(m): return CONST.get(m, 'I[0x%02X]' % m)


def coef(c, sh, allow=(7, 6, 5, 3)):
    """The shortest coefficient text that espasm reads back as (c, sh)."""
    if c == 0: return '0' if sh == 7 else '0/%d' % sh
    g = repr(c / (1 << sh))
    try:
        if espasm.coef(g, {}, allow) == (c, sh): return g
    except ValueError: pass
    return '%s/%d' % (g, sh)


def candidates(w, core=0):
    """Readable statements for one 23-bit word, best first."""
    if w == 0: return ['nop']
    op, m, sb, c = (w >> 16) & 0x7C, (w >> 10) & 255, (w >> 8) & 3, w & 255
    sc = c - 256 if c & 0x80 else c
    k = coef(sc, SHIFT[sb])
    out = []
    MAC = {0x00: 'mac', 0x04: 'mac=', 0x10: 'macb', 0x14: 'macb='}
    STORE = {0x08: 'st', 0x58: 'st+', 0x1C: 'stb', 0x5C: 'stb+', 0x0C: 'stba', 0x18: 'stab', 0x40: 'raw',
             0x44: 'raw=', 0x48: 'rect', 0x4C: 'rect=', 0x68: 'foldp', 0x6C: 'foldp=', 0x78: 'foldn', 0x7C: 'foldn='}
    if op in MAC: out.append('%s %s, %s' % (MAC[op], src(m), k))
    if op in STORE: out.append('%s 0x%02X, %s' % (STORE[op], m, k))
    if op in (0x60, 0x64): out.append('%s %s, %s' % ('inv' if op == 0x60 else 'inv=', src(m), k))
    if op in (0x50, 0x54): out.append('%s %s, %s' % ('cmp' if op == 0x50 else 'op54', src(m), k))
    if op in (0x20, 0x24):
        name = ('grdb' if sb & 2 else 'grd') + ('=' if op == 0x24 else '')
        out.append('%s 0x%02X, %s' % (name, m, coef(sc, 6 if sb & 1 else 7, (7, 6))))
    if op == 0x28: out.append('gst 0x%02X' % m)
    if op == 0x2C: out.append('gstb 0x%02X' % m)
    if op in (0x38, 0x3C): out.append('%s 0x%02X, %s' % ('gst+' if op == 0x38 else 'gstb+', m, k))
    if op == 0x30: out.append('mul30 0x%02X, 0x%02X' % (m, c) if sb == 0 else 'mul30 0x%02X, %d>>%d' % (m, sc, SHIFT[sb]))
    if op == 0x34:
        if w == 0x372800: out.append('mailbox')
        if m in (0xC6, 0xE6): out.append('%s %s' % ('sp6' if m == 0xC6 else 'sp6b', k))
        if 0xA0 <= m < 0xB0: out.append('%s %d' % ('setkb' if m & 1 else 'setk', (m >> 1) & 7))
        if m >= 0xC0 and m & 15 <= 3:
            name = ['bz', 'bneg', 'bpos', 'jmp'][m & 15] + ('b' if m & 0x20 else '') + ('=' if m & 0x10 else '')
            out.append('%s L%03X' % (name, core * 0x400 + (w & 0x3FF)))
        if m >= 0xC0 and m & 15 in (4, 5, 7, 0xB, 0xC, 0xD, 0xE, 0xF):
            name = {4: 'dint', 5: 'irq1', 7: 'varoff', 0xB: 'wlatch'}.get(m & 15, 'erd')
            name += ('b' if m & 0x20 else '') + ('=' if m & 0x10 else '')
            if name.startswith('erd'): out.append('%s 0x%02X, %s' % (name, 0xF0 | m & 15, k))
            else: out.append(name if sc == 0 and sb == 0 else '%s %s' % (name, k))
        out.append('ctl 0x%02X, %s' % (m, k))
    out.append('w 0x%02X, 0x%02X, %d, 0x%02X' % (op, m, sb, c))
    return out


def assemble_one(text, core, pc):
    a = espasm.Asm()
    a.core, a.pc = core, pc
    for t in range(0x400): a.labels['L%03X' % (core * 0x400 + t)] = core * 0x400 + t
    a.line(text)
    a.finish()
    return [a.words[k] for k in sorted(a.words)]


def source(words, esp_address):
    """-> (source text lines, number of generic statements)"""
    core, org = esp_address >> 10, esp_address & 0x3FF
    lines = ['.core %d' % core, '.org 0x%03X' % org]
    fields = [(w >> 23) & 31 for w in words]
    generic = 0
    targets = set()
    for w in words:
        if (w >> 16) & 0x7C == 0x34 and (w >> 10) & 255 >= 0xC0 and (w >> 10) & 15 <= 3: targets.add(w & 0x3FF)
    for t in targets:
        if not org <= t < org + len(words): raise SystemExit('branch to %03X outside the words' % t)
    k = 0
    eram_left = 0
    while k < len(words):
        w = words[k]
        if fields[k] and not eram_left:
            f = fields[k]
            if f in ERAM and k + 4 < len(words):
                off = sum(fields[k + i] << (5 * (i - 1)) for i in range(1, 5))
                lines.append('eram %s, 0x%05X' % (ERAM[f], off))
                eram_left = 5
            else: lines.append('.field 0x%02X' % f)     # a command cut off by the word range: raw
        pc = org + k
        if pc in targets: lines.append('L%03X:' % (core * 0x400 + pc))
        for text in candidates(w & 0x7FFFFF, core):
            try:
                if assemble_one(text, core, pc) == [w & 0x7FFFFF]: break
            except (ValueError, KeyError, IndexError): pass
        else: raise SystemExit('word %03X: %08X has no form' % (esp_address + k, w))
        if text.startswith('w '): generic += 1
        lines.append('    %-36s; %03X' % (text, pc))
        if eram_left: eram_left -= 1
        k += 1
    return lines, generic


def main():
    a = sys.argv[1:]
    if len(a) < 4: raise SystemExit(__doc__)
    img = open(a[0], 'rb').read()
    addr, n, esp = int(a[1], 16), int(a[2], 0), int(a[3], 16)
    words = [int.from_bytes(img[addr - 0x8C000000 + 4 * i:][:4], 'little') for i in range(n)]
    lines, generic = source(words, esp)
    title = a[a.index('--title') + 1] if '--title' in a else 'image 0x%08X' % addr
    text = '; %s: %d words at ESP 0x%03X (tools/esp2src.py)\n' % (title, n, esp) + '\n'.join(lines) + '\n'
    if '-o' in a: open(a[a.index('-o') + 1], 'w').write(text)
    else: sys.stdout.write(text)
    print('%d words, %d generic' % (n, generic), file=sys.stderr)


if __name__ == '__main__':
    main()
