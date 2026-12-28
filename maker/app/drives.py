# SPDX-License-Identifier: GPL-3.0-only
# The SD cards and USB sticks that are in: [(path, name, bytes free, bytes, file system)]
import os, plistlib, shutil, subprocess, sys
def Win():
    import ctypes
    from ctypes import wintypes as w
    k = ctypes.windll.kernel32; k.SetErrorMode(1); home = os.environ.get('SystemDrive', 'C:').upper(); o = []
    for i in range(26):
        d = chr(65 + i) + ':'
        if not k.GetLogicalDrives() >> i & 1 or d == home or k.GetDriveTypeW(d + '\\') not in (2, 3): continue
        name, fs = ctypes.create_unicode_buffer(261), ctypes.create_unicode_buffer(261)
        if k.GetVolumeInformationW(d + '\\', name, 261, None, None, None, fs, 261): o.append((d + '\\', '%s (%s)' % (name.value or 'No name', d), fs.value))
    return o
def Mac():
    o = []
    for n in sorted(os.listdir('/Volumes')):
        p = '/Volumes/' + n
        if n.startswith('.') or not os.path.ismount(p): continue
        try: d = plistlib.loads(subprocess.run(['diskutil', 'info', '-plist', p], capture_output=True, timeout=10).stdout)
        except Exception: continue
        if d.get('Internal') and not d.get('RemovableMediaOrExternalDevice') and not d.get('RemovableMedia') or d.get('BusProtocol') == 'Disk Image': continue
        o.append((p, n, d.get('FilesystemName') or d.get('FilesystemType') or ''))
    return o
def Linux():
    o = []
    for l in open('/proc/mounts', encoding='utf-8'):
        dev, p, fs = l.split(' ')[:3]
        for a, b in (('\\040', ' '), ('\\011', '\t'), ('\\134', '\\')): p = p.replace(a, b)
        if dev.startswith('/dev/') and p.startswith(('/media/', '/run/media/', '/mnt/')): o.append((p, os.path.basename(p), {'vfat': 'FAT32', 'msdos': 'FAT'}.get(fs, fs)))
    return o
def find():
    r = []
    for p, n, fs in {'win32': Win, 'darwin': Mac}.get(sys.platform, Linux)():
        try: u = shutil.disk_usage(p)
        except OSError: continue
        r.append((p, n, u.free, u.total, fs))
    return sorted(r, key=lambda q: ('FAT' not in q[4].upper().replace('EXFAT', ''), q[3]))
def fits(fs): # (what the Wii can read; not known: let be)
    f = fs.upper(); return not f or ('FAT' in f and 'EXFAT' not in f)
