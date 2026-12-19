#!/usr/bin/env python3
"""pdc_render.py - independent decoder + rasteriser for PDC v1 image files.

Written straight from the documented format tables (pdc-format guide), NOT
sharing code with the converter: if a file encodes with one and decodes
cleanly with the other, the wire format is consistent.

Rendering model (firmware-like): precise paths are 13.3 fixed-point chains
(all points absolute), closed fills; circles are centre + radius.
Rendered at --ss supersampling with polygon fill.

Usage: python3 pdc_render.py file.pdc out.png [--ss 4] [--scale 1]
"""
import struct
import sys
from PIL import Image, ImageDraw


def decode(blob):
    assert blob[:4] == b"PDCI", "magic"
    (size,) = struct.unpack_from("<I", blob, 4)
    assert size == len(blob) - 8, "size field"
    ver, _res, w, h = struct.unpack_from("<BBhh", blob, 8)
    assert ver == 1, "version"
    off = 14
    (ncmds,) = struct.unpack_from("<H", blob, off)
    off += 2
    cmds = []
    for _ in range(ncmds):
        typ, flags, stroke, width, fill = struct.unpack_from("<BBBBB", blob, off)
        openr, npts = struct.unpack_from("<HH", blob, off + 5)
        off += 9
        pts = []
        if typ == 2:  # circle
            x, y = struct.unpack_from("<hh", blob, off)
            off += 4
            pts = [(x, y, openr)]  # openr = radius
        else:
            for _ in range(npts):
                x, y = struct.unpack_from("<hh", blob, off)
                off += 4
                pts.append((x / 8.0, y / 8.0))
        cmds.append(dict(typ=typ, flags=flags, stroke=stroke, width=width,
                         fill=fill, open=openr & 1, pts=pts))
    assert off == len(blob), "trailing bytes: off=%d len=%d" % (off, len(blob))
    return (w, h), cmds


def render(w, h, cmds, ss=4, out=None):
    img = Image.new("RGB", (int(w * ss), int(h * ss)), (0, 0, 0))
    dr = ImageDraw.Draw(img)
    for c in cmds:
        if c["flags"] & 1:
            continue
        col = (255, 255, 255) if c["fill"] == 0xFF else (85, 85, 85)
        if c["typ"] == 2:
            x, y, r = c["pts"][0]
            x, y, r = x * ss, y * ss, r * ss
            dr.ellipse([x - r, y - r, x + r, y + r], fill=col)
        else:
            # Inset by half a sub-pixel: PIL polygon fill is endpoint-
            # inclusive, so exact-integer squares would rasterise one pixel
            # too wide and merge neighbouring dots.
            poly = [(p[0] * ss - 0.5, p[1] * ss - 0.5) for p in c["pts"]]
            dr.polygon(poly, fill=col)
    if ss == 1:
        return img
    # Honest 1x: supersampled render box-reduced with a strict threshold -
    # a pixel is lit only if its whole 1/ss area is covered.
    small = img.resize((int(w), int(h)), Image.Resampling.BOX)
    px = small.load()
    out1 = Image.new("RGB", (int(w), int(h)), (0, 0, 0))
    o = out1.load()
    for y in range(int(h)):
        for x in range(int(w)):
            if px[x, y][0] > 230:
                o[x, y] = (255, 255, 255)
    return out1


def main():
    args = sys.argv[1:]
    src, dst = args[0], args[1]
    ss = 4
    for a in args:
        if a.startswith("--ss="):
            ss = int(a.split("=")[1])
    blob = open(src, "rb").read()
    (w, h), cmds = decode(blob)
    print("decoded: viewBox %dx%d, %d commands, %d bytes" % (w, h, len(cmds), len(blob)))
    img = render(w, h, cmds, ss)
    img = img.resize((w, h), Image.Resampling.LANCZOS)
    img.save(dst)
    big = Image.new("RGB", (w * 8, h * 8), (0, 0, 0))
    dr = ImageDraw.Draw(big)
    for y in range(h):
        for x in range(w):
            px = img.getpixel((x, y))
            if px != (0, 0, 0):
                dr.rectangle([x * 8, y * 8, x * 8 + 7, y * 8 + 7], fill=px)
    big.save(dst.replace(".png", "_8x.png"))
    print("rendered ->", dst)


if __name__ == "__main__":
    main()
