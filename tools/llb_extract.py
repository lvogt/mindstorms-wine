#!/usr/bin/env python3
"""Extract VIs from LabVIEW 7.x LLBs (CPRF = zero-elided, UCRF = plain). Usage: llb_extract.py LLB OUTDIR"""
import sys, os, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rsrc import parse

def unzero(x):
    """CPRF decoder (reversed from MINDSTORMSNXT.exe @0x504f30): u32be size, bitmask (LSB first), literals."""
    n = struct.unpack('>I', x[:4])[0]
    mask = x[4:4 + (n + 7) // 8]
    lit = memoryview(x)[4 + (n + 7) // 8:]
    out = bytearray(n); j = 0
    for i in range(n):
        if mask[i >> 3] >> (i & 7) & 1:
            out[i] = lit[j]; j += 1
    return bytes(out)

def entries(path):
    d = open(path, 'rb').read()
    ft, blocks = parse(d)
    b = dict(blocks)
    names = {idx: data[3:3 + data[2]].decode('latin1') if data[:2] == b'\x00\x01' else data[1:1 + data[0]].decode('latin1')
             for idx, data in b.get('STR#', [])}
    for kind in ('CPRF', 'UCRF'):
        for idx, data in b.get(kind, []):
            yield names.get(idx, f'entry_{idx}'), (unzero(data) if kind == 'CPRF' else data)

if __name__ == '__main__':
    os.makedirs(sys.argv[2], exist_ok=True)
    n = 0
    for name, data in entries(sys.argv[1]):
        safe = name.replace('/', '_').replace('\\', '_')
        open(os.path.join(sys.argv[2], safe), 'wb').write(data); n += 1
    print(f'{n} entries -> {sys.argv[2]}')
