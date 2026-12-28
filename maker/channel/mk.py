# SPDX-License-Identifier: GPL-3.0-only
# mk.py WHICH BRLYT BRLAN...: the banner (or icon): black, and the picture on it, which fades in and then breathes a little
import sys, os
H = os.environ['HBC']; sys.path.append(H + '/pywii/Common'); sys.path.append(H + '/pywii/Alameda')
sys.modules['pywii'] = type(sys)('pywii')
from Alameda import *
which = sys.argv[1]; big = which == 'banner'
W, H = (810, 456) if big else (170, 96); w, h = (608, 456) if big else (128, 96)
l = Brlyt(None, None, None); l.Width, l.Height = W, H
for k, (n, t) in enumerate((('black', 'black.tpl'), ('art', which + '_art.tpl'))):
    l.Textures.add(Brlyt.BrlytTexture(t)); l.Materials.add(Brlyt.BrlytMaterial(n)); m = l.Materials[k]
    m.Textures.append((k, 0 if k else 1, 0 if k else 1)); m.TextureCoords.append([0, 0, 0, 1, 1]); m.SthB.append(0x01041e00)
l.RootPane = Pane('RootPane'); l.RootPane.Width, l.RootPane.Height = W, H
b = Picture('background'); b.Material = 0; b.X, b.Y, b.Width, b.Height = 0, 0, W, H
a = Picture('art'); a.Material = 1; a.X, a.Y, a.Width, a.Height = 0, 0, w, h
l.RootPane.Add(b); l.RootPane.Add(a); open(sys.argv[2], 'wb').write(l.Pack())
n = Brlan(); n.Anim.add(Brlan.BrlanAnimSet('art')); s = n.Anim['art']; s.add(Brlan.BrlanAnimClass(Brlan.A_COORD)); s.add(Brlan.BrlanAnimClass(Brlan.A_PARM))
start = 60 if big else 0; end = start + 960
for c in (Brlan.C_MAGX, Brlan.C_MAGY):
    s[Brlan.A_COORD].add(Brlan.BrlanAnim(c)); s[Brlan.A_COORD][c].repsimple(start - 480 if big else 0, end, 3 if big else 2, 1.0, 0, 1.025, 0)
s[Brlan.A_PARM].add(Brlan.BrlanAnim(Brlan.P_ALPHA)); q = s[Brlan.A_PARM][Brlan.P_ALPHA]
if big: q.add(0, 0, 0); q.add(45, 255, 0); q.add(float(end), 255, 0)
else: q.add(0, 255, 0); q.add(float(end), 255, 0)
if big: open(sys.argv[3], 'wb').write(n.Pack(start)); open(sys.argv[4], 'wb').write(n.Pack(start, end))
else: open(sys.argv[3], 'wb').write(n.Pack(end))
