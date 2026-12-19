#!/usr/bin/env python3
"""LabVIEW RSRC (VI/CTL/LLB) block table parser. Usage: rsrc.py FILE [BLOCK]"""
import sys, struct, hashlib
def parse(d):
    assert d[:4] == b'RSRC'
    ftype = d[8:12]
    info_off, info_sz, data_off, data_sz = struct.unpack('>IIII', d[16:32])
    p = info_off + 32
    _, _, _, bi_off, bi_sz = struct.unpack('>5I', d[p:p+20])
    bi = info_off + bi_off
    (cnt,) = struct.unpack('>I', d[bi:bi+4]); cnt += 1
    blocks = []
    for i in range(cnt):
        ident, scount, soff = struct.unpack('>4sII', d[bi+4+12*i: bi+16+12*i])
        secs = []
        for j in range(scount+1):
            q = bi + soff + 20*j
            idx, name_off, i3, doff, i5 = struct.unpack('>iIIII', d[q:q+20])
            a = data_off + doff
            (sz,) = struct.unpack('>I', d[a:a+4])
            secs.append((idx, d[a+4:a+4+sz]))
        blocks.append((ident.decode('latin1'), secs))
    return ftype.decode('latin1'), blocks
def vers(b):
    maj, mnb, stage, build = b[0], b[1], b[2], b[3]
    return f"{maj:x}.{mnb>>4:x}.{mnb&15:x} stage={stage:#x} build={build}"
if __name__ == '__main__':
    d = open(sys.argv[1],'rb').read()
    ft, blocks = parse(d)
    print('type', ft)
    for ident, secs in blocks:
        for idx, data in secs:
            extra = ''
            if ident == 'vers': extra = vers(data) + ' ' + repr(data[4:40])
            if ident == 'BDPW': extra = data[:16].hex() + (' (EMPTY PASSWORD)' if data[:16].hex()=='d41d8cd98f00b204e9800998ecf8427e' else ' (PROTECTED?)')
            print(f'  {ident} sec={idx} len={len(data)} {extra}')
