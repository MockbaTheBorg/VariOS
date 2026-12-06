#!/usr/bin/env python3
"""Assembler for the effects chip (ESP-4), the instruction set as Vemu's emulator runs it
(third_party/esp/esp_interpreter.h; docs/esp-programming.md explains it).

usage: espasm.py SOURCE.esp [-o OUT.img] [--c NAME OUT.h]

Source, one statement a line; ';' starts a comment; 'label:' names the next word (its address is the label's value,
used for parameter tables). Numbers are hex with 0x, decimal otherwise. Coefficients: an integer is the raw signed
byte with shift 7 (gain c/128); a value with a dot is a gain, given the smallest shift that holds it (+-1, 2, 4, 16);
"gain/shift" forces the shift (7, 6, 5 or 3: ranges +-1, 2, 4, 16), for a parameter the host raises later.

  .core 0|1        following words go to core 0 (words 0x000-0x2FF) or core 1 (0x400-0x6FF)
  .org N           next word at N within the core
  .equ NAME VALUE  a constant (IRAM slots, coefficients)
  .reg N V         configuration register 0x2000+N (written last for 5: release)
  .param NAME      the next word's coefficient is a host parameter NAME (listed in the output with its address)
  nop

  SRC is I[n] (IRAM slot n, n = 0, 5..255: the slot moves one up every sample, so I[n+1] is last sample's I[n]) or
  #10, #400, #10000, #400000 (constants 2^4, 2^10, 2^16, 2^22 = 0.5 of full scale 2^23).
  "acc" below is A, or B where the mnemonic ends in b.

  mac  SRC, c        A += SRC*c        mac=  SRC, c   A = SRC*c      macb / macb=  the same into B
  macp SRC, g        A += SRC*g with a 15-bit gain (two words: mac + sp6), macp= replaces; macpb / macpb= into B
  st   n, c          I[n] = sat(A); A = I[n]*c (c = 0: A cleared)   st+ n, c   A += I[n]*c after the store
  stb  n, c          I[n] = sat(B); B = I[n]*c                       stb+ n, c
  stba n, c          I[n] = sat(B); A = I[n]*c                       stab n, c  I[n] = sat(A); B = I[n]*c
  raw  n, c          I[n] = A wrapped to 24 bits; A += I[n]*c         raw= n, c  replaces
  rect n, c          I[n] = max(0, sat(A)); A += I[n]*c               rect= n, c
  foldp n, c         I[n] = sat(A); A += c * (x >= 0 ? 0x7FFFFF - x : x)   foldp= replaces   (x = stored value)
  foldn n, c         I[n] = sat(A); A += c * (x < 0 ? 0x7FFFFF - |x|-ish : x) foldn= replaces
  inv  SRC, c        A += (~SRC & 0x7FFFFF)*c                         inv= replaces
  grd  m, c          A += GRAM[m]*c (shift 7; a gain with a dot: shift 6 allowed)  grd= replaces; grdb / grdb= into B
  gst  m             GRAM[m] = sat(A); A cleared         gstb m   GRAM[m] = sat(B); B cleared
  gst+ m, c          GRAM[m] = sat(A); A += GRAM[m]*c    gstb+ m, c   GRAM[m] = sat(B); A += GRAM[m]*c
  setk k             coefficient register k (0-2 core 1, 3-5 core 0) = sat(A) (setkb: from B)
  mulk n, k[, acc]   A (+)= I[n] * register k, 15 bits (two words: mul30 + sp6); mulk= replaces; mulkb / mulkb= into B
  mulka k            A = sat(A) * register k (two words), the product replaces A; mulkab: B = sat(B) * k
  mailbox            mailbox = sat(A)
  jmp L | bz L | bneg L | bpos L   (acc A; conditional ones need register 3 bit 4; L a label or a word number)

Exact forms (what tools/esp2src.py writes for Roland's programs; every word round-trips):
  cmp SRC, c | op54 SRC, c          opcodes 0x50 / 0x54 (A += SRC*c; cmp also sets the condition)
  mul30 n, flags                    opcode 0x30 (flags byte: k << 5 | transform 0x18 | from-acc 4 | B 2 | add 1)
  sp6 c | sp6b c                    opcode 0x34 m 0xC6 / 0xE6 (second word of a 15-bit product)
  dint, irq1, varoff, wlatch [c]    opcode 0x34 controls (sub 4, 5, 7, B): pin / IRQ1 sign / delay RAM variable
                                    offset / delay RAM write latch from sat(A); also A += I[m]*c. Suffix b: from B
                                    (and into B); suffix =: replace
  erd n, c                          delay RAM read latch -> I[n] (n = 0xFC-0xFF), A += latch*c; erdb, erd=, erdb=
  ctl m, c                          any other opcode 0x34 word with operand m (control, registers)
  w op, m, sb, c                    any word from its fields (op as (w >> 16) & 0x7C)
  eram rd|wr|vrd, OFFSET            delay RAM command: field 0x08 / 0x10 / 0x18 in the next word, OFFSET in
                                    four 5-bit digits in the fields of the four words after it (core 1 only)
  .field F                          the raw delay RAM field of the next word (a command cut off by a word range)
  A coefficient written "c>>sh" is the raw signed byte c with shift sh (7, 6, 5, 3).

Outputs: the image (R / W lines for Vemu/build/esp_lab img:), and with --c a C header: the word list and the
parameter addresses, for bare/espfx.c.
"""
import re, sys

SHIFT_BITS = {7: 0, 6: 1, 5: 2, 3: 3}


def num(s, env):
    s = s.strip()
    if s in env: return env[s]
    return int(s, 0)


def coef(s, env, allow=(7, 6, 5, 3)):
    """-> (signed byte, shift)"""
    s = s.strip()
    if s in env: s = str(env[s])
    if '>>' in s:                                     # "c>>sh": raw byte and shift
        c, sh = (int(v, 0) for v in s.split('>>'))
        if sh not in allow or not -128 <= c <= 127: raise ValueError('coefficient %s not allowed here' % s)
        return c, sh
    if '/' in s:                                      # "gain/shift": a gain with the shift given (a zero default
        g, sh = s.split('/')                          # that the host later raises to, e.g., 8.0 needs shift 3)
        sh = int(sh)
        if sh not in allow: raise ValueError('shift %d not allowed here' % sh)
        c = round(float(g) * (1 << sh))
        if not -128 <= c <= 127: raise ValueError('gain %s out of range for shift %d' % (g, sh))
        return c, sh
    if '.' in s or 'e' in s.lower() and not s.lower().startswith('0x'):
        g = float(s)
        for sh in sorted(allow, reverse=True):
            c = round(g * (1 << sh))
            if -128 <= c <= 127: return c, sh
        raise ValueError('gain %s out of range' % s)
    c = int(s, 0)
    if not -128 <= c <= 255: raise ValueError('coefficient %s out of range' % s)
    return (c - 256 if c > 127 else c), 7


def split15(g):
    """15-bit gain -> (hi byte, lo byte) for mac + sp6: g = hi/128 + lo/16384"""
    t = round(g * 16384)
    if not -16384 - 64 <= t <= 16383 + 63: raise ValueError('gain %g out of +-1' % g)
    hi = (t + 64) >> 7
    hi = max(-128, min(127, hi))
    lo = t - hi * 128
    if not -128 <= lo <= 127: raise ValueError('gain %g cannot be split' % g)
    return hi, lo


def src(s, env):
    s = s.strip()
    consts = {'#10': 1, '#400': 2, '#10000': 3, '#400000': 4}
    if s.lower() in consts: return consts[s.lower()]
    m = re.fullmatch(r'I\[(.+)\]', s, re.I)
    if not m: raise ValueError('source %s: I[n] or a constant' % s)
    n = num(m.group(1), env)
    if not 0 <= n <= 255 or 1 <= n <= 4: raise ValueError('IRAM slot %d (1-4 are the constants)' % n)
    return n


def word(op, m, sb, c):
    return (op << 16) | ((m & 255) << 10) | ((sb & 3) << 8) | (c & 255)


class Asm:
    def __init__(self):
        self.words = {}
        self.regs = []
        self.params = {}
        self.labels = {}
        self.env = {}
        self.core = 0
        self.pc = 0
        self.pending_param = None
        self.fixups = []
        self.eram = []                                # fields still to put on the next words

    ERAM = {'rd': 0x08, 'wr': 0x10, 'vrd': 0x18}

    def emit(self, w, param=None):
        if self.pc >= 0x300: raise ValueError('core %d full' % self.core)
        a = self.core * 0x400 + self.pc
        if a in self.words: raise ValueError('word %03X written twice' % a)
        if self.eram:
            if self.core != 1: raise ValueError('delay RAM fields exist on core 1 only')
            w |= self.eram.pop(0) << 23
        self.words[a] = w
        if self.pending_param:
            self.params[self.pending_param] = a
            self.pending_param = None
        self.pc += 1
        return a

    def line(self, text):
        text = text.split(';')[0].strip()
        if not text: return
        while True:
            m = re.match(r'([A-Za-z_]\w*):\s*(.*)', text)
            if not m: break
            self.labels[m.group(1)] = self.core * 0x400 + self.pc
            self.env[m.group(1)] = self.pc
            text = m.group(2).strip()
        if not text: return
        parts = text.split(None, 1)
        op = parts[0].lower()
        args = [a.strip() for a in parts[1].split(',')] if len(parts) > 1 else []
        e = self.env
        if op == '.core': self.core = num(args[0], e); self.pc = 0; return
        if op == '.org': self.pc = num(args[0], e); return
        if op == '.equ':
            name, value = parts[1].split(None, 1)
            v = value.strip()
            e[name] = v if '/' in v else float(v) if '.' in v else int(v, 0)
            return
        if op == '.reg': self.regs.append((num(args[0], e), num(args[1], e))); return
        if op == '.param': self.pending_param = args[0] if args else parts[1].strip(); return
        if op == 'nop': self.emit(0); return
        MAC = {'mac': (0x00, 0), 'mac=': (0x04, 0), 'macb': (0x10, 0), 'macb=': (0x14, 0)}
        if op in MAC:
            c, sh = coef(args[1], e)
            self.emit(word(MAC[op][0], src(args[0], e), SHIFT_BITS[sh], c)); return
        if op in ('macp', 'macp=', 'macpb', 'macpb='):
            g = float(e.get(args[1], args[1])) if not isinstance(e.get(args[1]), (int, float)) else float(e[args[1]])
            hi, lo = split15(g)
            b = op.endswith('b')
            first = {'macp': 0x00, 'macp=': 0x04, 'macpb': 0x10, 'macpb=': 0x14}[op]
            self.emit(word(first, src(args[0], e), 0, hi))
            self.emit(word(0x34, 0xE6 if b else 0xC6, 0, lo))
            return
        STORE = {'st': 0x08, 'st+': 0x58, 'stb': 0x1C, 'stb+': 0x5C, 'stba': 0x0C, 'stab': 0x18,
                 'raw': 0x40, 'raw=': 0x44, 'rect': 0x48, 'rect=': 0x4C, 'foldp': 0x68, 'foldp=': 0x6C,
                 'foldn': 0x78, 'foldn=': 0x7C}
        if op in STORE:
            n = num(args[0], e)
            if not 0 <= n <= 255 or 1 <= n <= 4: raise ValueError('IRAM slot %d' % n)
            c, sh = coef(args[1] if len(args) > 1 else '0', e)
            self.emit(word(STORE[op], n, SHIFT_BITS[sh], c)); return
        if op in ('inv', 'inv='):
            c, sh = coef(args[1], e)
            self.emit(word(0x60 if op == 'inv' else 0x64, src(args[0], e), SHIFT_BITS[sh], c)); return
        if op in ('grd', 'grd=', 'grdb', 'grdb='):
            c, sh = coef(args[1], e, allow=(7, 6))
            b = op.startswith('grdb')
            self.emit(word(0x24 if op.endswith('=') else 0x20, num(args[0], e), (2 if b else 0) | (1 if sh == 6 else 0), c))
            return
        if op == 'gst': self.emit(word(0x28, num(args[0], e), 0, 0)); return
        if op == 'gstb': self.emit(word(0x2C, num(args[0], e), 2, 0)); return
        if op in ('gst+', 'gstb+'):
            c, sh = coef(args[1], e)
            self.emit(word(0x38 if op == 'gst+' else 0x3C, num(args[0], e), SHIFT_BITS[sh], c)); return
        if op in ('setk', 'setkb'):
            k = num(args[0], e)
            self.emit(word(0x34, 0xA0 | (k << 1) | (op == 'setkb'), 0, 0)); return
        if op in ('mulk', 'mulk=', 'mulkb', 'mulkb='):
            n, k = num(args[0], e), num(args[1], e)
            b = op.startswith('mulkb')
            flags = (k << 5) | (2 if b else 0) | (0 if op.endswith('=') else 1)
            self.emit(word(0x30, n, 0, flags))
            self.emit(word(0x34, 0xE6 if b else 0xC6, 0, k << 5))
            return
        if op in ('mulka', 'mulkab'):
            k = num(args[0], e)
            b = op == 'mulkab'
            self.emit(word(0x30, 0, 0, (k << 5) | 4 | (2 if b else 0)))     # replace, source = sat(acc)
            self.emit(word(0x34, 0xE6 if b else 0xC6, 0, k << 5))
            return
        if op == 'mailbox': self.emit(0x372800); return
        if op in ('cmp', 'op54'):
            c, sh = coef(args[1], e)
            self.emit(word(0x50 if op == 'cmp' else 0x54, src(args[0], e), SHIFT_BITS[sh], c)); return
        if op == 'mul30':
            flags, sh = coef(args[1], e) if '>>' in args[1] else (num(args[1], e), 7)
            n = num(args[0], e)
            self.emit(word(0x30, n, SHIFT_BITS[sh], flags)); return
        if op in ('sp6', 'sp6b'):
            c, sh = coef(args[0], e)
            self.emit(word(0x34, 0xE6 if op == 'sp6b' else 0xC6, SHIFT_BITS[sh], c)); return
        m = re.fullmatch(r'(dint|irq1|varoff|wlatch|erd)(b?)(=?)', op)
        if m:
            sub = {'dint': 4, 'irq1': 5, 'varoff': 7, 'wlatch': 0xB}.get(m.group(1))
            if sub is None:
                sub = num(args.pop(0), e) - 0xF0
                if not 0xC <= sub <= 0xF: raise ValueError('erd slot is 0xFC-0xFF')
            c, sh = coef(args[0] if args else '0', e)
            self.emit(word(0x34, 0xC0 | (0x20 if m.group(2) else 0) | (0x10 if m.group(3) else 0) | sub, SHIFT_BITS[sh], c))
            return
        if op == 'ctl':
            c, sh = coef(args[1], e)
            self.emit(word(0x34, num(args[0], e), SHIFT_BITS[sh], c)); return
        if op == 'w':
            o, m, sb, c = (num(v, e) for v in args)
            self.emit(word(o, m, sb, c)); return
        if op == '.field':                            # the raw field of the next word (a part of a command)
            if self.eram: raise ValueError('.field inside a delay RAM command')
            self.eram = [num(args[0], e) & 31]
            return
        if op == 'eram':
            if self.eram: raise ValueError('delay RAM command inside the last one')
            off = num(args[1], e)
            if not 0 <= off < 1 << 20: raise ValueError('offset %X' % off)
            self.eram = [self.ERAM[args[0].lower()]] + [(off >> (5 * i)) & 31 for i in range(4)]
            return
        m = re.fullmatch(r'(bz|bneg|bpos|jmp)(b?)(=?)', op)
        if m:                                         # suffixes as for dint: b tests B, = sets the replace bit
            a = self.emit(0)
            sub = {'bz': 0, 'bneg': 1, 'bpos': 2, 'jmp': 3}[m.group(1)]
            self.fixups.append((a, 0xC0 | sub | (0x20 if m.group(2) else 0) | (0x10 if m.group(3) else 0), args[0]))
            return
        raise ValueError('unknown statement: %s' % text)

    def finish(self):
        if self.eram: raise ValueError('delay RAM command runs past the last word')
        for a, m, label in self.fixups:
            t = (self.labels[label] if label in self.labels else int(label, 0)) & 0x3FF
            self.words[a] |= (0x34 << 16) | (m << 10) | t


def assemble(path):
    asm = Asm()
    for i, l in enumerate(open(path), 1):
        try: asm.line(l)
        except Exception as x: raise SystemExit('%s:%d: %s' % (path, i, x))
    asm.finish()
    return asm


def main():
    a = sys.argv[1:]
    if not a: raise SystemExit(__doc__)
    asm = assemble(a[0])
    out = a[a.index('-o') + 1] if '-o' in a else None
    lines = ['# %s' % a[0]] + ['R %X %02X' % rv for rv in asm.regs] + ['W %03X %08X' % (k, v) for k, v in sorted(asm.words.items())]
    for name, addr in asm.params.items(): lines.append('# param %s %03X' % (name, addr))
    if out: open(out, 'w').write('\n'.join(lines) + '\n')
    else: print('\n'.join(lines))
    if '--c' in a:
        i = a.index('--c'); name, path = a[i + 1], a[i + 2]
        ws = sorted(asm.words.items())
        h = ['/* generated by espasm.py (bare/fxlib/tools) from %s: do not edit */' % a[0].split('/')[-1]]
        h.append('static const uint32_t %s_words[][2] = {' % name)
        for k in range(0, len(ws), 4):
            h.append('    ' + ' '.join('{ 0x%03X, 0x%08X },' % kv for kv in ws[k:k + 4]))
        h.append('};')
        for p, addr in asm.params.items(): h.append('#define %s_%s 0x%03X' % (name.upper(), p.upper(), addr))
        open(path, 'w').write('\n'.join(h) + '\n')
    print('%s: %d words (core 0: %d, core 1: %d), %d parameters' % (a[0], len(asm.words),
          sum(1 for k in asm.words if k < 0x400), sum(1 for k in asm.words if k >= 0x400), len(asm.params)), file=sys.stderr)


if __name__ == '__main__':
    main()
