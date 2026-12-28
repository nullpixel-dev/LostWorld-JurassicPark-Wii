# SPDX-License-Identifier: GPL-3.0-only
# From the player's own ROMs to what goes on the SD card or USB stick. All of the work; the window is maker.py.
# On its own:  build.py ROMS FOLDER [nochannel]
import os, shutil, struct, subprocess, sys, tempfile, threading, time, zipfile, zlib
from concurrent.futures import ThreadPoolExecutor
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import channel, link, sevenz
WIN = os.name == 'nt'; GB = 1 << 30
SRC = os.path.join(HERE, 'src'); READY = os.path.join(HERE, 'ready'); TOOLS = os.path.join(HERE, 'bin')
ZIG = os.path.join(HERE, 'zig', 'zig.exe' if WIN else 'zig'); PACK, GRAB = (os.path.join(TOOLS, n + ('.exe' if WIN else '')) for n in ('pack', 'grab'))
class Stop(Exception): """something the player can read"""
FLAGS = ('-target powerpc-linux-musleabihf -mcpu=750 -std=gnu++20 -fno-exceptions -fno-rtti -fsigned-char -fno-strict-aliasing -ffp-contract=off -fno-math-errno '
         '-fno-trapping-math -fno-stack-protector -fno-sanitize=all -fno-pic -fno-pie -fno-asynchronous-unwind-tables -fno-unwind-tables -ffunction-sections '
         '-fdata-sections -w -DNDEBUG -DGEKKO').split()
FULL = 'The Lost World: Jurassic Park (Revision A)' # (MAME's name for it)
SET = 'It has to be:\n%s\nThe file is called lostwsga.zip or lostwsga.7z.' % FULL
TEST = {0x9e94afdb, 0xa62df14c, 0xacf71d38, 0x50a5fd1d} # (the location test's own program: MAME's model3.cpp)
def needed():
    import re
    return {int(x, 16) for x in re.findall(r'0x([0-9A-F]{8})\b', open(os.path.join(SRC, 'tools', 'mkpak_lostwsga.py'), encoding='utf-8').read())}
def verdict(path, have, seen):
    """None: it is the right one. Or what to tell the player"""
    n, need = os.path.basename(path.rstrip('/\\')), needed(); k = len(have & need)
    if k == len(need): return None
    if seen & TEST: return '"%s" is a different version of the game:\nThe Lost World: Jurassic Park (location test), an unfinished one called lostwsgp.\n\n%s' % (n, SET)
    if not k: return '"%s" is a different game.\n\n%s' % (n, SET)
    return '"%s" is not complete, or is a different version: %d of its %d files are right.\n\n%s' % (n, k, len(need), SET)
def look(path):
    """the same from the file's own list, at once; None too when only opening it all will tell"""
    seen = set()
    try:
        if os.path.isdir(path): return None
        with open(path, 'rb') as f: h = f.read(6)
        if h[:4] == b'PK\3\4': seen = {i.CRC for i in zipfile.ZipFile(path).infolist()}
        elif h == b'7z\xbc\xaf\x27\x1c': list(sevenz.files(path, lambda c: seen.add(c) or False))
        else: return '"%s" is not a .zip or .7z file.\n\n%s' % (os.path.basename(path), SET)
    except sevenz.Bad as e: return 'The ROM file could not be read: %s' % e
    except (zipfile.BadZipFile, OSError, ValueError, EOFError): return '"%s" is damaged or not all there. Try downloading or copying it again.' % os.path.basename(path)
    return verdict(path, seen, seen)

class Job:
    def __init__(s, say=lambda part, text: None): s.say, s.stop, s.running, s.lock = say, False, set(), threading.Lock()
    def cancel(s):
        s.stop = True
        with s.lock:
            for p in s.running:
                try: p.kill()
                except OSError: pass
    def check(s):
        if s.stop: raise Stop('Stopped.')
    def run(s, args, what, env=None):
        s.check(); k = {'creationflags': 0x08000000} if WIN else {}
        try: p = subprocess.Popen(args, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env={**os.environ, 'PYTHONUTF8': '1', 'PYTHONDONTWRITEBYTECODE': '1', **(env or {})}, cwd=s.work, **k)
        except OSError as e: raise Stop('%s could not start (%s). A virus scanner may be holding it back: %s' % (what, e.strerror, args[0]))
        with s.lock: s.running.add(p)
        out = p.communicate()[0].decode('utf-8', 'replace')
        with s.lock: s.running.discard(p)
        s.check()
        if p.returncode: raise Stop('%s did not work.\n\n%s' % (what, out.strip()[-1500:] or 'It said nothing (code %d).' % p.returncode))
        return out

    # ---- the ROMs, whatever they came in ----
    def roms(s, path):
        need = needed(); seen = set()
        d = os.path.join(s.work, 'roms'); os.mkdir(d); have = set()
        def take(b):
            c = zlib.crc32(b); seen.add(c)
            if c in need and c not in have: have.add(c); open(os.path.join(d, '%08x' % c), 'wb').write(b)
        def one(p):
            s.check()
            with open(p, 'rb') as f: h = f.read(6)
            if h[:4] == b'PK\3\4':
                with zipfile.ZipFile(p) as z:
                    for i in z.infolist():
                        s.check()
                        if i.flag_bits & 1: raise Stop('This .zip has a password.')
                        seen.add(i.CRC)
                        if i.CRC in need: take(z.read(i))
            elif h == b'7z\xbc\xaf\x27\x1c':
                for _, b in sevenz.files(p, lambda c: seen.add(c) or c in need): s.check(); take(b)
            elif os.path.getsize(p) <= 64 << 20:
                with open(p, 'rb') as f: take(f.read())
        try:
            if os.path.isdir(path):
                n = 0
                for r, _, fs in os.walk(path):
                    for f in fs:
                        n += 1
                        if n > 2000: raise Stop('That folder has too much in it. Choose the ROM file itself, or a folder with only its files in it.')
                        if not f.startswith('._'): one(os.path.join(r, f))
            else: one(path)
        except (sevenz.Bad, zipfile.BadZipFile, NotImplementedError, EOFError, ValueError) as e: raise Stop('The ROM file could not be read: %s' % e)
        except OSError as e: raise Stop('The ROM file could not be read: %s' % (e.strerror or e))
        bad = verdict(path, have, seen)
        if bad: raise Stop(bad)
        return d

    # ---- the game's data and its translated programs ----
    def build(s, path, out):
        """makes out/boot.dol and out/lostwsga.pak, and the title's picture in the work folder"""
        T = lambda n: os.path.join(SRC, 'tools', *n.split('/')); D = lambda n: os.path.join(SRC, 'data', n); W = lambda n: os.path.join(s.work, n); py = [sys.executable, '-I']
        s.say(1, 'Checking the ROM'); d = s.roms(path)
        s.say(6, 'Putting the game\'s data together'); s.run(py + [T('mkpak_lostwsga.py'), d, W('raw'), s.work], 'Reading the ROM'); shutil.rmtree(d)
        s.say(8, 'Taking the title picture from your ROM'); s.picture = None
        try: s.run([GRAB, 'raw', '.'], 'Taking the picture'); s.picture = True
        except Stop as e: s.check(); s.picture = str(e) # (the game does not need it)
        s.say(12, 'Packing the game\'s data'); s.run([PACK, 'raw', 'lostwsga.pak'], 'Packing the data'); os.replace(W('lostwsga.pak'), os.path.join(out, 'lostwsga.pak')); os.remove(W('raw'))
        s.say(35, 'Translating the game for the Wii'); g = W('gen'); os.mkdir(g)
        s.run(py + [T('recomp_ppc_lostwsga.py'), W('crom.bin'), D('lostwsga.map'), g, D('hot.txt')], 'Translating the game')
        for w in '01': s.run(py + [T('recomp_dsp_lostwsga.py'), W('sound.bin'), os.path.join(g, 'lw_dsp%s.cpp' % w), 'lw_dsp.h'], 'Translating the sound', {'WHICH': w})
        s.run([sys.executable, T('m68k/recomp.py'), '--program', W('prog68.bin'), '--entries', D('sound_entries.txt'), '--hooks', D('sound_hooks.txt'), '--limit', '610000', '--out', g], 'Translating the sound')
        shutil.copy(os.path.join(HERE, 'head.cpp'), g); s.say(42, 'Building the game'); o = W('o'); os.mkdir(o)
        inc = [x for p in ('machine/lostwsga', 'machine', 'runtime', 'base') for x in ('-I', os.path.join(SRC, *p.split('/')))] + ['-I', g]; env = {'ZIG_GLOBAL_CACHE_DIR': W('cache'), 'ZIG_LOCAL_CACHE_DIR': W('cache')}
        src = sorted((f for f in os.listdir(g) if f.endswith('.cpp')), key=lambda f: -os.path.getsize(os.path.join(g, f))); total = sum(os.path.getsize(os.path.join(g, f)) for f in src); done = [0]
        def one(f):
            n = f[:-4]; opt = ['-O2'] if n == 'lw_hot' or n.startswith('native_') else ['-O2', '-fno-schedule-insns'] if n.startswith('lw_dsp') else ['-Os']
            s.run([ZIG, 'c++'] + FLAGS + opt + inc + ['-c', os.path.join(g, f), '-o', os.path.join(o, n + '.o')], 'Building the game (%s)' % n, env)
            with s.lock: done[0] += os.path.getsize(os.path.join(g, f)); k = done[0]
            s.say(42 + 45 * k / total, 'Building the game')
        with ThreadPoolExecutor(max(1, min(6, os.cpu_count() or 2))) as ex:
            jobs = [ex.submit(one, f) for f in src]; bad = None
            for j in jobs:
                try: j.result()
                except BaseException as e: # (the first is the one to tell of)
                    if bad is None: bad = e; [q.cancel() for q in jobs]
            if bad: raise bad
        s.say(88, 'Putting it together'); dol = open(os.path.join(READY, 'base.dol'), 'rb').read(); room, size, syms = link.uses(dol, link.names_of(os.path.join(SRC, 'base', 'uses.h')), None)
        open(W('game.ld'), 'w').write(link.script(room, size, syms))
        s.run([ZIG, 'ld.lld', '-T', W('game.ld'), '-static', '--gc-sections', '-o', W('game.elf')] + [os.path.join(o, f[:-4] + '.o') for f in sorted(src)], 'Putting the game together', env)
        open(os.path.join(out, 'boot.dol'), 'wb').write(link.into_dol(dol, room, link.flat(open(W('game.elf'), 'rb').read(), room, size)))

    def put(s, src, dst):
        """a copy beside the old one, read back, and only then in its place"""
        os.makedirs(os.path.dirname(dst), exist_ok=True); new = dst + '.new'
        try:
            with open(src, 'rb') as a, open(new, 'wb') as b:
                while True:
                    s.check(); k = a.read(1 << 20)
                    if not k: break
                    b.write(k)
                b.flush(); os.fsync(b.fileno())
            with open(src, 'rb') as a, open(new, 'rb') as b:
                while True:
                    s.check(); k = a.read(1 << 20)
                    if k != b.read(1 << 20): raise Stop('What was written to the drive is not what was sent to it. The drive may be failing: try another one.')
                    if not k: break
            os.replace(new, dst)
        except BaseException:
            try: os.remove(new)
            except OSError: pass
            raise
    def everything(s, roms, drive, want=True):
        """returns what the player should know: None, or why there is no channel"""
        if not os.path.isdir(drive): raise Stop('The drive is not there any more. Put it back in and choose it again.')
        need = 130 << 20
        if shutil.disk_usage(drive).free < need: raise Stop('There is not enough room on the drive: %d MB are needed.' % (need >> 20))
        if shutil.disk_usage(tempfile.gettempdir()).free < GB // 2: raise Stop('This computer\'s own disk is too full: 500 MB are needed while the game is made.')
        with tempfile.TemporaryDirectory(prefix='lostworld-', ignore_cleanup_errors=True) as s.work:
            out = os.path.join(s.work, 'out'); os.mkdir(out); s.build(roms, out); P = lambda *n: os.path.join(drive, *n)
            icon, wad = os.path.join(READY, 'icon.png'), False
            if s.picture is True:
                icon = os.path.join(s.work, 'icon.png'); open(icon, 'wb').write(channel.png(open(os.path.join(s.work, 'icon.rgb'), 'rb').read(), 128, 48))
                if want: s.say(89, 'Making the channel'); channel.make(os.path.join(READY, 'channel'), s.work, os.path.join(s.work, 'channel.wad'), lambda k, v, a, b: s.run([GRAB, 'aes', k, v, a, b], 'Making the channel')); wad = True
            try:
                s.say(90, 'Copying to the drive'); s.put(os.path.join(out, 'lostwsga.pak'), P('cps2', 'lostwsga', 'lostwsga.pak')); s.say(97, 'Copying to the drive')
                for to in (('cps2', 'games', 'lostwsga.dol'), ('apps', 'lostworld', 'boot.dol')): s.put(os.path.join(out, 'boot.dol'), P(*to))
                s.put(os.path.join(READY, 'meta.xml'), P('apps', 'lostworld', 'meta.xml')); s.put(icon, P('apps', 'lostworld', 'icon.png'))
                if wad: s.put(os.path.join(s.work, 'channel.wad'), P('wad', 'The Lost World Channel.wad'))
            except OSError as e: raise Stop('The drive could not be written to: %s.%s' % (e.strerror or e, ' If it is an SD card, look at the little lock on its side.' if e.errno in (13, 30) else ''))
        s.say(100, 'Done')
        return None if wad or not want else 'The Wii Menu channel could not be made: %s' % s.picture

if __name__ == '__main__':
    t = time.time()
    try: Job(lambda p, x: print('%3d%% %5.1fs %s' % (p, time.time() - t, x), flush=True)).everything(sys.argv[1], sys.argv[2], 'nochannel' not in sys.argv)
    except Stop as e: sys.exit('\n' + str(e))
