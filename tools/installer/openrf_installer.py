"""OpenRedFaction installer: builds the Xbox game folder, ready to copy over
FTP, from the player's own Red Faction PC and PS2 discs.

Ships only project code (default.xbe, openrf.ini, the converters) and the
Orbitron font with its licence. Every original file comes from the player's
discs at install time.

PC game, any of:
  - the installed game folder (RF.exe and the .vpp files, patched or not)
  - disc 1 and disc 2 as images (.iso, or .bin/.img with 2352-byte sectors)
  - the discs themselves (drive or folder holding DATA1.CAB / MUSIC.VPP)
PS2 game (optional, needed for the PS2 menus, bot paths and movies):
  - a disc image, or the drive holding the disc

Window (everything on one screen): run with no arguments.
Command line: --pc PATH [--pc PATH] [--ps2 PATH] --out FOLDER [--iso FILE];
the packaged program has no terminal and writes its messages to a .log beside it.
"""
import argparse
import json
import mmap
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import zlib
import hashlib

FROZEN = getattr(sys, 'frozen', False)
HERE = Path(getattr(sys, '_MEIPASS', Path(__file__).resolve().parent))
ROOT = Path(__file__).resolve().parents[2] if not FROZEN else HERE
if not FROZEN:
    sys.path.insert(0, str(ROOT / 'tools'))
import build_ps2_menu_pack  # noqa: E402
import extract_is6_cab  # noqa: E402
import extract_ps2_movies  # noqa: E402
import ps2_peg  # noqa: E402
import xdvdfs  # noqa: E402

DISC1 = ('tables', 'levels1', 'levels2', 'levels3', 'levelsm', 'maps1', 'maps2', 'maps3',
         'maps4', 'maps_en', 'meshes', 'motions', 'audio', 'ui')
VPPS = tuple(n + '.vpp' for n in DISC1) + ('music.vpp',)
PC_FILES = VPPS + ('bluebeard.bty', 'rf.exe')
MOVIES = ('thqlogo.pss', 'intro.pss', 'ending.pss')
FOLDER_NAME = 'OpenRedFaction'
MARKER = 'openrf-installer.txt'
NEED_BYTES = 4 * 1024 ** 3
PC_BYTES = 1095 * 10 ** 6                           # all PC files together, for the progress bar


class InstallError(Exception):
    """A problem to show the player in plain words."""


class Cancelled(Exception):
    """The player closed the window during an install."""


def bundled(name):
    """A file shipped with the installer (or its place in the source tree)."""
    if FROZEN:
        return HERE / name
    return {'default.xbe': ROOT / 'build/xbox/tester-disc/default.xbe',
            'openrf.ini': ROOT / 'platforms/xbox/openrf.ini',
            'rf_dds_pack.exe': ROOT / 'build/tools/Release/rf_dds_pack.exe',
            'rf_ps2_tiles.exe': ROOT / 'build/tools/Release/rf_ps2_tiles.exe',
            'Orbitron.ttf': ROOT / 'local/fonts/orbitron/Orbitron[wght].ttf',
            'shapes.json': Path(__file__).resolve().parent / 'shapes.json'}[name]


# ---- disc images ----
class Image:
    """Read-only ISO 9660 image; 2048-byte or raw 2352-byte sectors."""

    def __init__(self, path):
        self.path = Path(path)
        self.file = open(path, 'rb')
        self.files = None
        for size, skip in ((2048, 0), (2352, 16), (2352, 24)):
            self.sector, self.skip = size, skip
            if self.read(16, 6)[1:6] == b'CD001':
                break
        else:
            self.close()
            raise InstallError('%s is not a disc image this installer can read.' % path)
        root = self.read(16, 2048)[156:190]
        self.files = {}
        self._walk(struct.unpack_from('<I', root, 2)[0], struct.unpack_from('<I', root, 10)[0], '', 0)

    def read(self, lba, size):
        if self.sector == 2048:
            self.file.seek(lba * 2048)
            return self.file.read(size)
        out = bytearray()
        count = (size + 2047) // 2048
        while count:
            step = min(count, 4096)
            self.file.seek(lba * 2352)
            raw = self.file.read(step * 2352)
            if len(raw) < step * 2352 - 288:
                break
            for i in range(step):
                out += raw[i * 2352 + self.skip:i * 2352 + self.skip + 2048]
            lba += step
            count -= step
        return bytes(out[:size])

    def _walk(self, lba, size, prefix, depth):
        data = self.read(lba, size)
        pos = 0
        while pos < len(data):
            length = data[pos]
            if not length:
                pos = (pos // 2048 + 1) * 2048
                continue
            rec = data[pos:pos + length]
            pos += length
            name = rec[33:33 + rec[32]]
            if name in (b'\0', b'\1'):
                continue
            name = prefix + name.decode('latin1').split(';')[0].rstrip('.').upper()
            where = struct.unpack_from('<I', rec, 2)[0], struct.unpack_from('<I', rec, 10)[0]
            if rec[25] & 2:
                if depth < 8:
                    self._walk(*where, name + '/', depth + 1)
            else:
                self.files[name] = where

    def find(self, name):
        """Full path of a file by its bare name, in any folder."""
        name = name.upper()
        return next((p for p in self.files if p.split('/')[-1] == name), None)

    def view(self, path):
        """The file's bytes; mapped rather than read for plain images."""
        lba, size = self.files[path]
        if self.sector != 2048 or not size:
            return self.read(lba, size)
        mapped = mmap.mmap(self.file.fileno(), 0, access=mmap.ACCESS_READ)
        return memoryview(mapped)[lba * 2048:lba * 2048 + size]

    def copy(self, path, target):
        lba, size = self.files[path]
        with open(target, 'wb') as out:
            while size:
                part = self.read(lba, min(size, 8 << 20))
                if not part:
                    raise InstallError('%s ends early: the image is incomplete.' % self.path)
                out.write(part)
                size -= len(part)
                lba += len(part) // 2048

    def close(self):
        self.file.close()


class Folder:
    """The same view over a real folder or a disc in a drive."""

    def __init__(self, path):
        self.path = Path(path)
        self.files = {}
        for base, dirs, files in os.walk(self.path):
            depth = len(Path(base).relative_to(self.path).parts)
            if depth >= 2:
                dirs[:] = []
            for f in files:
                self.files.setdefault(f.upper(), Path(base) / f)

    def find(self, name):
        return name.upper() if name.upper() in self.files else None

    def view(self, path):
        with open(self.files[path], 'rb') as f:
            size = os.fstat(f.fileno()).st_size
            return memoryview(mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)) if size else b''

    def copy(self, path, target):
        shutil.copyfile(self.files[path], target)

    def close(self):
        pass


def open_source(path):
    path = Path(path)
    if path.suffix.lower() == '.cue':
        for ext in ('.bin', '.img', '.iso'):
            if path.with_suffix(ext).is_file():
                path = path.with_suffix(ext)
                break
    if path.is_dir():
        return Folder(path)
    if path.is_file():
        return Image(path)
    raise InstallError('%s was not found.' % path)


# ---- PC files ----
def check_vpp(path):
    with open(path, 'rb') as f:
        head = f.read(16)
    size = os.path.getsize(path)
    if len(head) < 16 or struct.unpack_from('<2I', head) != (0x51890ACE, 1) or struct.unpack_from('<I', head, 12)[0] > size:
        raise InstallError('%s is damaged or not a Red Faction file.' % Path(path).name)


def check_pc(paths):
    """The right discs, before any slow work."""
    sources = []
    try:
        for p in paths:
            sources.append(open_source(p))

        def has(name):
            return any(s.find(name) for s in sources)
        if not has('rf.exe') or not has('tables.vpp'):
            if not (has('data1.hdr') and has('data2.cab')):
                raise InstallError('Red Faction PC disc 1 was not found in what you chose.')
            if not has('data3.cab') and not has('music.vpp'):
                raise InstallError('Red Faction PC disc 2 was not found in what you chose.')
        if not has('music.vpp'):
            raise InstallError('The music is on Red Faction PC disc 2, which was not found in what you chose.')
    finally:
        for s in sources:
            s.close()


def gather_pc(paths, out, say, progress):
    """Put every PC file the game needs into out (lower-case names)."""
    sources = [open_source(p) for p in paths]
    done = 0
    try:
        for name in PC_FILES:                       # an installed game, or MUSIC.VPP on disc 2
            for s in sources:
                found = s.find(name)
                if found:
                    say('Copying the PC files')
                    s.copy(found, out / name)
                    done += os.path.getsize(out / name)
                    progress(done / PC_BYTES)
                    break
        missing = {n for n in PC_FILES if not (out / n).is_file()}
        if missing:
            cab = next((s for s in sources if s.find('data1.hdr') and s.find('data2.cab')), None)
            if cab:
                def read(name):
                    for s in [cab] + sources:       # DATA3.CAB is on disc 2
                        if s.find(name):
                            return s.view(s.find(name))
                    raise InstallError('%s is missing: Red Faction disc 2 is needed as well.' % name.upper())
                say('Unpacking the PC disc')
                extract_is6_cab.extract(read, out, missing, lambda size: progress((done + size) / PC_BYTES))
        missing = sorted(n for n in PC_FILES if not (out / n).is_file())
        if missing == ['music.vpp']:
            raise InstallError('The music is on Red Faction PC disc 2. Please add disc 2.')
        if missing:
            raise InstallError('These PC game files were not found: %s.\nChoose the installed game folder, '
                               'or both PC discs.' % ', '.join(missing))
        for name in VPPS:
            check_vpp(out / name)
    finally:
        for s in sources:
            s.close()


def make_shapes(exe_path, out):
    """Crater and Driller shapes: numbers stored inside the player's RF.exe.
    shapes.json holds only their positions; each result is checked by hash."""
    exe = Path(exe_path).read_bytes()
    recipe = json.loads(bundled('shapes.json').read_text())
    a = recipe['anchor']

    def matches(start):
        at = start + a['offset']
        return at >= 0 and zlib.crc32(exe[at:at + a['length']]) == a['crc32']
    start = next((s for s in a['known_starts'] if matches(s)), None)
    if start is None:
        start = next((s for s in range(-a['offset'], len(exe) - a['offset'] - a['length']) if matches(s)), None)
    if start is None:
        raise InstallError('This RF.exe is not a version the installer knows. Use the file from the original '
                           'discs or the 1.20 update.')
    for name, shape in recipe['shapes'].items():
        data = struct.pack('<4s3I3f', b'RFCT', 1, shape['faces'], shape['radius_bits'], 0, 0, 0)
        data += b''.join(b'\0\0\0\0' if w < 0 else exe[start + w:start + w + 4] for w in shape['words'])
        if hashlib.sha256(data).hexdigest() != shape['sha256']:
            raise InstallError('RF.exe does not contain the expected crater data (%s).' % name)
        (out / (name + '.bin')).write_bytes(data)


# ---- PS2 files ----
def open_ps2(path):
    source = open_source(path)
    try:
        if isinstance(source, Folder):
            if not all(source.find(n) for n in ('RF_PS2.VPP', 'INTRO.PSS')):
                raise InstallError('%s does not hold the Red Faction PS2 disc.' % path)
        elif 'DATA/RF_PS2.VPP' not in source.files:
            raise InstallError('%s is not the Red Faction PS2 disc.' % path)
        missing = [m for m in MOVIES if not source.find(m)]
        if missing:
            raise InstallError('The PS2 disc has no %s.' % missing[0].upper())
    except InstallError:
        source.close()
        raise
    return source


def add_ps2(path, out, say, progress):
    source = open_ps2(path)
    try:
        progress.begin('movies')
        say('Copying the movies')
        (out / 'movies').mkdir()
        for n, movie in enumerate(MOVIES):
            source.copy(source.find(movie), out / 'movies' / movie)
            progress((n + 1) / len(MOVIES))
        progress.begin('menus')
        say('Building the menus')
        ps2_peg.TILES = bundled('rf_ps2_tiles.exe')
        archives = {}
        for name in ('RF_PS2.VPP', 'TABLES.VPP'):
            archives[name] = bytes(source.view(source.find(name) if isinstance(source, Folder) else 'DATA/' + name))
        build_ps2_menu_pack.build_from(archives['RF_PS2.VPP'], archives['TABLES.VPP'],
                                       out / 'ps2menu.vpp', bundled('Orbitron.ttf'), progress)
    except (KeyError, StopIteration) as e:
        raise InstallError('This PS2 disc is a version the installer does not know (%s).' % e)
    finally:
        source.close()


def convert_textures(pcdir, out, cwd, progress):
    """rf_dds_pack prints 'P bytes' as it works through the maps archives."""
    total = sum(os.path.getsize(pcdir / n) for n in VPPS if n.startswith('maps'))
    p = subprocess.Popen([str(bundled('rf_dds_pack.exe')), str(pcdir), str(out)], cwd=cwd, stdin=subprocess.DEVNULL,
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace',
                         creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
    last = ''
    try:
        for line in p.stdout:
            if line.startswith('P '):
                progress(int(line[2:]) / total)
            else:
                last = line
        if p.wait():
            raise InstallError('Converting the textures failed: %s' % last.strip())
    finally:
        if p.poll() is None:
            p.kill()
            p.wait()
        p.stdout.close()


# ---- the whole install ----
class Progress:
    """Turns the steps' own counts into one 0..1 figure. SHARES are each
    step's part of a whole install, by measured time."""
    SHARES = dict(pc=.14, textures=.49, movies=.01, menus=.35, finish=.01)

    def __init__(self, report):
        self.report, self.before, self.step = report, 0.0, None

    def begin(self, step):
        if self.step:
            self.before += self.SHARES[self.step]
        self.step = step
        self(0)

    def __call__(self, part):
        self.report(min(1.0, self.before + self.SHARES[self.step] * min(1.0, max(0.0, part))))


def destination(target):
    """Where the game will really go for this choice, and why: 'new', 'again'
    (an earlier install, replaced) or 'inside' (the choice holds other files)."""
    def used(folder):
        return folder.is_dir() and any(folder.iterdir())
    final = Path(target).resolve()
    if final.exists() and not final.is_dir():
        raise InstallError('%s is a file. Choose a folder.' % final)
    if (final / MARKER).is_file():
        return final, 'again'
    if not used(final):
        return final, 'new'
    final = final / FOLDER_NAME
    if final.exists() and not (final / MARKER).is_file() and (not final.is_dir() or used(final)):
        raise InstallError('%s already holds other files. Choose an empty folder.' % final)
    return final, 'inside'


def install(pc, ps2, target, iso=None, say=print, report=lambda part: None):
    """Put the finished game in target itself, ready to copy to the Xbox. A
    folder that already holds something else gets an OpenRedFaction folder
    inside it instead. Work happens in a new private folder there; finished
    files are moved in last. iso: also write a disc image to this path.
    report(0..1) may raise Cancelled to stop. Returns the game folder."""
    if not pc:
        raise InstallError('Choose the Red Faction PC discs.')
    check_pc(pc)                                    # wrong discs: say so before the slow steps
    if ps2:
        open_ps2(ps2).close()
    progress = Progress(report)
    work = None
    try:
        final = destination(target)[0]
        final.mkdir(parents=True, exist_ok=True)
        if shutil.disk_usage(final).free < NEED_BYTES:
            raise InstallError('%s needs 4 GB of free space.' % final.anchor)
        work = Path(tempfile.mkdtemp(prefix='openrf-', dir=final))
        game, pcdir = work / 'game', work / 'pc'
        game.mkdir()
        pcdir.mkdir()
        progress.begin('pc')
        gather_pc(pc, pcdir, say, progress)
        make_shapes(pcdir / 'rf.exe', game)
        progress.begin('textures')
        say('Converting the textures')
        convert_textures(pcdir, game / 'rfdds.vpp', work, progress)
        for name in VPPS + ('bluebeard.bty',):
            os.replace(pcdir / name, game / name)
        if ps2:
            add_ps2(ps2, game, say, progress)
        progress.begin('finish')
        say('Finishing')
        shutil.copyfile(bundled('default.xbe'), game / 'default.xbe')
        shutil.copyfile(bundled('openrf.ini'), game / 'openrf.ini')
        (game / 'tester-profile.flag').write_bytes(b'RFTEST1\n')
        if iso:
            say('Writing the disc image')
            xdvdfs.write(game, iso)
        # Only names this installer makes are replaced; nothing else is touched.
        (final / MARKER).write_text('Made by the OpenRedFaction installer from your own discs. Do not share.\n')
        old = work / 'previous'
        old.mkdir()
        for item in sorted(game.iterdir()):
            if (final / item.name).exists():
                os.replace(final / item.name, old / item.name)
            os.replace(item, final / item.name)
    except OSError as e:
        raise InstallError('Could not finish: %s' % e)
    except (SystemExit, zlib.error, struct.error, ValueError, IndexError) as e:
        raise InstallError('A disc image could not be read; it may be damaged (%s).' % e)
    finally:
        if work:
            shutil.rmtree(work, ignore_errors=True)
    report(1.0)
    say('Done.')
    return final


# ---- window ----
BACK, PANEL, TEXT, DIM, RED, HOT, BAD = '#141416', '#232327', '#ececec', '#9a9aa2', '#a81f1f', '#cf2f2f', '#ff7a6b'


def window(chosen=(), start_now=False):
    """The whole installer on one screen. chosen: values for the four rows,
    start_now: press Start (both for checking the packaged program)."""
    import ctypes
    import queue
    import tkinter as tk
    from tkinter import filedialog
    try:
        ctypes.windll.shcore.SetProcessDpiAwareness(1)
    except (AttributeError, OSError):
        pass
    root = tk.Tk()
    root.title('OpenRedFaction installer')
    root.configure(bg=BACK)
    root.resizable(False, False)
    icon = tk.PhotoImage(width=32, height=32)
    icon.put(RED, to=(2, 2, 30, 30))
    root.iconphoto(True, icon)
    unit = root.winfo_fpixels('1i') / 96            # display scaling
    font, small, big = ('Segoe UI', 10), ('Segoe UI', 9), ('Segoe UI Semibold', 16)
    frame = tk.Frame(root, bg=BACK, padx=int(24 * unit), pady=int(20 * unit))
    frame.grid()
    tk.Label(frame, text='Red Faction for Xbox', font=big, bg=BACK, fg=TEXT).grid(row=0, column=0, columnspan=3, sticky='w')
    tk.Label(frame, text='Builds the game folder from your own discs.', font=small, bg=BACK, fg=DIM).grid(
        row=1, column=0, columnspan=3, sticky='w', pady=(0, int(14 * unit)))

    def make_button(text, command, strong=False):
        return tk.Button(frame, text=text, command=command, font=font, relief='flat', bd=0, cursor='hand2',
                         bg=RED if strong else PANEL, fg=TEXT, activebackground=HOT if strong else '#34343a',
                         activeforeground=TEXT, disabledforeground='#77777d', padx=int(16 * unit), pady=int(5 * unit))

    images = [('Disc images', '*.iso *.bin *.img *.cue'), ('All files', '*.*')]
    rows = ('Destination folder', 'PC disc 1', 'PC disc 2', 'PS2 disc')
    values, buttons = [tk.StringVar(value=v) for v in (list(chosen) + [''] * 4)[:4]], []

    events, stop = queue.Queue(), threading.Event()
    state = dict(running=False, closing=False, part=0.0)

    def pick(n):
        got = filedialog.askdirectory(title=rows[0], mustexist=False) if n == 0 else \
            filedialog.askopenfilename(title=rows[n], filetypes=images)
        if got:
            values[n].set(os.path.normpath(got))
    for n, label in enumerate(rows):
        tk.Label(frame, text='%d.  %s' % (n + 1, label), font=font, bg=BACK, fg=TEXT).grid(
            row=n + 2 + (n > 0), column=0, sticky='w', padx=(0, int(14 * unit)), pady=int(5 * unit))
        box = tk.Entry(frame, textvariable=values[n], width=56, font=font, relief='flat', bg=PANEL, fg=TEXT,
                       insertbackground=TEXT, disabledbackground=PANEL, disabledforeground=DIM, highlightthickness=1,
                       highlightbackground='#3a3a40', highlightcolor=RED, selectbackground=RED)
        box.grid(row=n + 2 + (n > 0), column=1, ipady=int(4 * unit))
        button = make_button('Browse', lambda n=n: pick(n))
        button.grid(row=n + 2 + (n > 0), column=2, padx=(int(10 * unit), 0), pady=int(3 * unit), sticky='ew')
        buttons += [box, button]

    # Always says where the files will really go, before Start.
    where = tk.Label(frame, font=small, bg=BACK, justify='left', anchor='nw', height=2, wraplength=int(480 * unit))
    where.grid(row=3, column=1, columnspan=2, sticky='w', pady=(0, int(6 * unit)))

    def show_where(*_):
        text, color = 'All game files go straight into the folder you choose. Pick an empty one.', DIM
        chosen_folder = values[0].get().strip().strip('"')
        if chosen_folder and not state['running']:
            try:
                final, why = destination(chosen_folder)
                text, color = {'new': ('All game files will go straight into this folder.', '#7fd18a'),
                               'again': ('This replaces the game installed here before.', '#7fd18a'),
                               'inside': ('This folder already has files in it, so the game will go into a new folder '
                                          'inside it:\n%s' % final, '#ffc857')}[why]
            except (InstallError, OSError, ValueError) as e:
                text, color = str(e), BAD
        if not state['running']:
            where.configure(text=text, fg=color)

    bar = tk.Canvas(frame, height=int(24 * unit), bg=PANEL, highlightthickness=0)
    bar.grid(row=7, column=0, columnspan=2, sticky='ew', pady=(int(18 * unit), 0))
    fill = bar.create_rectangle(0, 0, 0, 0, fill=RED, width=0)
    percent = bar.create_text(0, 0, text='0%', fill=TEXT, font=small)
    status = tk.Label(frame, text='Choose the folder and the three disc images, then press Start.', font=small, bg=BACK,
                      fg=DIM, justify='left', anchor='nw', height=3, wraplength=int(620 * unit))
    status.grid(row=8, column=0, columnspan=3, sticky='w', pady=(int(8 * unit), 0))

    def show(part):
        state['part'] = part
        w, h = bar.winfo_width(), bar.winfo_height()
        bar.coords(fill, 0, 0, int(w * part), h)
        bar.coords(percent, w // 2, h // 2)
        bar.itemconfigure(percent, text='%d%%' % int(part * 100))

    def report(part):
        if stop.is_set():
            raise Cancelled()
        events.put(('part', part))

    def work(folder, pc1, pc2, ps2):
        try:
            events.put(('done', install([pc1, pc2], ps2, folder, say=lambda t: events.put(('say', t)), report=report)))
        except Cancelled:
            events.put(('error', 'Stopped.'))
        except InstallError as e:
            events.put(('error', str(e)))
        except BaseException as e:                  # never leave the window waiting for a dead worker
            events.put(('error', 'Something unexpected went wrong (%s: %s).' % (type(e).__name__, e)))

    def begin():
        got = [v.get().strip().strip('"') for v in values]
        empty = [rows[n] for n in range(4) if not got[n]]
        if empty:
            status.configure(text='Still to choose: %s.' % ', '.join(empty), fg=BAD)
            return
        show_where()
        state['running'] = True
        for b in buttons:
            b.configure(state='disabled')
        show(0)
        status.configure(text='Checking the discs', fg=TEXT)
        threading.Thread(target=work, args=got, daemon=True).start()
    start = make_button('Start', begin, strong=True)
    start.grid(row=7, column=2, sticky='ew', padx=(int(10 * unit), 0), pady=(int(18 * unit), 0))
    buttons.append(start)

    def poll():
        try:
            while True:
                kind, value = events.get_nowait()
                if kind == 'part':
                    show(value)
                elif kind == 'say':
                    status.configure(text=value, fg=TEXT)
                else:
                    state['running'] = False
                    for b in buttons:
                        b.configure(state='normal')
                    if kind == 'done':
                        values[0].set(str(value))
                        where.configure(text='All game files are in this folder.', fg='#7fd18a')
                        show(1.0)
                        status.configure(text='Finished. This folder is ready to copy to the Xbox by FTP:\n%s' % value, fg='#7fd18a')
                    else:
                        status.configure(text=value, fg=BAD)
        except queue.Empty:
            pass
        if state['closing'] and not state['running']:
            root.destroy()
            return
        root.after(60, poll)

    def close():
        """Closing mid-install stops at the next step mark and removes the unfinished files first."""
        state['closing'] = True
        stop.set()
        if state['running']:
            status.configure(text='Stopping and removing the unfinished files...', fg=TEXT)
    root.protocol('WM_DELETE_WINDOW', close)
    values[0].trace_add('write', show_where)
    show_where()
    root.update()
    show(0)
    try:                                            # dark title bar (Windows 10 2004 and later)
        on = ctypes.c_int(1)
        handle = ctypes.windll.user32.GetParent(root.winfo_id())
        ctypes.windll.dwmapi.DwmSetWindowAttribute(ctypes.c_void_p(handle), 20, ctypes.byref(on), 4)
        root.withdraw()
        root.deiconify()
    except (AttributeError, OSError):
        pass
    poll()
    if start_now:
        root.after(300, start.invoke)
    root.mainloop()


def main():
    if len(sys.argv) == 1:
        return window()
    if FROZEN:                                      # a window program has no terminal to write to
        sys.stdout = sys.stderr = open(Path(sys.executable).with_suffix('.log'), 'w', buffering=1, encoding='utf-8')
    parser = argparse.ArgumentParser(description='Build the Xbox game from your own Red Faction discs.')
    parser.add_argument('--pc', action='append', required=True, help='installed game folder, disc image or drive (repeat for disc 2)')
    parser.add_argument('--ps2', help='PS2 disc image or drive')
    parser.add_argument('--out', required=True, help='folder for the finished game')
    parser.add_argument('--iso', help='also write a disc image to this file')
    parser.add_argument('--window', action='store_true', help='open the window with these choices and press Start')
    args = parser.parse_args()
    if args.window:
        return window([args.out] + (args.pc + [''])[:2] + [args.ps2 or ''], True)
    try:
        print(install(args.pc, args.ps2, args.out, args.iso))
    except InstallError as e:
        sys.exit('Error: %s' % e)
    except Exception as e:                          # a plain message instead of a traceback
        sys.exit('Error: something unexpected went wrong (%s: %s)' % (type(e).__name__, e))


if __name__ == '__main__':
    main()
