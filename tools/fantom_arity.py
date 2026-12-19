#!/usr/bin/env python3
"""Estimate arg count + calling convention of fantom.dll C exports by disassembly."""
import sys, subprocess, re
dll = sys.argv[1]
p = subprocess.run(['objdump', '-p', dll], capture_output=True, text=True).stdout
base = int(re.search(r'ImageBase\s+([0-9a-f]+)', p).group(1), 16)
eat = re.findall(r'\[\s*(\d+)\] \+base\[\s*\d+\] ([0-9a-f]{8}) Export RVA', p)
names = re.findall(r'\[\s*(\d+)\] \+base\[\s*\d+\]\s+[0-9a-f]{4} (\S+)\n', p)
rva = {int(i): int(r, 16) for i, r in eat}
for hint, name in names:
    if not name.startswith('nFANTOM100_'): continue
    a = base + rva[int(hint)]
    dis = subprocess.run(['objdump', '-d', '-M', 'intel', '--no-show-raw-insn', f'--start-address={a:#x}', f'--stop-address={a+0x200:#x}', dll], capture_output=True, text=True).stdout
    mx, ret = 0, None
    frame = False
    for line in dis.splitlines()[7:]:
        if 'mov    ebp,esp' in line: frame = True
        for m in re.finditer(r'\[(esp|ebp)\+0x([0-9a-f]+)\]', line):
            off = int(m.group(2), 16)
            if m.group(1) == 'ebp' and off >= 8: mx = max(mx, (off - 8) // 4 + 1)
            if m.group(1) == 'esp' and not frame and off >= 4 and off < 0x40: mx = max(mx, (off - 4) // 4 + 1)
        m = re.search(r'\sret\s*(0x[0-9a-f]+)?\s*$', line)
        if m: ret = m.group(1) or '0'; break
    print(f'{name} {mx} {ret}')
