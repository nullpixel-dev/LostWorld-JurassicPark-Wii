# SPDX-License-Identifier: GPL-3.0-only
# The window: the ROM, the drive, one button.
import os, queue, sys, threading, time, traceback
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import tkinter as tk
from tkinter import filedialog, messagebox, ttk
import build, drives
try: from tkinterdnd2 import DND_FILES, TkinterDnD; Root = TkinterDnD.Tk
except Exception: DND_FILES, Root = None, tk.Tk
NAME = 'Lost World Maker'; MB = 1 << 20
BG, CARD, LINE, TEXT, DIM, GO, GOOD, BAD = '#14181b', '#1e2529', '#33403f', '#eef2ef', '#9fb0aa', '#d9622b', '#79c98b', '#ff9b7a'
FONT = {'win32': 'Segoe UI', 'darwin': 'Helvetica Neue'}.get(sys.platform, 'DejaVu Sans'); PT = 13 if sys.platform == 'darwin' else 10
class Button(tk.Label): # (the Mac's own buttons take no color)
    def __init__(s, up, text, do, main=False, **k):
        s.main, s.do, s.on = main, do, True
        super().__init__(up, text=text, font=(FONT, PT + (3 if main else 0), 'bold' if main else 'normal'), padx=18, pady=10 if main else 6, cursor='hand2', takefocus=1, highlightthickness=2, highlightbackground=up['bg'], highlightcolor=TEXT, **k)
        for e in ('<Button-1>', '<Return>', '<space>'): s.bind(e, lambda _: s.on and s.do())
        s.set(True)
    def set(s, on): s.on = on; s.config(bg=(GO if s.main else LINE) if on else CARD, fg=TEXT if on else '#66756f', cursor='hand2' if on else 'arrow')
class App:
    def __init__(s):
        global DND_FILES
        try: w = Root()
        except Exception: DND_FILES = None; w = tk.Tk() # (no dropping then; the buttons do)
        s.w = w; w.title(NAME); w.configure(bg=BG); w.minsize(620, 0); w.resizable(False, False); s.rom = s.drive = s.job = None; s.all = []; s.q = queue.Queue()
        st = ttk.Style(w); st.theme_use('clam'); st.configure('G.Horizontal.TProgressbar', background=GO, troughcolor=CARD, bordercolor=LINE, lightcolor=GO, darkcolor=GO, thickness=14)
        st.configure('D.TCombobox', fieldbackground=LINE, background=LINE, foreground=TEXT, arrowcolor=TEXT, bordercolor=LINE, lightcolor=LINE, darkcolor=LINE, padding=7); st.map('D.TCombobox', fieldbackground=[('readonly', LINE), ('disabled', CARD)], foreground=[('readonly', TEXT), ('disabled', DIM)], selectbackground=[('readonly', LINE)], selectforeground=[('readonly', TEXT)])
        for k, v in (('background', CARD), ('foreground', TEXT), ('selectBackground', GO), ('selectForeground', TEXT), ('font', (FONT, PT))): w.option_add('*TCombobox*Listbox.' + k, v)
        f = tk.Frame(w, bg=BG, padx=26, pady=22); f.pack(fill='both')
        s.label(f, 'The Lost World for the Wii', PT + 11, True).pack(anchor='w'); s.label(f, 'Makes the game from your own arcade ROM and puts it on your SD card or USB stick.', PT, color=DIM).pack(anchor='w', pady=(2, 16))
        c = s.card(f, '1   Your ROM'); r = tk.Frame(c, bg=CARD); r.pack(fill='x'); s.romB = Button(r, 'Choose file…', s.pick); s.romB.pack(side='left'); s.dirB = Button(r, 'Choose folder…', s.pickdir); s.dirB.pack(side='left', padx=8)
        s.romL = s.label(c, ('Drop lostwsga.zip or lostwsga.7z anywhere on this window, or choose it.' if DND_FILES else 'lostwsga.zip or lostwsga.7z') + '\n' + build.FULL, PT, color=DIM); s.romL.pack(anchor='w', pady=(10, 0))
        c = s.card(f, '2   Your SD card or USB stick'); r = tk.Frame(c, bg=CARD); r.pack(fill='x'); s.box = ttk.Combobox(r, state='readonly', style='D.TCombobox', font=(FONT, PT)); s.box.pack(side='left', fill='x', expand=True); s.box.bind('<<ComboboxSelected>>', lambda _: s.chosen())
        s.refB = Button(r, 'Look again', s.look); s.refB.pack(side='left', padx=(8, 0)); s.anyB = Button(r, 'Other…', s.other); s.anyB.pack(side='left', padx=(8, 0)); s.drvL = s.label(c, '', PT, color=DIM); s.drvL.pack(anchor='w', pady=(10, 0))
        s.chan = tk.BooleanVar(value=True); s.chk = tk.Checkbutton(c, text='Also make a Wii Menu channel with your ROM\'s title picture (a WAD)', variable=s.chan, command=s.fresh, bg=CARD, fg=TEXT, selectcolor=BG, activebackground=CARD, activeforeground=TEXT, font=(FONT, PT), bd=0, highlightthickness=0); s.chk.pack(anchor='w', pady=(10, 0))
        s.warn = s.label(c, 'Before you install any WAD: set up Priiloader, check that holding RESET as the Wii turns on opens it, and make a BootMii backup. A WAD that goes wrong can stop a Wii from starting. The game also runs from the Homebrew Channel without it.', PT - 1, color=BAD); s.warn.pack(anchor='w', pady=(4, 0))
        s.go = Button(f, 'Make the game', s.start, True); s.go.pack(fill='x', pady=(6, 10)); s.bar = ttk.Progressbar(f, style='G.Horizontal.TProgressbar', maximum=100); s.bar.pack(fill='x'); s.msg = s.label(f, '', PT, color=DIM); s.msg.pack(anchor='w', pady=(8, 0))
        if DND_FILES:
            try: w.drop_target_register(DND_FILES); w.dnd_bind('<<Drop>>', s.dropped)
            except tk.TclError: pass
        w.protocol('WM_DELETE_WINDOW', s.close); s.look(); w.after(80, s.pump)
        for a in sys.argv[1:]:
            if os.path.exists(a): s.setrom(os.path.abspath(a)); break
    def label(s, up, text, size, bold=False, color=TEXT): return tk.Label(up, text=text, font=(FONT, size, 'bold' if bold else 'normal'), bg=up['bg'], fg=color, justify='left', wraplength=540, anchor='w')
    def card(s, up, title): c = tk.Frame(up, bg=CARD, padx=18, pady=14, highlightthickness=1, highlightbackground=LINE); c.pack(fill='x', pady=(0, 12)); s.label(c, title, PT + 2, True).pack(anchor='w', pady=(0, 10)); return c
    def fresh(s):
        s.warn.config(fg=BAD if s.chan.get() else DIM); busy = s.job is not None
        for b in (s.romB, s.dirB, s.refB, s.anyB): b.set(not busy)
        s.box.config(state='disabled' if busy else 'readonly'); s.chk.config(state='disabled' if busy else 'normal'); s.go.config(text='Stop' if busy else 'Make the game'); s.go.set(busy or bool(s.rom and s.drive))
    def setrom(s, p):
        if s.job: return
        bad = build.look(p); n = os.path.basename(p.rstrip('/\\')) or p
        if bad: s.rom = None; s.romL.config(text=bad, fg=BAD)
        else: s.rom = p; s.romL.config(text=n + ('' if os.path.isdir(p) else '  is the right one'), fg=GOOD)
        s.said(''); s.fresh()
    def pick(s):
        p = filedialog.askopenfilename(parent=s.w, title='Your lostwsga ROM', filetypes=[('ROM sets', '*.zip *.7z'), ('All files', '*')]); p and s.setrom(p)
    def pickdir(s): p = filedialog.askdirectory(parent=s.w, title='The folder with the ROM files'); p and s.setrom(p)
    def dropped(s, e): l = s.w.tk.splitlist(e.data); l and os.path.exists(l[0]) and s.setrom(l[0])
    def look(s):
        was = s.drive; s.all = drives.find(); s.show(was)
    def show(s, want=None):
        s.box['values'] = ['%s   %s free of %s' % (n, s.size(a), s.size(b)) for _, n, a, b, _ in s.all]; k = next((i for i, d in enumerate(s.all) if d[0] == want), 0 if len(s.all) == 1 else -1)
        if k >= 0: s.box.current(k)
        else: s.box.set('Choose one' if s.all else 'None found')
        s.chosen()
    def size(s, n): return '%.0f GB' % (n / 1e9) if n >= 1e10 else '%.1f GB' % (n / 1e9) if n >= 1e9 else '%d MB' % (n // 1000000)
    def other(s):
        p = filedialog.askdirectory(parent=s.w, title='The top of your SD card or USB stick')
        if not p: return
        import shutil
        try: u = shutil.disk_usage(p)
        except OSError: return
        s.all = [d for d in s.all if d[0] != p] + [(p, p, u.free, u.total, '')]; s.show(p)
    def chosen(s):
        k = s.box.current(); s.drive = None
        if k < 0: s.drvL.config(text='Put it in, then press Look again.' if not s.all else 'Nothing on it is erased. Folders called cps2, apps and wad are added to.', fg=DIM)
        else:
            p, n, free, _, fs = s.all[k]
            if not drives.fits(fs): s.drvL.config(text='This one is %s, which the Wii cannot read. It has to be FAT32.' % fs, fg=BAD)
            elif free < 130 * MB: s.drvL.config(text='There is not enough room on it: 130 MB are needed.', fg=BAD)
            else: s.drive = p; s.drvL.config(text='Nothing on it is erased. Folders called cps2, apps and wad are added to.', fg=DIM)
        s.box.selection_clear(); s.fresh()
    def said(s, t, color=DIM): s.msg.config(text=t, fg=color)
    def start(s):
        if s.job:
            if messagebox.askyesno(NAME, 'Stop making the game?', parent=s.w) and s.job: s.said('Stopping…'); s.job.cancel()
            return
        s.job = j = build.Job(lambda p, t: s.q.put(('at', p, t))); rom, drive, ch = s.rom, s.drive, s.chan.get(); s.t0 = time.time(); s.fresh(); s.said('Starting…')
        def work():
            try: no = j.everything(rom, drive, ch); s.q.put(('done', ch and not no, no))
            except build.Stop as e: s.q.put(('bad', str(e)))
            except BaseException: s.q.put(('bad', 'Something went wrong that this program did not expect:\n\n' + traceback.format_exc()[-1200:]))
        threading.Thread(target=work, daemon=True).start()
    def pump(s):
        while True:
            try: m = s.q.get_nowait()
            except queue.Empty: break
            if m[0] == 'at': s.bar['value'] = max(s.bar['value'], m[1]); s.job and not s.job.stop and s.said('%s…  %d%%' % (m[2], s.bar['value']))
            elif m[0] == 'done':
                s.job = None; s.fresh(); s.said('Done. Eject the drive and put it in the Wii.\nHomebrew Channel: choose The Lost World.' + ('\nWii Menu channel: install "The Lost World Channel.wad" from the wad folder with a WAD manager.' if m[1] else '') + ('\n' + m[2].split('\n')[0] if m[2] else ''), GOOD)
            else:
                stopped = s.job.stop; s.job = None; s.bar['value'] = 0; s.fresh(); s.said('Stopped. No half-copied file was left on the drive.' if stopped else m[1].split('\n')[0], DIM if stopped else BAD)
                if not stopped: messagebox.showerror(NAME, m[1], parent=s.w)
        s.w.after(80, s.pump)
    def close(s):
        if s.job:
            if not messagebox.askyesno(NAME, 'The game is still being made. Stop and close?', parent=s.w): return
            j = s.job
            if j: j.cancel(); time.sleep(.4)
        s.w.destroy()
if __name__ == '__main__':
    if sys.platform == 'win32':
        try: __import__('ctypes').windll.shcore.SetProcessDpiAwareness(1)
        except Exception: pass
    App().w.mainloop()
