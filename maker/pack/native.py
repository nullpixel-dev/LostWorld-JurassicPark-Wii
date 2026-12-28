# SPDX-License-Identifier: GPL-3.0-only
# native.py SOURCES: the three small programs that go with the app (the packer, the title picture's, the one that starts it on Windows), for every
# system, with the same compiler the app has in it
import os, platform, shutil, struct, subprocess, sys, zipfile
sys.argv, src = [sys.argv[0], ''], sys.argv[1]; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import assemble as a
here = {'Darwin': 'Mac Apple silicon' if platform.machine() == 'arm64' else 'Mac Intel'}.get(platform.system(), 'Linux'); _, _, url, sum_, _, _ = a.SETS[here]
z = a.J('tmp', 'zig'); exe = os.path.join(z, 'ziglang', 'zig')
if not os.path.exists(exe):
    with zipfile.ZipFile(a.get(url, sum_)) as w: w.extractall(z)
    os.chmod(exe, 0o755)
env = {**os.environ, 'ZIG_GLOBAL_CACHE_DIR': a.J('tmp', 'zigcache'), 'ZIG_LOCAL_CACHE_DIR': a.J('tmp', 'zigcache')}; run = lambda *c: subprocess.run(c, check=True, env=env)
m3 = open(os.path.join(src, 'machine', 'lostwsga', 'm3.cpp'), encoding='utf-8').read(); old = 'while (c.ic > 0) { const u32 n = FnAt(pc); if (!n || pc & 3) { Missing(c, pc); break; } pc = g_fns[n](c, pc); }'; assert m3.count(old) == 1
board = a.J('tmp', 'm3_interp.cpp'); open(board, 'w', encoding='utf-8').write(m3.replace(old, 'while (c.ic > 0 && !M.missing) pc = Interp(c, pc);').replace('#include "ppc.h"', '#include "ppc.h"\n#include "interp.h"')) # (an interpreter in place of the translated routines)
S = os.path.join(src, 'machine', 'lostwsga')
for target, end in (('x86_64-windows-gnu', '.exe'), ('x86_64-macos.11.0', '-mac64'), ('aarch64-macos.11.0', '-macarm'), ('x86_64-linux-musl', '-lin')):
    print('  for', target, flush=True)
    run(exe, 'c++', '-target', target, '-O2', '-s', '-std=c++17', '-w', os.path.join(src, 'tools', 'pack_lostwsga.cpp'), '-o', a.J('pack', 'pack' + end))
    run(exe, 'c++', '-target', target, '-O2', '-s', '-std=c++20', '-w', '-fno-strict-aliasing', '-ffp-contract=off', '-fno-sanitize=all', '-I' + a.J('grab'), '-I' + S, a.J('grab', 'grab.cpp'), a.J('grab', 'interp.cpp'), board, os.path.join(S, 'r3d.cpp'), '-o', a.J('pack', 'grab' + end))
s = a.J('pack', 'start_win.exe'); run(exe, 'cc', '-target', 'x86_64-windows-gnu', '-O2', '-s', '-municode', a.J('pack', 'start_win.c'), '-o', s)
b = bytearray(open(s, 'rb').read()); k = struct.unpack('<I', b[60:64])[0] + 24 + 68; b[k:k + 2] = struct.pack('<H', 2); open(s, 'wb').write(b) # (a window's program: no console)
shutil.rmtree(z); shutil.rmtree(a.J('tmp', 'zigcache'), ignore_errors=True)
