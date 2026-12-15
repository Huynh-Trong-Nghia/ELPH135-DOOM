#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""check_pwad.py - will this WAD run on the DOOM port (a VANILLA engine, doomgeneric/Chocolate-style)?

usage: check_pwad.py PWAD [--iwad DOOM2.WAD]

Reports what a vanilla engine cannot handle: ZDoom/GZDoom lumps (DECORATE, ZSCRIPT, ACS, UDMF), PNG graphics, extended or missing
nodes, Boom/ZDoom line specials, thing types that DOOM does not know (fatal: "P_SpawnMapThing: Unknown type"), a TEXTURE1/PNAMES
that replaces the IWAD's list, DEHACKED (ignored), non-MUS music. It never modifies the file.
"""
import struct, sys, re, collections

VANILLA_THINGS = set([5, 6, 7, 8, 9, 10, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 2001, 2002, 2003, 2004, 2005, 2006, 2007, 2008, 2010, 2011, 2012, 2013, 2014, 2015, 2018, 2019, 2022, 2023, 2024, 2025, 2026, 2028, 2035, 2045, 2046, 2047, 2048, 2049, 3001, 3002, 3003, 3004, 3005, 3006])
VANILLA_THINGS |= {1, 2, 3, 4, 11, 14}            # player starts, deathmatch start, teleport destination
MAX_VANILLA_SPECIAL = 141                          # Doom 2's highest line special; above = Boom/MBF/ZDoom
ZLUMPS = {"DECORATE": "DECORATE actors (ZDoom)", "ZSCRIPT": "ZScript (GZDoom)", "TEXTMAP": "UDMF map",
          "BEHAVIOR": "ACS bytecode (Hexen/ZDoom map)", "SCRIPTS": "ACS source", "ZNODES": "ZDoom extended nodes",
          "GLDEFS": "GZDoom lights", "ZMAPINFO": "ZMAPINFO", "MAPINFO": "MAPINFO (ZDoom/Hexen)", "UMAPINFO": "UMAPINFO (port feature)",
          "SNDINFO": "SNDINFO", "KEYCONF": "KEYCONF", "ANIMDEFS": "ANIMDEFS", "TEXTURES": "TEXTURES (ZDoom)", "LANGUAGE": "LANGUAGE",
          "DEHACKED": "DEHACKED/BEX patch (the port loads it; vanilla DEHACKED only, no MBF/DSDhacked)", "SBARINFO": "SBARINFO (ZDoom HUD)", "MENUDEF": "MENUDEF"}

def load(path):
    d = open(path, "rb").read()
    sig, n, off = struct.unpack("<4sii", d[:12])
    if sig not in (b"IWAD", b"PWAD"): sys.exit("not a WAD file (header %r)" % sig)
    ents = []
    for i in range(n):
        p, s, nm = struct.unpack("<ii8s", d[off + i * 16: off + i * 16 + 16])
        ents.append((p, s, nm.split(b"\0")[0].decode("latin1").upper()))
    return d, sig, ents

def tex_count(d, ents, name):
    for p, s, nm in ents:
        if nm == name and s >= 4: return struct.unpack("<i", d[p:p + 4])[0]
    return None

def main():
    a = sys.argv[1:]
    if not a: sys.exit(__doc__)
    path = a[0]; iwad = a[a.index("--iwad") + 1] if "--iwad" in a else None
    d, sig, ents = load(path); names = [e[2] for e in ents]
    bad = []; warn = []; info = []
    print("%s: %s, %d lumps, %.1f MB" % (path, sig.decode(), len(ents), len(d) / 1048576.0))
    # ---- ZDoom lumps
    cnt = collections.Counter(names)
    for k, why in ZLUMPS.items():
        if cnt[k]:
            (warn if k in ("DEHACKED", "SNDINFO", "KEYCONF", "ANIMDEFS", "LANGUAGE", "MENUDEF", "UMAPINFO") else bad).append("%s x%d: %s" % (k, cnt[k], why))
    # ---- PNG graphics
    png = [nm for p, s, nm in ents if s > 8 and d[p:p + 4] == b"\x89PNG"]
    if png: bad.append("%d PNG graphics (e.g. %s): the vanilla engine reads them as garbage -> 'Bad V_DrawPatch' or a crash" % (len(png), ", ".join(png[:4])))
    # ---- texture lists
    t1, pn = tex_count(d, ents, "TEXTURE1"), tex_count(d, ents, "PNAMES")
    if t1 is not None and sig == b"PWAD":
        base = None
        if iwad:
            bd, _, be = load(iwad); base = tex_count(bd, be, "TEXTURE1")
        msg = "TEXTURE1 with %d textures replaces the IWAD's whole list" % t1
        if base: msg += " (%d in the IWAD)" % base
        (bad if (base and t1 < base) or (not base and t1 < 100) else warn).append(msg + ": vanilla uses only the LAST TEXTURE1/PNAMES, so base textures vanish -> 'R_TextureNumForName: ... not found'. Merge the lists first.")
    # ---- music
    nonmus = []
    for p, s, nm in ents:
        if nm.startswith("D_") and s > 4 and d[p:p + 4] != b"MUS\x1a": nonmus.append(nm)
    if nonmus: warn.append("%d music lumps are not MUS (MIDI/OGG/MP3): silent on the port (%s...)" % (len(nonmus), ", ".join(nonmus[:3])))
    # ---- maps
    i = 0; nmaps = 0
    while i < len(ents):
        nm = ents[i][2]
        nxt = ents[i + 1][2] if i + 1 < len(ents) else ""
        if re.fullmatch(r"MAP\d\d|E\dM\d", nm) or (nxt in ("THINGS", "TEXTMAP") and ents[i][1] == 0):
            sub = {}
            for j in range(i + 1, min(i + 13, len(ents))):
                nj = ents[j + 1][2] if j + 1 < len(ents) else ""
                if re.fullmatch(r"MAP\d\d|E\dM\d", ents[j][2]) or (nj in ("THINGS", "TEXTMAP") and ents[j][1] == 0): break
                sub[ents[j][2]] = ents[j]
            nmaps += 1; prob = []; fatal = []
            if "TEXTMAP" in sub: fatal.append("UDMF map")
            elif "BEHAVIOR" in sub: fatal.append("Hexen format / ACS")
            else:
                miss = [k for k in ("THINGS", "LINEDEFS", "SIDEDEFS", "VERTEXES", "SEGS", "SSECTORS", "NODES", "SECTORS", "REJECT", "BLOCKMAP") if k not in sub]
                if any(k in miss for k in ("SEGS", "SSECTORS", "NODES")): fatal.append("no BSP nodes (%s missing): needs a node builder" % "/".join(m for m in miss if m in ("SEGS", "SSECTORS", "NODES")))
                if "NODES" in sub and d[sub["NODES"][0]: sub["NODES"][0] + 4] in (b"XNOD", b"ZNOD", b"XGLN", b"XGL2", b"XGL3", b"ZGLN"): fatal.append("ZDoom extended nodes")
                if "THINGS" in sub:
                    p, s, _ = sub["THINGS"]; ty = collections.Counter(struct.unpack("<hhhhh", d[p + k * 10: p + k * 10 + 10])[3] for k in range(s // 10))
                    unk = {t: c for t, c in ty.items() if t not in VANILLA_THINGS}
                    if unk: fatal.append("%d unknown thing types %s ('P_SpawnMapThing: Unknown type' stops the game)" % (len(unk), sorted(unk)[:6]))
                if "LINEDEFS" in sub:
                    p, s, _ = sub["LINEDEFS"]; sp = collections.Counter(struct.unpack("<hhhhh", d[p + k * 14: p + k * 14 + 10])[3] for k in range(s // 14))
                    hi = sorted(t for t in sp if t > MAX_VANILLA_SPECIAL)
                    if hi: prob.append("%d Boom/ZDoom line specials %s (do nothing)" % (len(hi), hi[:5]))
            if fatal: bad.append("map %s: %s" % (nm, "; ".join(fatal + prob)))
            elif prob: warn.append("map %s: %s" % (nm, "; ".join(prob)))
            else: info.append(nm)
        i += 1
    print("maps: %d (%d without a problem found)" % (nmaps, len(info)))
    for x in bad: print("  [WON'T RUN] " + x)
    for x in warn: print("  [WARNING]   " + x)
    print("VERDICT: " + ("needs a ZDoom-class engine (GZDoom): the port cannot run it." if bad else
          "no blocking problem found (still not a guarantee; see docs/LIMITATIONS.md for the engine limits)."))
    return 1 if bad else 0

if __name__ == "__main__": sys.exit(main())
