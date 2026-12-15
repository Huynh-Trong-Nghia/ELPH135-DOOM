#!/usr/bin/env python3
"""Rebuild the damaged lump directory tail of an Ultimate Doom WAD (flats matched by content against Doom2.wad).
usage: repair_doom_wad.py DOOM3.WAD Doom2.wad OUT_DOOM.WAD"""
import struct, hashlib, sys
src, ref, out = sys.argv[1:4]
d3 = open(src,'rb').read(); d2 = open(ref,'rb').read()
def ents(d):
    sig,n,off = struct.unpack('<4sii', d[:12]); r=[]
    for i in range(n):
        p,s,nm = struct.unpack('<ii8s', d[off+i*16:off+i*16+16]); r.append([p,s,nm.split(b'\0')[0]])
    return r
sig,n,off = struct.unpack('<4sii', d3[:12]); e3 = ents(d3); e2 = ents(d2)
good = lambda e: e[0]>=0 and e[1]>=0 and e[0]+e[1]<=off and all(32<=c<127 for c in e[2])
first_bad = next(i for i,e in enumerate(e3) if not good(e))
h2 = {hashlib.md5(d2[p:p+s]).hexdigest(): nm for p,s,nm in e2 if s==4096}
new = e3[:first_bad]; q = new[-1][0]+new[-1][1]
while q+4096 <= off:
    new.append([q,4096,h2[hashlib.md5(d3[q:q+4096]).hexdigest()]]); q += 4096
for nm in (b'F1_END',b'F2_START',b'F2_END',b'F_END'): new.append([0,0,nm])
assert len(new)==n and q==off, "layout differs from the expected Ultimate Doom tail"
o = bytearray(d3[:off])
for p,s,nm in new: o += struct.pack('<ii8s', p, s, nm.ljust(8,b'\0'))
open(out,'wb').write(o); print("ok", len(o))
