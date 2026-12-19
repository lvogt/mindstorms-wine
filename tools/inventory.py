#!/usr/bin/env python3
"""Inventory all LabVIEW VIs (standalone + nested in LLBs) under a dir."""
import sys, os, struct, collections, re
sys.path.insert(0, os.path.dirname(__file__))
from rsrc import parse
EMPTY = 'd41d8cd98f00b204e9800998ecf8427e'
def iter_rsrc(path):
    d = open(path, 'rb').read()
    if d[:4] != b'RSRC': return
    if d[8:12] == b'LVAR':
        for m in re.finditer(re.escape(b'RSRC\r\n\x00\x03LVIN') + b'|' + re.escape(b'RSRC\r\n\x00\x03LVCC'), d):
            s = m.start()
            sub = d[s:]
            io = struct.unpack('>I', sub[16:20])[0]
            # skip the header copy inside the info section of an already-seen file
            if io > len(sub) or sub[io:io+4] != b'RSRC': continue
            yield path + '::@%x' % s, sub
    else:
        yield path, d
stats = collections.Counter(); bytes_vicd = 0; rows = []
for root, _, files in os.walk(sys.argv[1]):
    for f in files:
        if not f.lower().endswith(('.vi', '.ctl', '.llb', '.vit', '.ctt')): continue
        for name, d in iter_rsrc(os.path.join(root, f)):
            try: ft, blocks = parse(d)
            except Exception as e: stats['parse_error'] += 1; continue
            b = {k: s for k, s in blocks}
            has_bd = any(k.startswith('BDH') for k in b)
            pw = b.get('BDPW', [(0, b'')])[0][1][:16].hex()
            vicd = sum(len(x[1]) for x in b.get('VICD', []))
            bytes_vicd += vicd
            kind = 'llb' if '::@' in name else 'file'
            stats[f'{kind}:total'] += 1
            stats[f'{kind}:diagram' if has_bd else f'{kind}:no_diagram'] += 1
            if 'BDPW' in b: stats[f'{kind}:pw_' + ('empty' if pw == EMPTY else 'set')] += 1
            if has_bd and pw and pw != EMPTY: stats[f'{kind}:diagram+pw_set'] += 1
            if vicd: stats[f'{kind}:has_machine_code'] += 1
            rows.append((name, ft, has_bd, pw == EMPTY, vicd))
for k in sorted(stats): print(f'{stats[k]:6d} {k}')
print('total VICD (compiled x86) bytes: %.1f MB' % (bytes_vicd / 1e6))
# per top-level dir
per = collections.defaultdict(collections.Counter)
for n, ft, bd, pe, v in rows:
    top = os.path.relpath(n.split('::')[0], sys.argv[1]).split(os.sep)
    key = top[0] if top[0] != 'vi.lib' else 'vi.lib'
    if n.endswith('.llb') or '::' in n: key = os.path.relpath(n.split('::')[0], sys.argv[1])
    per[key]['n'] += 1; per[key]['bd'] += bd; per[key]['pw_empty'] += pe
print('\n%-55s %5s %5s %5s' % ('location', 'VIs', 'diag', 'nopw'))
for k, c in sorted(per.items(), key=lambda x: -x[1]['n']):
    print('%-55s %5d %5d %5d' % (k[:55], c['n'], c['bd'], c['pw_empty']))
