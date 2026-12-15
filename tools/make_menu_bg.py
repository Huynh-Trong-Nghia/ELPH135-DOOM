#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""make_menu_bg.py - turn any picture into the background of the DOOM front-end menu (A/DOOMBG.BIN).

usage: make_menu_bg.py INPUT_IMAGE [OUTPUT=DOOMBG.BIN] [--dim 0.65] [--width 720 --height 240]

Copy the result to the ROOT of the SD card as DOOMBG.BIN. Without it the menu draws a generated brick wall.
The file is a raw copy of the camera's viewport (UYVYYY: 4 pixels per 6 bytes, signed chroma), so the camera just reads it into the screen:
  16-byte header  'DBG1', width (u16), height (u16), stride in bytes (u16), 6 reserved bytes   then   height * stride bytes
The default size (720 x 240, stride 1080) is the ELPH 135 / IXUS 145 viewport; the menu ignores a file that does not match.
The picture is cropped to the 4:3 shape of the screen, stretched to the viewport and darkened a little so that the menu text stays readable.

Use a picture you have the right to use: do NOT publish pictures you do not own (e.g. game box art) in a repository or release.
"""
import sys, struct
from PIL import Image

def main():
    a = sys.argv[1:]
    if not a or a[0] in ("-h", "--help"): sys.exit(__doc__)
    src = a[0]; out = "DOOMBG.BIN"; dim = 0.65; W = 720; H = 240
    i = 1
    while i < len(a):
        if a[i] == "--dim": dim = float(a[i + 1]); i += 2
        elif a[i] == "--width": W = int(a[i + 1]); i += 2
        elif a[i] == "--height": H = int(a[i + 1]); i += 2
        else: out = a[i]; i += 1
    im = Image.open(src).convert("RGB")
    w, h = im.size                                              # crop to 4:3 (the shape of the screen), centred
    if w * 3 > h * 4: nw = h * 4 // 3; im = im.crop(((w - nw) // 2, 0, (w - nw) // 2 + nw, h))
    else: nh = w * 3 // 4; im = im.crop((0, (h - nh) // 2, w, (h - nh) // 2 + nh))
    im = im.resize((W, H), Image.LANCZOS)
    px = im.load(); stride = W * 6 // 4
    buf = bytearray()
    for y in range(H):
        for x in range(0, W, 4):
            ys = []; us = 0; vs = 0
            for k in range(4):                                  # same RGB -> YUV as the game palette in gui_doom.c
                r, g, b = [int(c * dim) for c in px[x + k, y]]
                yy = (77 * r + 150 * g + 29 * b) >> 8
                ys.append(max(0, min(255, yy)))
                us += ((b - yy) * 144) >> 8; vs += ((r - yy) * 183) >> 8
            u = max(-128, min(127, us // 4)); v = max(-128, min(127, vs // 4))
            buf += bytes([u & 255, ys[0], v & 255, ys[1], ys[2], ys[3]])
    with open(out, "wb") as f:
        f.write(b"DBG1" + struct.pack("<HHH", W, H, stride) + b"\0" * 6)
        f.write(buf)
    print("wrote %s: %dx%d, %d bytes" % (out, W, H, 16 + len(buf)))

if __name__ == "__main__":
    main()
