#!/usr/bin/env python3
# Generates a design-reference SVG of all 64 GColor8 colours (Pebble Round 2 /
# gabbro): channels from {0x00, 0x55, 0xAA, 0xFF}. Layout: four 4x4 blocks
# (one per blue level); within a block, columns = red, rows = green.
LEVELS = [0x00, 0x55, 0xAA, 0xFF]
HEX = '0123456789ABCDEF'
S = 44            # swatch size
GUT = 10          # hex label space under each swatch
CELL = S + GUT
GAP = 28          # gap between blue blocks
MARGIN = 16
TITLE_H = 46

def hx(v):
    return HEX[v >> 4] + HEX[v & 15]

blocks = []
y0 = MARGIN + TITLE_H
for bi, b in enumerate(LEVELS):
    x0 = MARGIN + bi * (4 * CELL + GAP)
    for gi, g in enumerate(LEVELS):
        for ri, r in enumerate(LEVELS):
            x = x0 + ri * CELL
            y = y0 + gi * CELL
            colour = '#%s%s%s' % (hx(r), hx(g), hx(b))
            blocks.append(
                '<rect x="%d" y="%d" width="%d" height="%d" fill="%s" '
                'stroke="#333333" stroke-width="1"/>' % (x, y, S, S, colour))
            blocks.append(
                '<text x="%d" y="%d" font-family="monospace" font-size="10" '
                'fill="#333333">%s</text>' % (x, y + S + 8, colour[1:]))
        # green-row label at left of each row (inside first column gap)
    blocks.append(
        '<text x="%d" y="%d" font-family="sans-serif" font-size="12" '
        'fill="#000000">B = %s</text>' % (x0, y0 - 6, hx(b)))

W = MARGIN * 2 + 4 * 4 * CELL + 3 * GAP
H = y0 + 4 * CELL + 40
svg = ['<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" '
       'viewBox="0 0 %d %d">' % (W, H, W, H),
       '<rect x="0" y="0" width="%d" height="%d" fill="#FFFFFF"/>' % (W, H),
       '<text x="%d" y="%d" font-family="sans-serif" font-size="16" '
       'font-weight="bold" fill="#000000">GColor8 - all 64 colours '
       '(Pebble Round 2 / gabbro)</text>' % (MARGIN, MARGIN + 18),
       '<text x="%d" y="%d" font-family="sans-serif" font-size="11" '
       'fill="#555555">Every colour is a mix of channel levels 00 / 55 / AA / FF. '
       'Columns = red, rows = green, blocks = blue. These render exactly; '
       'any other hex floors to the nearest of these 64 (v &gt;&gt; 6).</text>'
       % (MARGIN, MARGIN + 34)]
svg += blocks
svg.append('<text x="%d" y="%d" font-family="sans-serif" font-size="11" '
           'fill="#555555">Named four: #000000 black, #555555 dark grey '
           '(the palest grey - ~15%% mockup greys do not exist), #AAAAAA light '
           'grey, #FFFFFF white. GColorClear (alpha 0) is transparency, not a '
           'colour.</text>' % (MARGIN, y0 + 4 * CELL + 20))
svg.append('</svg>')
open('/opt/data/projects/pebble-arcdot/design/gcolor8Palette.svg', 'w').write('\n'.join(svg))
print('wrote design/gcolor8Palette.svg', W, 'x', H)
