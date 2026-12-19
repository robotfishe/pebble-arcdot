#!/usr/bin/env python3
"""weather_author.py - author matrix-dot weather icons on the canonical grid.

Canonical area: 64x64 px. Dot = 4 px, pitch = 5 px (1 px gap). Cells are
(col, row) slots; icon content = union of 4px squares at (col*5, row*5).
Emits rect-grid SVGs ready for svg2pdc_zenith.py.

Round 2 (post contact-sheet review): crescents are 2-cell-thick arcs,
secondary elements densified, every icon balanced within the canvas.
"""
import sys

DOT, PITCH, GRID = 4, 5, 13  # 12*5+4 = 64 px canvas

CLOUD = {1: [4, 5, 6, 7, 8],
         2: [2, 3, 4, 5, 6, 7, 8, 9, 10],
         3: [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11],
         4: [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11],
         5: [2, 3, 4, 5, 6, 7, 8, 9, 10]}


def cells(rows):
    out = set()
    for r, cols in rows.items():
        for c in cols:
            out.add((c, r))
    return out


# Mini sun in Julian's Vectorcraft motif: 3x3 core, 8 single-cell rays
SUN = cells({0: [0, 2, 4], 1: [1, 2, 3], 2: [0, 1, 2, 3, 4], 3: [1, 2, 3],
             4: [0, 2, 4]})

def flake(cx, cy):
    return cells({cy: [cx - 1, cx, cx + 1], cy - 1: [cx], cy + 1: [cx]})

CRESCENT = cells({0: [5, 6, 7], 1: [4, 5], 2: [3, 4], 3: [3, 4], 4: [3, 4],
                  5: [4, 5], 6: [5, 6, 7]})

ICONS = {
    "cloud": cells(CLOUD),

    "part_cloud": SUN | cells(
        {4: [6, 7, 8], 5: [4, 5, 6, 7, 8, 9, 10], 6: [3, 4, 5, 6, 7, 8, 9, 10, 11],
         7: [3, 4, 5, 6, 7, 8, 9, 10, 11], 8: [4, 5, 6, 7, 8, 9, 10]}),

    "rain": cells({0: CLOUD[1], 1: CLOUD[2], 2: CLOUD[3], 3: CLOUD[4], 4: CLOUD[5]}
                   | {6: [3, 6, 9], 7: [3, 6, 9], 8: [3, 6, 9], 9: [4, 7, 10]}),

    "snow": cells({0: CLOUD[1], 1: CLOUD[2], 2: CLOUD[3], 3: CLOUD[4], 4: CLOUD[5]})
            | flake(3, 7) | flake(7, 7) | flake(11, 7),

    "thunder": cells({0: CLOUD[1], 1: CLOUD[2], 2: CLOUD[3], 3: CLOUD[4], 4: CLOUD[5]}
                      | {6: [8], 7: [6, 7, 8], 8: [7, 8, 9], 9: [5, 6, 7], 10: [6, 7]}),

    "fog": cells({0: CLOUD[1], 1: CLOUD[2], 2: CLOUD[3], 3: CLOUD[4], 4: CLOUD[5]}
                  | {6: [1, 2, 3, 5, 6, 7, 9, 10, 11],
                     7: [2, 3, 4, 6, 7, 8, 10, 11, 12],
                     8: [1, 2, 3, 5, 6, 7, 9, 10, 11],
                     9: [2, 3, 4, 6, 7, 8, 10, 11, 12]}),

    "wind": cells({2: [3, 4, 5, 6, 7, 8, 9], 4: [2, 3, 4, 5, 6, 7],
                   6: [5, 6, 7, 8, 9, 10, 11]}),

    "clear_night": CRESCENT,

    "part_cloud_night": CRESCENT | cells(
        {5: [8, 9, 10], 6: [6, 7, 8, 9, 10, 11], 7: [5, 6, 7, 8, 9, 10, 11, 12],
         8: [5, 6, 7, 8, 9, 10, 11, 12], 9: [6, 7, 8, 9, 10, 11]}),
}


def main():
    outdir = sys.argv[1].rstrip("/")
    for name, cs in ICONS.items():
        maxc = max(c for c, r in cs)
        maxr = max(r for c, r in cs)
        minc = min(c for c, r in cs)
        minr = min(r for c, r in cs)
        assert maxc < GRID and maxr < GRID, "%s out of grid" % name
        lines = ['<?xml version="1.0" encoding="UTF-8"?>',
                 '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">',
                 '  <style>.d{fill:#ffffff}</style>']
        for c, r in sorted(cs, key=lambda t: (t[1], t[0])):
            lines.append('  <rect class="d" x="%d" y="%d" width="%d" height="%d"/>'
                         % (c * PITCH, r * PITCH, DOT, DOT))
        lines.append("</svg>")
        path = "%s/%s.svg" % (outdir, name)
        open(path, "w").write("\n".join(lines) + "\n")
        print("%-20s %2d cells  span c%d-%d r%d-%d" % (name, len(cs), minc, maxc, minr, maxr))


if __name__ == "__main__":
    main()
