#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Turns the sound program's effects program (the SCSP's own processor's), which both chips run, into straight C++.
#   recomp_dsp_lostwsga.py SOUND.bin OUT.cpp      (the 68000's 512 KB, in its own byte order)
# Twice: once as it is, and once with the numbers it multiplies by and its addresses built in, for the game sets them once and leaves them so.
import math, os, struct, sys
d = open(sys.argv[1], 'rb').read()
def Unpacked(which): # the board's 68000 unpacks it into the chip: what each byte above 7f stands for (its routine at 6002E4)
    T = struct.unpack('>I', d[0x8018:0x801c])[0] - 0x600000; a = T + struct.unpack('>H', d[T + 2 + 2 * which:T + 4 + 2 * which])[0] + 2; o = []
    while True:
        b = d[a]; a += 1; k, n = b >> 4 & 7, b & 15
        if b < 0x80: o.append(b << 8 | d[a]); a += 1
        elif k == 0:
            if n == 15: n = d[a]; a += 1
            o += [0] * (n + 1)
        elif k == 1: o.append(n)
        elif k == 2: o.append(0x1000 | n << 8)
        elif k == 3: o.append(0x2000 | n)
        elif k == 4:
            o += [0x2000, (1, 2, 0x11, 0x12)[n & 3]]
            if not n & 8: o.append(d[a] << 8); a += 1
        elif k == 5: o.append(struct.unpack('>H', d[0x392 + 2 * n:0x394 + 2 * n])[0])
        elif k == 6: o.append(d[a] << 8 | d[a + 1]); a += 2
        else: return o
ALL = Unpacked(int(os.environ.get('WHICH', '0')))
COEF = ALL[:64]; LOOSE = []; MADRS = ALL[64:96]; P = ALL[0x80:] # (from 700 on: the numbers it multiplies by and its addresses, then at 800 the program)
if os.environ.get('WHICH') == '1': # (the second one's program leaves these open: the 68000 fills them in from a table, and the last two are how loud it is)
    T = struct.unpack('>49H', d[0xfabe:0xfabe + 98]); COEF[10:21] = T[:11]; COEF[24:62] = T[11:49]; LOOSE = [62, 63]
while len(P) & 3: P.append(0)
STEPS = len(P) // 4
while STEPS and not any(P[4 * STEPS - 4:4 * STEPS]): STEPS -= 1
FULL = 1 << 23
def Translate(built):
    o = []; live = {}; mems = {}; coefs = set(); addrs = set(); wrote_t = {}; efs = set(); most = {'0': 0, 'mem0': FULL} # (most: how far from nought it can be)
    s = {'n': 0}; acc = '0'; mem = 'mem0'
    def new(e, far=1 << 31):
        if built and e in most: return e # (the same thing under another name)
        s['n'] += 1; v = 'v%d' % s['n']; o.append('int %s = %s;' % (v, e)); most[v] = far; return v
    def temp(i):
        i &= 127
        if i not in live: live[i] = new('l[%d]' % i, FULL)
        return live[i]
    def Mul(x, k): # -> what, how far
        if not built: return 'Mul(%s, c%d)' % (x, k), 1 << 31
        if k in LOOSE: return 'Mul(%s, c%d)' % (x, k), 1 << 31
        c = COEF[k] & 0xffff; c = (c - 65536 if c & 0x8000 else c) >> 3; far = math.ceil(most[x] * abs(c) / 4096) + 1
        if not c or x == '0': return '0', 0
        if c in (2048, 1024, 512, 256): return '(%s >> %d)' % (x, 12 - c.bit_length() + 1), far
        if c in (-2048, -1024): return '(-%s >> %d)' % (x, 12 - (-c).bit_length() + 1), far
        if c == 4095: return '(%s + (-%s >> 12))' % (x, x), far
        if c == -4095: return '((%s >> 12) - %s)' % (x, x), far
        return 'Mul(%s, %d)' % (x, c << 12), far
    for st in range(STEPS):
        a, b, c, e = P[st * 4:st * 4 + 4]
        if c & 0x80c8: sys.exit('effects step %d: something this translator does not know' % st)
        ira = b >> 6 & 63; ysel = b >> 13 & 3
        if ira >= 50 or ysel > 1: sys.exit('effects step %d: something this translator does not know' % st)
        def inp():
            if ira >= 48: return '0' # (what comes in from outside: nothing is plugged in)
            if ira >= 32: return 'S24(x[%d][k] << 4)' % (ira - 32)
            if ira in mems: return mems[ira]
            return 'S24(m[%d])' % ira
        usein = ysel == 1 and b & 0x8000
        before = new(inp(), FULL) if usein else None
        if b & 0x20: mems[b & 31] = mem; before = (new('S24(%s)' % mem, FULL) if not built or most[mem] > FULL else mem) if usein and ira == (b & 31) else before
        if ysel == 1: coefs.add(e >> 9 & 63)
        prod, pfar = Mul(before if usein else temp(a >> 8), e >> 9 & 63) if ysel == 1 else ('0', 0)
        base = '0' if c & 2 else acc if c & 1 else temp(a >> 8)
        bfar = most.get(base, 1 << 31)
        if c & 4 and base != '0': base = 'Neg(%s)' % base
        sh = c >> 4 & 3
        sd = None
        if a & 0x80 or (c & 0x4000 and st & 1) or c & 0x1000:
            f = most[acc]
            if acc == '0': sd = '0'
            elif built and sh in (0, 3) and f <= FULL - 1: sd = acc
            elif built and sh in (1, 2) and 2 * f <= FULL - 1: sd = new('%s * 2' % acc, 2 * f)
            else: sd = new(['Clamp24(%s)', 'Clamp24(Add(%s, %s))', 'S24(Add(%s, %s))', 'S24(%s)'][sh] % ((acc, acc) if sh in (1, 2) else acc), FULL)
        acc = '0' if prod == '0' and base == '0' else new(prod, pfar) if base == '0' else new(base, bfar) if prod == '0' else new('Add(%s, %s)' % (prod, base), min(1 << 31, pfar + bfar))
        if a & 0x80: live[a & 127] = sd; wrote_t[a & 127] = sd
        if c & 0x6000 and st & 1:
            r = e >> 2 & 31; addrs.add(r)
            q = 'w[(%d + dec) & %d]' % ((MADRS[r] + (e & 1)) & 0xffff, 0x7fff) if built else 'w[((a%d + dec%s) & mask) + rbp]' % (r, ' + 1' if e & 1 else '')
            if c & 0x2000: mem = new(('S24(%s << 8)' if e & 0x8000 else 'Unpack(%s)') % ('Rd(%s)' % q), FULL)
            if c & 0x4000: o.append('Wr(%s, %s);' % (q, '(u16)(%s >> 8)' % sd if e & 0x8000 else 'Pack(%s)' % sd))
        if c & 0x1000: i = c >> 8 & 15; o.append('ef[%d]%s= %s >> 8;' % (i, '+' if i in efs else '', sd)); efs.add(i)
    head = 'int n, int *t, int *m, const int *const *x, const u16 *coef, const u16 *madrs, u8 *ram, u32 rbp, u32 mask, u32 dec, int *const *out) {'
    begin = ['    int mem0 = 0; int ef[16];', '    static int line[128 + 1024]; int *__restrict l = line + n; // (its 128 places move on by one a sample: laid out straight)', '    for (int i = 0; i < 128; i++) l[i] = t[(i + dec) & 127];']
    keep = ['m[%d] = %s;' % i for i in mems.items()]
    body = ['        ' + l for l in o] + ['        l[%d] = %s;' % i for i in wrote_t.items()]
    outs = ['        out[%d][k] = (s16)ef[%d];' % (i, i) for i in sorted(efs)]
    end = ['    }', '    for (int i = 0; i < 128; i++) t[(i + dec) & 127] = l[i];', '}']
    if built and not any('m[' in l and 'mem0' not in l for l in o): keep = ['if (k == n - 1) { ' + ' '.join(keep) + ' } // (nobody reads them in between)']
    if not built:
        out = ['static __attribute__((noinline)) void DspAny(' + head, '    u16 *w = (u16 *)ram;'] + begin + ['    const int c%d = Coef(coef[%d]);' % (i, i) for i in sorted(coefs)] + ['    const u32 a%d = madrs[%d];' % (i, i) for i in sorted(addrs)]
    else:
        out = ['static const u16 kCoef[64] = {%s}, kMadrs[32] = {%s};' % (', '.join(map(str, COEF)), ', '.join(map(str, MADRS))), 'void DspRun(' + head,
               '    if (mask != 0x7fff || memcmp(coef, kCoef, %d) ||' % (2 * (64 - len(LOOSE))) + ' memcmp(madrs, kMadrs, sizeof kMadrs)) return DspAny(n, t, m, x, coef, madrs, ram, rbp, mask, dec, out);', '    u16 *__restrict w = (u16 *)ram + rbp;'] + ['    const int c%d = Coef(coef[%d]);' % (i, i) for i in LOOSE] + begin
    print('effects%s: %d steps, %d kept' % (' (numbers built in)' if built else '', STEPS, len(o)))
    return out + ['    for (int k = 0; k < n; k++, dec--, l--) {'] + body + ['        ' + l for l in keep] + outs + end, efs
any_, efs = Translate(False); one, _ = Translate(True)
out = ['// made by tools/recomp_dsp.py from your own copy of the game: not to be passed on', '#include "%s"' % (sys.argv[3] if len(sys.argv) > 3 else 'lw_dsp.h'), 'extern const u16 kDspSteps = %d, kDspProg[%d] = {%s};' % (STEPS, STEPS * 4, ', '.join(map(str, P[:STEPS * 4]))),
 'extern const u16 kDspOuts = 0x%x;' % sum(1 << i for i in efs)] + any_ + one + ['']
text = '\n'.join(out)
if os.environ.get('WHICH') == '1': # (the second of its two programs: names of its own)
    for k in ('kDspSteps', 'kDspProg', 'kDspOuts', 'DspRun'): text = text.replace(k, k + '2')
open(sys.argv[2], 'w').write(text)
