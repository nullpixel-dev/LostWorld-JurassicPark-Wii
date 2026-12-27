#!/usr/bin/env python3
"""Translate The Lost World's PowerPC 603e program (your own ROMs) to C++.
usage: recomp_ppc_lostwsga.py crom.bin lostwsga.map outdir        SPDX: GPL-3.0-only
The program ROM's start-up code copies the game to RAM and goes there: both are translated, each at the address it runs at."""
import sys, struct
from collections import deque, defaultdict
crom = open(sys.argv[1], 'rb').read(); RAMTOP = 0x19c000 + 0x1b48 * 4 + 16; ram = bytearray(RAMTOP + 64)
a = 0x100058
while True: # (its table: where from, where to, how many words; the copying steps before it moves)
    s, d, n = struct.unpack_from('>3I', crom, a)
    if not s: break
    s = (s + 4) - 0xffe00000; d = (d + 4) & 0xffffffff; ram[d:d + 4 * n] = crom[s:s + 4 * n]; a += 16
CODE = [(0x0, 0x11f000), (0xfff00100, 0xfff01500)] # (replaced from the map: `code from to`)
entries, idle, notcode = set(), set(), set()
for l in open(sys.argv[2]):
    p = l.split()
    if not p or p[0][0] == '#': continue
    if p[0] == 'entry': entries.add(int(p[1], 16))
    elif p[0] == 'idle': idle.add(int(p[1], 16))   # (a branch back that waits for time to pass)
    elif p[0] == 'not': notcode.add(int(p[1], 16))
    elif p[0] == 'code': CODE[0] = (int(p[1], 16), int(p[2], 16))
    elif p[0] == 'patch': # (an instruction exchanged: where, what must be there, what is to be)
        k, was, new = int(p[1], 16), int(p[2], 16), int(p[3], 16)
        if struct.unpack_from('>I', ram, k)[0] != was: sys.exit(f'{sys.argv[2]}: {k:x} is not what it should be')
        struct.pack_into('>I', ram, k, new)
def held(a): return not a & 3 and any(lo <= a < hi for lo, hi in CODE)
def W(a):
    if a < RAMTOP: return struct.unpack_from('>I', ram, a)[0]
    return struct.unpack_from('>I', crom, a - 0xffe00000)[0] if a >= 0xffe00000 else 0
def sx(v, n): v &= (1 << n) - 1; return v - (1 << n) if v >> (n - 1) else v
X31 = {0, 4, 8, 10, 11, 19, 20, 23, 24, 26, 28, 32, 40, 54, 55, 60, 75, 83, 86, 87, 104, 119, 124, 136, 138, 144, 146, 150, 151, 183, 200, 202, 210, 215, 232, 234, 235, 242, 246, 247, 266, 278, 279, 284, 306, 311, 316, 339, 343, 371, 375, 407, 412, 439, 444, 459, 467, 470, 476, 491, 512, 533, 534, 535, 536, 566, 567, 595, 597, 598, 599, 631, 659, 661, 662, 663, 695, 725, 727, 758, 759, 790, 792, 824, 854, 918, 922, 954, 978, 982, 983, 1010, 1014}
class I: pass
def dec(a):
    i = I(); i.a = a; i.w = w = W(a); i.o = o = w >> 26; i.k = 'n'; i.t = None; i.lk = w & 1; x = w >> 1 & 0x3ff; i.x = x
    if o == 18: i.t = ((0 if w & 2 else a) + sx(w & 0x3fffffc, 26)) & 0xffffffff; i.k = 'call' if i.lk else 'jump'
    elif o == 16:
        i.t = ((0 if w & 2 else a) + sx(w & 0xfffc, 16)) & 0xffffffff; i.k = 'br'; i.always = (w >> 21 & 0x14) == 0x14
        if i.lk: i.k = 'ccall'
        elif i.always: i.k = 'jump'
    elif o == 19:
        if x == 16: i.k = 'blr'
        elif x == 528: i.k = 'bctr'
        elif x == 50: i.k = 'rfi'
        elif x in (0, 33, 129, 150, 193, 225, 257, 289, 417, 449): pass
        else: i.k = 'bad'
        if i.k in ('blr', 'bctr'): i.always = (w >> 21 & 0x14) == 0x14
    elif o == 17: i.k = 'bad'
    elif o == 31: i.k = 'n' if (x in X31 or (x & 0x1ff) in (8, 10, 11, 40, 75, 104, 136, 138, 200, 202, 232, 234, 235, 266, 459, 491)) else 'bad'
    elif o == 59: i.k = 'n' if (x & 31) in (18, 20, 21, 24, 25, 28, 29, 30, 31) else 'bad'
    elif o == 63: i.k = 'n' if (x & 31) in (18, 20, 21, 23, 25, 26, 28, 29, 30, 31) or x in (0, 12, 14, 15, 32, 38, 40, 64, 70, 72, 134, 136, 264, 583, 711) else 'bad'
    elif o in (3, 7, 8, 10, 11, 12, 13, 14, 15, 20, 21, 23, 24, 25, 26, 27, 28, 29) or 32 <= o <= 55: pass
    else: i.k = 'bad'
    if o == 0: i.k = 'bad'
    return i
ins, roots, jt = {}, set(), {}
def falls(i): return i.k == 'n' or i.k in ('br', 'call', 'ccall') or (i.k in ('blr', 'bctr') and (not i.always or i.lk))
def succ(i):
    s = [i.a + 4] if falls(i) else []
    if i.k in ('br', 'jump') and held(i.t): s.append(i.t)
    s += jt.get(i.a, [])
    return s
q = deque()
def push(a):
    if held(a) and a not in ins and a not in notcode: q.append(a)
def root(a):
    if held(a) and a not in notcode: roots.add(a); push(a)
def sound(a, most=4000): # good instructions on every way from here
    seen, w = set(), [a]
    while w:
        x = w.pop()
        if x in seen or x in ins: continue
        if not held(x): return False
        i = dec(x)
        if i.k == 'bad' or (i.k in ('br', 'jump', 'call', 'ccall') and not held(i.t)): return False
        seen.add(x)
        if len(seen) > most: return True
        w += succ(i)
    return True
const = {}
def table(b): # `bctr`: what was the table? the last constants put together before it
    r, base = {}, None
    lo = max(CODE[0][0], b - 4 * 24) if b < 0x800000 else b - 96
    cand = []
    for x in range(lo, b, 4):
        w = W(x); o = w >> 26; d, s, im = w >> 21 & 31, w >> 16 & 31, w & 0xffff
        if o == 15 and s == 0: r[d] = im << 16
        elif o == 14 and s in r: v = (r[s] + sx(im, 16)) & 0xffffffff; r[d] = v; cand.append(v)
        elif o == 24 and d in r: r[s] = r[d] | im; cand.append(r[s])
        elif o == 32 and s in r: cand.append((r[s] + sx(im, 16)) & 0xffffffff)
        elif o in (14, 15): r.pop(d, None)
    best = []
    n = None
    for x in range(b - 4, lo, -4): # (how many: cmplwi before)
        w = W(x)
        if w >> 26 == 10: n = (w & 0xffff) + 1; break
    src = next((W(x) >> 21 & 31 for x in range(b - 4, lo, -4) if W(x) & 0xfc1fffff == 0x7c0903a6), None) # (what goes into the count register: a sum, then the table holds distances)
    how = next((W(x) for x in range(b - 8, lo, -4) if src is not None and ((W(x) >> 26 == 31 and W(x) >> 21 & 31 == src) or (W(x) >> 26 == 32 and W(x) >> 21 & 31 == src))), 0)
    forms = (1,) if how >> 26 == 31 and how >> 1 & 0x3ff == 266 else (0,)
    for t in cand:
        if t & 3 or t >= RAMTOP: continue
        for form in forms:
            L = []; k = t
            while k + 4 <= RAMTOP and len(L) < (n or 256):
                v = W(k); v = (t + sx(v, 32)) & 0xffffffff if form else v
                if not held(v) or (k in ins) or dec(v).k == 'bad' or abs(v - b) > 0x20000: break
                if form and v == t: break
                L.append(v); k += 4
            if len(L) > len(best): best = L
    return best
def follow():
    while q:
        a = q.popleft()
        if a in ins: continue
        i = ins[a] = dec(a)
        if i.k in ('call', 'ccall') and held(i.t): root(i.t)
        if i.k == 'bctr' and not i.lk:
            t = table(a)
            if t: jt[a] = sorted(set(t))
        for s in succ(i): push(s)
root(0xfff00100); root(0)
for v in range(0x100, 0x1500, 0x100): root(v) if dec(v).k != 'bad' else None
for a in sorted(entries): root(a)
follow()
def consts(): # places put together in registers, and words of the data, that are good code beginning as routines do
    n = 0
    def begins(t): w = W(t); return w >> 16 == 0x9421 or w == 0x7c0802a6 or (W(t - 4) in (0x4e800020, 0x60000000, 0x4c000064, 0) and w != 0) or (W(t - 4) >> 26 == 18 and not W(t - 4) & 1)
    for a in sorted(ins):
        w = W(a)
        if w >> 26 == 15 and not w >> 16 & 31:
            d = w >> 21 & 31; hi = (w & 0xffff) << 16
            for x in range(a + 4, a + 64, 4):
                v = W(x); o = v >> 26
                if o in (14, 24) and (v >> (16 if o == 14 else 21) & 31) == d:
                    t = (hi + sx(v & 0xffff, 16)) & 0xffffffff if o == 14 else hi | v & 0xffff
                    if held(t) and t not in roots and dec(t).k != 'bad' and (t in ins or (begins(t) and sound(t))): root(t); n += 1; follow()
    for k in range(0, RAMTOP - 4, 4):
        t = W(k)
        if t >= 0x600 and t < 0x800000 and held(t) and k not in ins and t not in roots and (t in ins and begins(t) or (t not in ins and begins(t) and sound(t))): root(t); n += 1; follow()
    for a in range(0x600, CODE[0][1], 4): # (a routine's first instruction: room on the stack)
        if a not in ins and W(a) >> 16 == 0x9421 and W(a) & 0x8000 and sound(a): root(a); n += 1; follow()
    return n
for lap in range(8):
    n = consts()
    if not n: break
owner, fns = {}, []
def make(e):
    if e not in ins or e in owner: return
    n = len(fns); body = []; w = deque([e])
    while w:
        a = w.popleft()
        if a not in ins or a in owner or (a in roots and a != e): continue
        owner[a] = n; body.append(a); w.extend(succ(ins[a]))
    fns.append((e, sorted(body)))
for e in sorted(roots): make(e)
for a in sorted(ins): make(a)
lead = {e for e, _ in fns}
for i in ins.values():
    if i.k in ('br', 'jump') and i.t in ins: lead.add(i.t)
    if i.k in ('call', 'ccall') or (i.k in ('blr', 'bctr') and i.lk): lead.add(i.a + 4)
    for t in succ(i):
        if t in owner and owner[t] != owner[i.a]: lead.add(t)
    for t in jt.get(i.a, ()): lead.add(t)
    if i.o == 31 and i.x == 146: lead.add(i.a + 4)                     # (mtmsr: an interrupt may come after it)
# ---- C++ ----
def mask(mb, me): return (0xffffffff >> mb) & (0xffffffff << (31 - me) & 0xffffffff) if mb <= me else ((0xffffffff >> mb) | (0xffffffff << (31 - me))) & 0xffffffff
def body(i):
    w, o, x = i.w, i.o, i.x; D, A, B, C = w >> 21 & 31, w >> 16 & 31, w >> 11 & 31, w >> 6 & 31; rc = w & 1
    d, a, b = f'r[{D}]', f'r[{A}]', f'r[{B}]'; im = sx(w & 0xffff, 16); ui = w & 0xffff; a0 = a if A else '0u'
    ea = f'({a} + {im & 0xffffffff:#x}u)' if A and im else a if A else f'{im & 0xffffffff:#x}u'; ex = f'({a} + {b})' if A else b
    CR0 = lambda r: f' c.cr[0] = CmpS({r}, 0);' if rc else ''
    fd, fa, fb, fc = f'f[{D}]', f'f[{A}]', f'f[{B}]', f'f[{C}]'; CR1 = ' CrF(c);' if rc and o in (59, 63) and x != 0 and x != 32 else ''
    if o == 14: return f'{d} = {ea};'
    if o == 15: return f'{d} = {(a + " + ") if A else ""}{ui << 16:#x}u;'
    if o == 7: return f'{d} = {a} * {im & 0xffffffff:#x}u;'
    if o == 8: return f'{{ const u32 v = {a}; {d} = {im & 0xffffffff:#x}u - v; c.ca = {im & 0xffffffff:#x}u >= v; }}'
    if o in (12, 13): return f'{{ const u32 v = {a}; {d} = v + {im & 0xffffffff:#x}u; c.ca = {d} < v;{f" c.cr[0] = CmpS({d}, 0);" if o == 13 else ""} }}' if im else f'{d} = {a}; c.ca = 0;' + (f' c.cr[0] = CmpS({d}, 0);' if o == 13 else '')
    if o == 10: return f'c.cr[{D >> 2}] = CmpU({a}, {ui:#x}u);'
    if o == 11: return f'c.cr[{D >> 2}] = CmpS({a}, {im});'
    if o == 24: return f'{a} = {d} | {ui:#x}u;' if w != 0x60000000 else ''
    if o == 25: return f'{a} = {d} | {ui << 16:#x}u;'
    if o == 26: return f'{a} = {d} ^ {ui:#x}u;'
    if o == 27: return f'{a} = {d} ^ {ui << 16:#x}u;'
    if o == 28: return f'{a} = {d} & {ui:#x}u; c.cr[0] = CmpS({a}, 0);'
    if o == 29: return f'{a} = {d} & {ui << 16:#x}u; c.cr[0] = CmpS({a}, 0);'
    if o in (20, 21, 23):
        m = mask(C, w >> 1 & 31); sh = f'Rotl({d}, {B})' if o != 23 else f'Rotl({d}, {b} & 31)'
        if o != 23 and not B: sh = d
        if o == 20: return f'{a} = ({sh} & {m:#x}u) | ({a} & {m ^ 0xffffffff:#x}u);' + CR0(a)
        if o == 21 and B and m == (0xffffffff << B) & 0xffffffff: return f'{a} = {d} << {B};' + CR0(a)
        if o == 21 and B and m == 0xffffffff >> (32 - B): return f'{a} = {d} >> {32 - B};' + CR0(a)
        return f'{a} = {sh} & {m:#x}u;' + CR0(a)
    if 32 <= o <= 47:
        L = {32: ('R32', 0), 34: ('R8', 0), 40: ('R16', 0), 42: ('(u32)(s16)R16', 0), 36: ('W32', 1), 38: ('W8', 1), 44: ('W16', 1)}
        if o == 46: return f'Lmw(c, {ea}, {D});'
        if o == 47: return f'Stmw(c, {ea}, {D});'
        f, st = L[o & ~1]; u = o & 1
        if u: return f'{{ const u32 x = {ea}; ' + (f'{f}(x, {d}); {a} = x;' if st else f'{d} = {f}(x);' + (f' {a} = x;' if A != D else '')) + ' }'
        return f'{f}({ea}, {d});' if st else f'{d} = {f}({ea});'
    if 48 <= o <= 55:
        E = 'x' if o & 1 else ea; s = {48: f'{fd} = Lfs({E});', 50: f'{fd} = Lfd({E});', 52: f'Stfs({E}, {fd});', 54: f'Stfd({E}, {fd});'}[o & ~1]
        return f'{{ const u32 x = {ea}; {s} {a} = x; }}' if o & 1 else s
    if o == 3: return f'if (Trap({D}, {a}, {im & 0xffffffff:#x}u)) return Missing(c, {i.a:#x}u);'
    if o == 19:
        if x == 0: return f'c.cr[{D >> 2}] = c.cr[{A >> 2}];'
        if x == 150: return ''
        bt = lambda n: f'(c.cr[{n >> 2}] >> {3 - (n & 3)} & 1)'
        e = {257: f'{bt(A)} & {bt(B)}', 449: f'{bt(A)} | {bt(B)}', 193: f'{bt(A)} ^ {bt(B)}', 33: f'!({bt(A)} | {bt(B)})', 225: f'!({bt(A)} & {bt(B)})', 289: f'!({bt(A)} ^ {bt(B)})', 129: f'{bt(A)} & !{bt(B)}', 417: f'{bt(A)} | !{bt(B)}'}[x]
        return f'{{ const u32 v = {e}; c.cr[{D >> 2}] = (c.cr[{D >> 2}] & {15 ^ 8 >> (D & 3)}) | v << {3 - (D & 3)}; }}'
    if o == 31:
        y = x & 0x1ff if x not in X31 else x # (with overflow noted: nobody looks)
        S = {0: f'c.cr[{D >> 2}] = CmpS({a}, {b});', 32: f'c.cr[{D >> 2}] = CmpU({a}, {b});', 4: f'if (Trap({D}, {a}, {b})) return Missing(c, {i.a:#x}u);',
             19: f'{d} = GetCr(c);', 83: f'{d} = c.msr;', 144: f'SetCr(c, {d}, {w >> 12 & 255:#x});', 512: f'c.cr[{D >> 2}] = c.ca << 1; c.ca = 0;',
             54: '', 86: '', 278: '', 246: '', 470: '', 982: '', 598: '', 854: '', 306: '', 566: '', 978: '', 1010: '', 758: '',
             1014: f'Dcbz({ex});', 210: f'c.sr[{A & 15}] = {d};', 242: '', 595: f'{d} = c.sr[{A & 15}];', 659: f'{d} = 0;'}
        if y in S: return S[y]
        if y == 146: return f'c.msr = {d}; c.ic -= CheckLater(c);'
        if y in (339, 371): return f'{d} = GetSpr(c, {(w >> 16 & 31) | (w >> 6 & 0x3e0)});'
        if y == 467:
            n = (w >> 16 & 31) | (w >> 6 & 0x3e0); return f'c.lr = {d};' if n == 8 else f'c.ctr = {d};' if n == 9 else f'SetSpr(c, {n}, {d});'
        AR = {266: f'{d} = {a} + {b};', 40: f'{d} = {b} - {a};', 235: f'{d} = {a} * {b};', 104: f'{d} = 0u - {a};', 75: f'{d} = (u32)((s64)(s32){a} * (s32){b} >> 32);', 11: f'{d} = (u32)((u64){a} * {b} >> 32);',
              459: f'{d} = {b} ? {a} / {b} : 0;', 491: f'{d} = DivS({a}, {b});', 10: f'{{ const u32 v = {a}; {d} = v + {b}; c.ca = {d} < v; }}', 8: f'{{ const u32 v = {a}, u = {b}; {d} = u - v; c.ca = u >= v; }}',
              138: f'{{ const u64 v = (u64){a} + {b} + c.ca; {d} = (u32)v; c.ca = v >> 32; }}', 136: f'{{ const u64 v = (u64)(u32)~{a} + {b} + c.ca; {d} = (u32)v; c.ca = v >> 32; }}',
              202: f'{{ const u64 v = (u64){a} + c.ca; {d} = (u32)v; c.ca = v >> 32; }}', 234: f'{{ const u64 v = (u64){a} + 0xffffffffu + c.ca; {d} = (u32)v; c.ca = v >> 32; }}',
              200: f'{{ const u64 v = (u64)(u32)~{a} + c.ca; {d} = (u32)v; c.ca = v >> 32; }}', 232: f'{{ const u64 v = (u64)(u32)~{a} + 0xffffffffu + c.ca; {d} = (u32)v; c.ca = v >> 32; }}'}
        if y == 266 and A == B: pass
        if y in AR: return AR[y] + CR0(d)
        LG = {28: f'{d} & {b}', 60: f'{d} & ~{b}', 124: f'~({d} | {b})', 284: f'~({d} ^ {b})', 316: f'{d} ^ {b}', 412: f'{d} | ~{b}', 444: f'{d} | {b}' if D != B else d, 476: f'~({d} & {b})',
              26: f'Clz({d})', 922: f'(u32)(s16){d}', 954: f'(u32)(s8){d}', 24: f'{b} & 32 ? 0 : {d} << ({b} & 31)', 536: f'{b} & 32 ? 0 : {d} >> ({b} & 31)'}
        if y in LG: return f'{a} = {LG[y]};' + CR0(a)
        if y == 824: return f'{{ const s32 v = (s32){d}; {a} = (u32)(v >> {B}); c.ca = v < 0 && v & {(1 << B) - 1:#x}; }}' + CR0(a)
        if y == 792: return f'{{ const s32 v = (s32){d}; const u32 n = {b} & 63; {a} = (u32)(v >> (n > 31 ? 31 : n)); c.ca = v < 0 && (n > 31 || v & ((1u << n) - 1)); }}' + CR0(a)
        LD = {23: 'R32', 87: 'R8', 279: 'R16', 343: '(u32)(s16)R16', 20: 'R32', 534: 'RB32', 790: 'RB16'}; ST = {151: 'W32', 215: 'W8', 407: 'W16', 662: 'WB32', 918: 'WB16'}
        LU = {55: 'R32', 119: 'R8', 311: 'R16', 375: '(u32)(s16)R16'}; SU = {183: 'W32', 247: 'W8'}
        if y == 439: return f'{{ const u32 x = {ex}; W16(x, {d}); {a} = x; }}'
        if y in LD: return f'{d} = {LD[y]}({ex});'
        if y in ST: return f'{ST[y]}({ex}, {d});'
        if y == 150: return f'W32({ex}, {d}); c.cr[0] = 2;'
        if y in LU: return f'{{ const u32 x = {ex}; {d} = {LU[y]}(x);' + (f' {a} = x;' if A != D else '') + ' }'
        if y in SU: return f'{{ const u32 x = {ex}; {SU[y]}(x, {d}); {a} = x; }}'
        F = {535: f'{fd} = Lfs(x);', 567: f'{fd} = Lfs(x); {a} = x;', 599: f'{fd} = Lfd(x);', 631: f'{fd} = Lfd(x); {a} = x;', 663: f'Stfs(x, {fd});', 695: f'Stfs(x, {fd}); {a} = x;', 727: f'Stfd(x, {fd});', 759: f'Stfd(x, {fd}); {a} = x;', 983: f'Stfiw(x, {fd});'}
        if y in F: return f'{{ const u32 x = {ex}; {F[y]} }}'
        if y in (597, 725, 533, 661): return f'Lsw{"i" if y in (597, 725) else "x"}(c, {ex if y in (533, 661) else a0}, {D}, {B if y in (597, 725) else 0}, {int(y in (725, 661))});'
        return f'return Missing(c, {i.a:#x}u);'
    if o == 59:
        y = x & 31
        return {18: f'{fd} = Sgl({fa} / {fb});', 20: f'{fd} = Sgl({fa} - {fb});', 21: f'{fd} = Sgl({fa} + {fb});', 24: f'{fd} = Fres({fb});', 25: f'{fd} = Sgl({fa} * {fc});',
                28: f'{fd} = Msub({fa}, {fc}, {fb});', 29: f'{fd} = Madd({fa}, {fc}, {fb});', 30: f'{fd} = -Msub({fa}, {fc}, {fb});', 31: f'{fd} = -Madd({fa}, {fc}, {fb});'}[y] + CR1
    if o == 63:
        y = x & 31
        if x == 0 or x == 32: return f'c.cr[{D >> 2}] = CmpF({fa}, {fb});'
        X = {12: f'{fd} = (double)(float){fb};', 14: f'{fd} = FromInt(ToInt(c, {fb}));', 15: f'{fd} = FromInt(ToIntZ({fb}));', 40: f'{fd} = -{fb};', 72: f'{fd} = {fb};', 136: f'{fd} = -std::fabs({fb});', 264: f'{fd} = std::fabs({fb});',
             583: f'{fd} = FromInt(c.fpscr);', 711: f'SetFpscr(c, {fb}, {w >> 17 & 255:#x});', 38: f'c.fpscr |= {0x80000000 >> D:#x}u;', 70: f'c.fpscr &= ~{0x80000000 >> D:#x}u;', 134: f'c.fpscr = (c.fpscr & ~{0xf << (28 - (D >> 2) * 4):#x}u) | {(w >> 12 & 15) << (28 - (D >> 2) * 4):#x}u;', 64: f'c.cr[{D >> 2}] = c.fpscr >> {28 - (A >> 2) * 4} & 15;'}
        if x in X: return X[x] + CR1
        return {18: f'{fd} = {fa} / {fb};', 20: f'{fd} = {fa} - {fb};', 21: f'{fd} = {fa} + {fb};', 25: f'{fd} = {fa} * {fc};', 23: f'{fd} = {fa} >= 0 ? {fc} : {fb};', 26: f'{fd} = Frsqrte({fb});',
                28: f'{fd} = __builtin_fma({fa}, {fc}, -{fb});', 29: f'{fd} = __builtin_fma({fa}, {fc}, {fb});', 30: f'{fd} = -__builtin_fma({fa}, {fc}, -{fb});', 31: f'{fd} = -__builtin_fma({fa}, {fc}, {fb});'}[y] + CR1
def cond(i):
    bo, bi = i.w >> 21 & 31, i.w >> 16 & 31; pre = ''; t = []
    if not bo & 4: pre = 'c.ctr--; '; t.append('c.ctr == 0' if bo & 2 else 'c.ctr != 0')
    if not bo & 16: t.append(('' if bo & 8 else '!') + f'(c.cr[{bi >> 2}] & {8 >> (bi & 3)})')
    return pre, ' && '.join(t)
NP = 12; out = sys.argv[3]; files = [open(f'{out}/lw_{i:02d}.cpp', 'w') for i in range(NP)]
hot = {int(l, 16) for l in open(sys.argv[4]) if l[0] != '#'} if len(sys.argv) > 4 else set(); fast = open(f'{out}/lw_hot.cpp', 'w') # (what takes most of the time has a file of its own)
for f in files + [fast]: f.write('// Made from the player\'s own ROMs: never commit.\n#include "ppc.h"\n#include "lw_fns.h"\n')
total = sum(len(b) for _, b in fns); size = 0
for n, (e, bd) in enumerate(fns):
    f = files[min(NP - 1, size * NP // total)]; size += len(bd); S = set(bd)
    if e in hot: f = fast
    heads = [a for a in bd if a in lead]
    o = [f'\nu32 f{n}(Cpu &c, u32 pc) {{ // {e:08x}\n    u32 *const r = c.r; double *const f = c.f; (void)r, (void)f;\n']
    if heads != [e]: o.append('    switch (pc) {\n' + ''.join(f'    case {a:#x}u: goto L_{a:x};\n' for a in heads if a != e) + f'    case {e:#x}u: break;\n    default: return Missing(c, pc);\n    }}\n')
    if bd[0] != e: o.append(f'    goto L_{e:x};\n')
    def go(t, frm):
        if t in S: return f'{{ if (c.ic <= 0) return {t:#x}u; goto L_{t:x}; }}' if t <= frm else f'goto L_{t:x};'
        return f'return f{owner[t]}(c, {t:#x}u);' if t in owner and t > frm else f'return {t:#x}u;'
    pend = 0
    for k, a in enumerate(bd):
        i = ins[a]; follows = k + 1 < len(bd) and bd[k + 1] == a + 4
        lab = f'L_{a:x}: ' if a in lead or a == e else ''; st = ''
        if i.k == 'n': st = body(i)
        if k == 0 or a in lead or bd[k - 1] != a - 4 or ins[a - 4].k != 'n': # (a run of instructions: its time at once)
            m = 1
            while a + 4 * m in S and a + 4 * m not in lead and ins[a + 4 * (m - 1)].k == 'n': m += 1
            lab += f'c.ic -= {m}; '
        if i.k == 'bad': st = f'return Missing(c, {a:#x}u);'; follows = True
        elif i.k == 'jump': st = go(i.t, a) if a not in idle else f'{{ if (c.ic > 0) c.ic = 0; return {i.t:#x}u; }}'; follows = True
        elif i.k == 'br':
            p, t = cond(i); st = f'{p}if ({t}) ' + (go(i.t, a) if a not in idle else f'{{ if (c.ic > 0) c.ic = 0; return {i.t:#x}u; }}')
        elif i.k in ('call', 'ccall'):
            st = f'c.lr = {a + 4:#x}u; ' + (f'{{ const u32 p = f{owner[i.t]}(c, {i.t:#x}u); if (p != {a + 4:#x}u) return p; }}' if i.t in owner else f'return {i.t:#x}u;')
            if i.k == 'ccall': p, t = cond(i); st = f'{p}if ({t}) {{ {st} }}'
        elif i.k in ('blr', 'bctr'):
            to = 'c.lr' if i.k == 'blr' else 'c.ctr'
            if i.lk: st = f'{{ const u32 t = {to} & ~3u; c.lr = {a + 4:#x}u; const u32 p = CallTo(c, t); if (p != {a + 4:#x}u) return p; }}'
            elif i.k == 'bctr' and a in jt and i.always: st = f'switch ({to}) {{ ' + ' '.join(f'case {t:#x}u: {go(t, a)}' for t in jt[a]) + f' }} return {to};'
            else: st = f'return {to} & ~3u;'
            if not i.always: p, t = cond(i); st = f'{p}if ({t}) {{ {st} }}'
            else: follows = follows or not i.lk
        elif i.k == 'rfi': st = 'c.msr = c.srr1; c.ic -= CheckLater(c); return c.srr0 & ~3u;'; follows = True
        if not follows and falls(i): st += ' ' + (go(a + 4, a) if a + 4 in owner else f'return {a + 4:#x}u;')
        o.append(f'    {lab}{st or ";"}\n')
    o.append('}\n'); f.write(''.join(o))
open(f'{out}/lw_fns.h', 'w').write('#pragma once\n' + ''.join(f'u32 f{n}(Cpu &, u32);\n' for n in range(len(fns))))
t = open(f'{out}/lw_table.cpp', 'w'); t.write('#include "ppc.h"\n#include "lw_fns.h"\nconst Fn g_fns[] = {0,\n' + ''.join(f'f{n},' + '\n' * (n % 16 == 15) for n in range(len(fns))) + '};\n')
def tab(lo, hi): return [owner[a] + 1 if a in lead and a in owner else 0 for a in range(lo, hi, 4)]
t0 = tab(0, CODE[0][1]); pages = {}; idx = []
for k in range(0, len(t0), 64): p = tuple(t0[k:k + 64] + [0] * (64 - len(t0[k:k + 64]))); idx.append(pages.setdefault(p, len(pages)))
hi = tab(*CODE[1])
t.write(f'const u32 g_ramCode = {CODE[0][1]:#x}u, g_romCode = {CODE[1][0]:#x}u, g_romCodeEnd = {CODE[1][1]:#x}u;\nconst u16 g_fnPage[] = {{{",".join(map(str, idx))}}};\nconst u16 g_fnOf[][64] = {{\n' + ',\n'.join('{' + ','.join(map(str, p)) + '}' for p in pages) + f'}};\nconst u16 g_fnRom[] = {{{",".join(map(str, hi))}}};\n')
print(f'{len(fns)} routines, {len(ins)} instructions, {len(lead)} ways in, {sum(i.k == "bctr" and not i.lk for i in ins.values())} choices ({len(jt)} with their tables), bad {sum(i.k == "bad" for i in ins.values())}')
un = [a for a, i in ins.items() if i.k == 'bctr' and not i.lk and a not in jt]; print('choices without a table:', ' '.join('%x' % a for a in un[:20]))
