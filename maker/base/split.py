# split.py SOURCES OUT: a copy of the Wii program's sources that takes the game's own code from the room (split.h)
import os, shutil, sys
D, O = sys.argv[1:3]
for d in ('machine', 'runtime', 'wii'): shutil.copytree(os.path.join(D, d), os.path.join(O, d), dirs_exist_ok=True)
def edit(n, pairs):
    p = os.path.join(O, *n.split('/')); s = open(p, encoding='utf-8').read()
    for a, b in pairs:
        assert s.count(a) == 1, n + ' is not as expected: ' + a[:70]
        s = s.replace(a, b)
    open(p, 'w', encoding='utf-8', newline='\n').write(s)
edit('machine/lostwsga/ppc.h', [('extern const Fn g_fns[]; extern const u32 g_ramCode, g_romCode, g_romCodeEnd; extern const u16 g_fnPage[], g_fnOf[][64], g_fnRom[];',
    '#include "split_base.h"\n#define g_fns (Game()->fns)\n#define g_ramCode (*Game()->ramCode)\n#define g_romCode (*Game()->romCode)\n#define g_romCodeEnd (*Game()->romCodeEnd)\n#define g_fnPage (Game()->fnPage)\n#define g_fnOf (Game()->fnOf)\n#define g_fnRom (Game()->fnRom)')])
p = os.path.join(O, 'machine', 'lostwsga', 'lw_dsp.h'); s = open(p, encoding='utf-8').read().split('\n')
k = [i for i, l in enumerate(s) if l.startswith('extern const u16 kDspSteps') or l.startswith('void DspRun')]; assert len(k) == 3
for i in k: s[i] = ''
s[k[0]] = '\n'.join('#define %s (Game()->%s)' % q for q in (('DspRun', 'dsp[0]'), ('DspRun2', 'dsp[1]'), ('kDspProg', 'dspProg[0]'), ('kDspProg2', 'dspProg[1]'))) + '\n' + \
    '\n'.join('#define %s (*Game()->%s)' % q for q in (('kDspSteps', 'dspSteps[0]'), ('kDspSteps2', 'dspSteps[1]'), ('kDspOuts', 'dspOuts[0]'), ('kDspOuts2', 'dspOuts[1]')))
open(p, 'w', encoding='utf-8', newline='\n').write('\n'.join(s))
edit('runtime/native68k.h', [('extern const NativeCode kNativeCode;', '} // namespace spelunk\n#include "split_base.h"\n#define kNativeCode (*Game()->native)\nnamespace spelunk {')])
# the data is looked for on both the card and the stick, and waited for; a file that is not whole is said to be so
if len(sys.argv) > 3: sys.exit(0) # (a test: no Wii parts)
edit('wii/main_lostwsga.cpp', [
    ('void *Main(void *) {\n    fatInitDefault();\n    InitHome();\n', '''// The place that has the game's data is the one, whatever else is in. A stick that has to wake up first is waited for, 20 seconds at most
void FindData() {
    struct stat st;
    for (int tries = 0; tries < 80; tries++) {
        for (const char *dev : {"usb:", "sd:"}) {
            char path[64];
            snprintf(path, sizeof path, "%s/cps2/" ID "/" ID ".pak", dev);
            if (stat(path, &st)) continue;
            strcpy(g_dev, dev);
            snprintf(g_home, sizeof g_home, "%s/cps2", dev);
            return;
        }
        if (tries % 4 == 3 && stat("usb:/", &st)) fatMountSimple("usb", &__io_usbstorage);
        usleep(250000);
    }
}

void *Main(void *) {
    fatInitDefault();
    FindData();
    for (void (*const *f)() = Game()->start; f < Game()->startEnd; f++) (*f)();
'''),
    ('Log("No game: %s/" ID "/" ID ".pak (made from the ROMs by tools/mkpak.py)", g_home);', 'Log("The game\'s data is not there: %s/" ID "/" ID ".pak", g_home);'),
])
