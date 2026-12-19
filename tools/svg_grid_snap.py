#!/usr/bin/env python3
"""svg_grid_snap.py - resnap a matrix-dot SVG onto an integer dot grid.

Reads rect-only SVGs (dots at a float pitch), quantises every rect to a
(col, row) grid slot and re-emits at target dot size with a fixed gap, so
the raster is exact: dot_px + gap_px == pitch_px.

Usage: python3 svg_grid_snap.py in.svg out.svg --dot=4 --gap=1
"""
import sys
import xml.etree.ElementTree as ET

NS = "{http://www.w3.org/2000/svg}"


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    dot, gap = 4, 1
    for a in sys.argv[1:]:
        if a.startswith("--dot="):
            dot = int(a.split("=")[1])
        if a.startswith("--gap="):
            gap = int(a.split("=")[1])
    pitch = dot + gap
    tree = ET.parse(args[0])
    root = tree.getroot()
    vb = [float(v) for v in root.attrib["viewBox"].split()]

    rects = []
    for el in root.iter(NS + "rect"):
        w = float(el.get("width", 0))
        fill = (el.get("fill") or "").lower()
        if w >= 32 or fill in ("#000000", "#000"):
            continue  # canvas background rects from vector editors
        rects.append((float(el.get("x")), float(el.get("y"))))

    minx = min(x for x, y in rects)
    miny = min(y for x, y in rects)
    # derive source pitch from adjacent-slot spacings
    xs = sorted(set(round(x - minx, 3) for x, y in rects))
    diffs = sorted(set(round(b - a, 3) for a, b in zip(xs, xs[1:])))
    src_pitch = min(d for d in diffs if d > 0.1)

    # preserve the author's grid offset within the canvas (e.g. a +3
    # centreing shift), so the icon keeps its placement
    offx = minx % src_pitch
    offy = miny % src_pitch

    cells = set()
    for x, y in rects:
        col = int(round((x - minx) / src_pitch))
        row = int(round((y - miny) / src_pitch))
        cells.add((col, row))

    maxc = max(c for c, r in cells)
    maxr = max(r for c, r in cells)
    w = maxc * pitch + dot + int(round(offx))
    h = maxr * pitch + dot + int(round(offy))

    lines = [
        '<?xml version="1.0" encoding="UTF-8"?>',
        '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d">' % (w, h),
        '  <style>.d{fill:#ffffff}</style>',
    ]
    for col, row in sorted(cells, key=lambda t: (t[1], t[0])):
        lines.append('  <rect class="d" x="%d" y="%d" width="%d" height="%d"/>'
                     % (col * pitch + int(round(offx)), row * pitch + int(round(offy)), dot, dot))
    lines.append("</svg>")
    open(args[1], "w").write("\n".join(lines) + "\n")
    print("snapped %d rects -> %d cells, grid %dx%d, icon %dx%d (src pitch %.3f)"
          % (len(rects), len(cells), maxc + 1, maxr + 1, w, h, src_pitch))


if __name__ == "__main__":
    main()
