#!/usr/bin/env python3
"""List or extract the files of a Windows Installer package (.msi + external .cab) without Windows.

  msi_files.py list    PACKAGE.msi [PATH_FILTER]
  msi_files.py extract PACKAGE.msi OUTDIR [PATH_FILTER]

Paths are the installed paths below TARGETDIR (e.g. "LEGO Software/LEGO MINDSTORMS NXT/engine/...").
PATH_FILTER keeps paths containing that text. The tables are read with 7z (MSI streams) and the
files unpacked with cabextract from the cabinet(s) named in the Media table, next to the .msi.
"""
import os
import shutil
import struct
import subprocess
import sys
import tempfile

MSITYPE_STRING = 0x0800


class Msi:
    def __init__(self, path):
        self.path = path
        self.tmp = tempfile.mkdtemp(prefix='msi_')
        subprocess.run(['7z', 'x', '-y', '-bso0', '-bsp0', '-o' + self.tmp, path,
                        '!_StringPool', '!_StringData', '!_Columns', '!File', '!Component',
                        '!Directory', '!Media'], check=True)
        self._strings()
        self.columns = {}
        cols = self._read_table('_Columns', [('Table', MSITYPE_STRING), ('Number', 2),
                                             ('Name', MSITYPE_STRING), ('Type', 2)])
        for t, num, name, typ in cols:
            self.columns.setdefault(t, []).append((num & 0x7fff, name, typ))

    def close(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def _stream(self, name):
        p = os.path.join(self.tmp, '!' + name)
        return open(p, 'rb').read() if os.path.exists(p) else b''

    def _strings(self):
        pool, data = self._stream('_StringPool'), self._stream('_StringData')
        codepage = struct.unpack_from('<I', pool, 0)[0]
        self.long_refs = bool(codepage & 0x80000000)
        enc = 'cp%d' % (codepage & 0xffff) if codepage & 0xffff else 'latin-1'
        words = struct.unpack('<%dH' % (len(pool) // 2), pool)
        self.strs = [None]
        i, off, count = 2, 0, len(words) // 2
        while i // 2 < count:
            length, refs = words[i], words[i + 1]
            if length == 0 and refs == 0:
                self.strs.append('')
                i += 2
                continue
            if length == 0:                          # >64k string: real length in the next entry
                length = (words[i + 3] << 16) + words[i + 2]
                i += 4
            else:
                i += 2
            try:
                self.strs.append(data[off:off + length].decode(enc))
            except (LookupError, UnicodeDecodeError):
                self.strs.append(data[off:off + length].decode('latin-1'))
            off += length

    def _read_table(self, name, cols):
        raw = self._stream(name)
        sref = 3 if self.long_refs else 2
        widths = [sref if typ & MSITYPE_STRING else (4 if (typ & 0xff) == 4 else 2) for _, typ in cols]
        rows = len(raw) // sum(widths) if raw else 0
        out = [[None] * len(cols) for _ in range(rows)]
        off = 0
        for c, ((_, typ), w) in enumerate(zip(cols, widths)):      # column-wise storage
            for r in range(rows):
                v = int.from_bytes(raw[off:off + w], 'little')
                off += w
                if typ & MSITYPE_STRING:
                    out[r][c] = self.strs[v] if 0 < v < len(self.strs) else None
                elif w == 2:
                    out[r][c] = (v ^ 0x8000) if v else None
                else:
                    out[r][c] = (v ^ 0x80000000) if v else None
        return out

    def table(self, name):
        cols = sorted(self.columns[name])
        rows = self._read_table(name, [(n, t) for _, n, t in cols])
        names = [n for _, n, _ in cols]
        return [dict(zip(names, r)) for r in rows]


def long_name(s):
    return s.split('|')[-1] if s else s


def files(msi):
    dirs = {d['Directory']: d for d in msi.table('Directory')}
    cache = {}

    def dir_path(key):
        if key in cache:
            return cache[key]
        if key not in dirs:                          # added at install time by a custom action
            return '<%s>' % key
        d = dirs[key]
        target = (d['DefaultDir'] or '.').split(':')[0]
        name = long_name(target)
        parent = d['Directory_Parent']
        if not parent or parent == key:              # TARGETDIR / SourceDir
            p = ''
        else:
            p = dir_path(parent)
            if name != '.':
                p = p + '/' + name if p else name
        cache[key] = p
        return p

    comps = {c['Component']: c for c in msi.table('Component')}
    for f in msi.table('File'):
        comp = comps.get(f['Component_'])
        if comp:
            d = dir_path(comp['Directory_'])
            yield f['File'], (d + '/' if d else '') + long_name(f['FileName']), f['Sequence']


def main(argv):
    if len(argv) < 3 or argv[1] not in ('list', 'extract'):
        sys.exit(__doc__)
    cmd, pkg = argv[1], argv[2]
    outdir = argv[3] if cmd == 'extract' else None
    filt = argv[4] if cmd == 'extract' and len(argv) > 4 else (argv[3] if cmd == 'list' and len(argv) > 3 else '')
    msi = Msi(pkg)
    try:
        sel = [(k, p) for k, p, _ in files(msi) if filt in p]
        if cmd == 'list':
            try:
                for _, p in sel:
                    print(p)
            except BrokenPipeError:
                pass
            return
        cabs = [m['Cabinet'] for m in msi.table('Media') if m.get('Cabinet')]
        keys = {k: p for k, p in sel}
        work = tempfile.mkdtemp(prefix='cab_')
        try:
            for cab in cabs:
                if cab.startswith('#'):
                    sys.exit('embedded cabinets are not supported: ' + cab)
                src = os.path.join(os.path.dirname(pkg), cab)
                if not os.path.exists(src):                      # case-insensitive lookup
                    low = {n.lower(): n for n in os.listdir(os.path.dirname(pkg) or '.')}
                    src = os.path.join(os.path.dirname(pkg), low.get(cab.lower(), cab))
                r = subprocess.run(['cabextract', '-q', '-d', work, src], stderr=subprocess.PIPE, text=True)
                if r.returncode:                                 # e.g. a split/manifest cabinet
                    print('note: %s: %s' % (cab, r.stderr.strip().splitlines()[-1] if r.stderr.strip() else 'error'),
                          file=sys.stderr)
            n = 0
            for key, path in keys.items():
                if not key or '/' in key or '\\' in key or key in ('.', '..'):
                    continue                                     # cabinet member names are plain
                s = os.path.join(work, key)
                if not os.path.isfile(s):
                    continue
                parts = [x for x in path.replace('\\', '/').split('/') if x not in ('', '.')]
                if '..' in parts:                                # never write outside OUTDIR
                    print('skipped unsafe path: ' + path, file=sys.stderr)
                    continue
                d = os.path.join(outdir, *parts)
                os.makedirs(os.path.dirname(d), exist_ok=True)
                shutil.move(s, d)
                n += 1
            print('%d of %d files extracted' % (n, len(keys)), file=sys.stderr)
            if n < len(keys):
                sys.exit(1)
        finally:
            shutil.rmtree(work, ignore_errors=True)
    finally:
        msi.close()


if __name__ == '__main__':
    main(sys.argv)
