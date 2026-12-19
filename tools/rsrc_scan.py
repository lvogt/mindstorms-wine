#!/usr/bin/env python3
"""Minimal LabVIEW RSRC container scanner: prints file type, 'vers' and block types."""
import sys, struct, re, collections
KNOWN = re.compile(rb'(LVSR|vers|BDPW|BDHb|BDHc|BDHP|BDH[a-z]|FPHb|FPHc|FPH[a-z]|VICD|LIvi|LIfp|LIbd|DSIM|CONP|CPC2|ICON|icl8|STRG|DFDS|VCTP|DTHP|HIST|MUID|LVIN|LVAR|RTSG|DSTM|FTAB|CPMp|LIds|TM80|VITS|CCST|VIDS|BDSE|BDEx|FPEx|FPSE|LIBN|FLDR)')
def scan(path):
    d = open(path,'rb').read()
    if d[:4] != b'RSRC': return None
    ftype = d[8:12].decode('latin1')
    info_off, info_sz = struct.unpack('>II', d[16:24])
    info = d[info_off:info_off+info_sz]
    codes = collections.Counter(m.group(0).decode() for m in KNOWN.finditer(info))
    # version: search 'vers' payload is hard without full parse; scan for LV version-ish strings in data
    return ftype, codes
if __name__ == '__main__':
    agg = collections.Counter(); n=0
    for p in sys.argv[1:]:
        r = scan(p)
        if not r: continue
        n+=1
        ftype, codes = r
        agg.update(codes.keys())
        if len(sys.argv) < 6: print(p, ftype, dict(codes))
    print(f'-- {n} RSRC files; block types present in how many files:')
    for k,v in agg.most_common(): print(f'{v:6d} {k}')
