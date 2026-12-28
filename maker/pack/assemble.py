# SPDX-License-Identifier: GPL-3.0-only
# assemble.py here|all: the program with its own Python and compiler for each system. Both are downloaded once (and their sums checked)
import hashlib, os, platform, shutil, subprocess, sys, tarfile, zipfile
TOP = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); J = lambda *a: os.path.join(TOP, *a); NAME = 'Lost World Maker'
PY = 'https://github.com/astral-sh/python-build-standalone/releases/download/20260718/cpython-3.12.13%2B20260718-'; PP = 'https://files.pythonhosted.org/packages/'
# (the Intel Mac's is an older one: dropping files on the window has no library there for the newer Tk)
SETS = { # name: (python, its sum, compiler, its sum, packer)
 'Mac Intel': ('https://github.com/astral-sh/python-build-standalone/releases/download/20250612/cpython-3.12.11%2B20250612-x86_64-apple-darwin-install_only_stripped.tar.gz', '16797cdee1b879ce0f32d9162f2a3af8b91d8ccb663c75ed3afc2384845c24d7', PP + '17/f6/f4dfc8cf0e510980fda251a8edf99823b9446f5d7a2a6a24801e55e09c28/ziglang-0.17.1-py3-none-macosx_13_0_x86_64.whl', '4e0b4b9c02b8d0d220e9948010f860b62ff11d96abb39762eca5fa2ef3f7bc97', 'pack-mac64', 'osx-x64'),
 'Mac Apple silicon': (PY + 'aarch64-apple-darwin-install_only_stripped.tar.gz', '9a1e9e06175c10efd8378b904b07fa21bd791ab3345d7cdffeb4a76c9ff55903', PP + 'ea/e1/4a9a97324fcf2d292c14a2e0121ea0df86c01d0c307ea24fa35aebaccd15/ziglang-0.17.1-py3-none-macosx_13_0_arm64.whl', '09953b6af7f64168b915180a42774f520f92d86ef6331b28e33915c7e1f0bb23', 'pack-macarm', 'osx-arm64'),
 'Windows': (PY + 'x86_64-pc-windows-msvc-install_only_stripped.tar.gz', '0d422a1439ec308e03f47df551bc30f5994727c456e414b026d202bcda9b7c1c', PP + 'c8/6c/2013114fa780f0cf490cdc98bdd5bf7dce706a5dbd86e50ec4132cf7d4b1/ziglang-0.17.1-py3-none-win_amd64.whl', '69c3dfc3aff6a297ec4017aa904782c0e450eb988982d7f675d83edce27526fb', 'pack.exe', 'win-x64'),
 'Linux': (PY + 'x86_64-unknown-linux-gnu-install_only_stripped.tar.gz', '5854aa6ec71cad00334d5065633c210b2e7feb40956767a59a91791cadcf0b79', PP + '59/e3/2a34676370a11c36b7cd04ffb2439c1089c0530cf4b01408c77cf7f8d9c3/ziglang-0.17.1-py3-none-manylinux_2_12_x86_64.manylinux2010_x86_64.musllinux_1_1_x86_64.whl', 'ea6cc5d87b033cf0aedfbc8f9549a908cae6c50ac31f1698188fa48a74524b54', 'pack-lin', 'linux-x64')}
DND = (PP + 'eb/13/73054a55222b55604846d78c2e5e0c84bbe9f35bc7d6d9697a289c905b3a/tkinterdnd2-0.7.0-py3-none-any.whl', 'f93d4f5ad439648ba1673f15db3e271cdd08f075c87f43553ffcdde4e634a717')
def get(url, sum_):
    p = J('tmp', 'cache', url.rsplit('/', 1)[1].replace('%2B', '+')); ok = lambda f: os.path.exists(f) and hashlib.sha256(open(f, 'rb').read()).hexdigest() == sum_
    if ok(p): return p
    os.makedirs(os.path.dirname(p), exist_ok=True); print('  getting', os.path.basename(p), flush=True); subprocess.run(['curl', '-fL', '--retry', '3', '-#', '-o', p + '.new', url], check=True)
    if not ok(p + '.new'): sys.exit('what came is not what was expected: ' + url)
    os.replace(p + '.new', p); return p
def make(name):
    print(name, flush=True); py, ps, zg, zs, pack, dnd = SETS[name]; mac, win = name.startswith('Mac'), name == 'Windows'; top = J('tmp', 'out', name, NAME); shutil.rmtree(top, ignore_errors=True); os.makedirs(top)
    app = os.path.join(top, NAME + '.app', 'Contents', 'Resources', 'app') if mac else os.path.join(top, 'app'); shutil.copytree(J('app'), app, ignore=shutil.ignore_patterns('__pycache__', '.DS_Store'))
    with tarfile.open(get(py, ps)) as t:
        t.extractall(app, **({'filter': 'tar'} if hasattr(tarfile, 'tar_filter') else {}))
    lib = os.path.join(app, 'python', 'Lib' if win else 'lib/python3.12')
    for d in ('test', 'idlelib', 'ensurepip', 'lib2to3', 'turtledemo', 'pydoc_data', 'site-packages/pip'): shutil.rmtree(os.path.join(lib, *d.split('/')), ignore_errors=True)
    shutil.rmtree(os.path.join(app, 'python', 'include'), ignore_errors=True); shutil.rmtree(os.path.join(app, 'python', 'share'), ignore_errors=True)
    with zipfile.ZipFile(get(*DND)) as z:
        for i in z.namelist():
            q = i.split('/')
            if len(q) < 3 or q[1] != 'tkdnd' or q[2] in (dnd, dnd + '-tcl9'): z.extract(i, os.path.join(lib, 'site-packages'))
    zig = 'zig.exe' if win else 'zig'; os.makedirs(os.path.join(app, 'zig'))
    with zipfile.ZipFile(get(zg, zs)) as z:
        for a, b in [('ziglang/' + zig, zig), ('ziglang/LICENSE', 'LICENSE')] + [('ziglang/lib/' + l, 'lib/' + l) for l in open(J('pack', 'ziglib.list'), encoding='utf-8').read().split('\n') if l]: # (of its 400 MB, what is needed)
            p = os.path.join(app, 'zig', *b.split('/')); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, 'wb').write(z.read(a))
    p = os.path.join(app, 'zig', 'lib', 'std', 'std.zig'); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, 'w').write('// (not needed here; its place shows the compiler where it lives)\n')
    os.makedirs(os.path.join(app, 'bin'), exist_ok=True); shutil.copy(J('pack', pack), os.path.join(app, 'bin', 'pack.exe' if win else 'pack')); shutil.copy(J('pack', pack.replace('pack', 'grab')), os.path.join(app, 'bin', 'grab.exe' if win else 'grab'))
    if not win: os.chmod(os.path.join(app, 'zig', 'zig'), 0o755); os.chmod(os.path.join(app, 'bin', 'pack'), 0o755); os.chmod(os.path.join(app, 'bin', 'grab'), 0o755)
    if win: shutil.copy(J('pack', 'start_win.exe'), os.path.join(top, NAME + '.exe'))
    elif mac:
        c = os.path.join(top, NAME + '.app', 'Contents'); os.makedirs(os.path.join(c, 'MacOS')); p = os.path.join(c, 'MacOS', 'LostWorldMaker'); open(p, 'w').write('#!/bin/sh\nA="$(cd "$(dirname "$0")/../Resources/app" && pwd)"\nexport PYTHONDONTWRITEBYTECODE=1\nexec "$A/python/bin/python3" "$A/maker.py" "$@"\n'); os.chmod(p, 0o755)
        open(os.path.join(c, 'Info.plist'), 'w').write('<?xml version="1.0" encoding="UTF-8"?>\n<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">\n<plist version="1.0"><dict><key>CFBundleExecutable</key><string>LostWorldMaker</string><key>CFBundleIdentifier</key><string>io.github.nullpixel-dev.lostworldmaker</string><key>CFBundleName</key><string>%s</string><key>CFBundlePackageType</key><string>APPL</string><key>CFBundleShortVersionString</key><string>1.0</string><key>CFBundleVersion</key><string>1</string><key>LSMinimumSystemVersion</key><string>13.0</string><key>NSHighResolutionCapable</key><true/></dict></plist>\n' % NAME)
    else: p = os.path.join(top, NAME + '.sh'); open(p, 'w').write('#!/bin/sh\nA="$(cd "$(dirname "$0")/app" && pwd)"\nexport PYTHONDONTWRITEBYTECODE=1\nexec "$A/python/bin/python3" "$A/maker.py" "$@"\n'); os.chmod(p, 0o755)
    return top
if __name__ == '__main__':
    here = {'Darwin': 'Mac Apple silicon' if platform.machine() == 'arm64' else 'Mac Intel', 'Windows': 'Windows'}.get(platform.system(), 'Linux')
    only = {'windows': 'Windows', 'linux': 'Linux'}.get(sys.argv[1])
    for n in (SETS if sys.argv[1] == 'all' else [only or here]):
        top = make(n)
        if n == here and not only:
            r = os.path.join(top, NAME + '.app', 'Contents', 'Resources', 'app') if n.startswith('Mac') else os.path.join(top, 'app')
            t = subprocess.run([os.path.join(r, 'zig', 'zig'), 'version'], capture_output=True, text=True); print('  compiler:', t.stdout.strip() or 'does not start on this computer: ' + t.stderr.strip()[-300:])
            t = subprocess.run([os.path.join(r, 'python', 'bin', 'python3'), '-c', 'import tkinter, sys; print(sys.version.split()[0], "Tk", tkinter.TkVersion)'], capture_output=True, text=True); print('  Python:', t.stdout.strip() or t.stderr.strip()[-300:])
            what = NAME + '.app' if n.startswith('Mac') else ''; to = J(what or NAME); shutil.rmtree(to, ignore_errors=True); shutil.copytree(os.path.join(top, what) if what else top, to, symlinks=True)
        for r, _, fs in os.walk(top): # (nothing that comes from a ROM, no channel with a picture)
            for f in fs:
                if f.lower().endswith(('.wad', '.7z', '.pak', '.raw', '.tpl')) or f == 'my-channel.wad': sys.exit('this must not be given away: ' + os.path.join(r, f))
        if sys.argv[1] == 'all' or only:
            z = J('%s for %s.zip' % (NAME, n)); os.path.exists(z) and os.remove(z); subprocess.run(['zip', '-qry9', z, NAME], cwd=os.path.dirname(top), check=True); print('  %s: %d MB' % (os.path.basename(z), os.path.getsize(z) >> 20))
        shutil.rmtree(J('tmp', 'out', n), ignore_errors=True)
    print('DONE')
