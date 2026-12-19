#!/usr/bin/env python3
"""svg2pdc_zenith.py - SVG -> Pebble Draw Command (PDC v1) image converter.

Implements the documented PDC format (guides/app-resources/pdc-format):
little-endian, "PDCI" magic + size + version 1 image + command list.
Supports the subset of SVG that matters for icon authoring: rect, circle,
polygon, line, and paths with straight (M/L) segments. Groups with plain
translate transforms are flattened.

Commands are emitted as PRECISE PATHS (type 3, 13.3 fixed point) so the
watch renders them with 1/8-pixel precision; circle commands use integer
coordinates. Path points are ABSOLUTE (per the published PDC spec: "X axis
coordinate", 13.3 fixed point for precise paths). An earlier delta-chain
convention drawn from legacy converter folklore renders as a sheared wedge on
firmware - confirmed 2026-12-16 on gabbro.

Colors are GColor8 bytes (0x00 = clear, 0xFF = white). Fills only; strokes
default to width 0.

Usage: python3 svg2pdc_zenith.py input.svg output.pdc [--scale S]
"""
import struct
import sys
import xml.etree.ElementTree as ET

NS = "{http://www.w3.org/2000/svg}"

CMD_INVALID, CMD_PATH, CMD_CIRCLE, CMD_PRECISE_PATH = 0, 1, 2, 3


def q8(v):
    return int(round(v * 8))


def parse_translate(attrs):
    t = attrs.get("transform", "")
    if t.startswith("translate("):
        parts = t[len("translate(") : t.index(")")].split(",")
        return (float(parts[0]), float(parts[1]) if len(parts) > 1 else 0.0)
    return (0.0, 0.0)


def style_fill(el, inherit):
    """Resolve fill to GColor8 byte; skip markers for black backgrounds.

    8-bit hex -> GColor8 packing 0b11rrggbb (v >> 6 per channel), matching
    firmware quantisation. Pure black shapes are canvas fills from vector
    editors: return 0x00 so the encoder skips them.
    """
    s = (el.get("style", "") + " " + " ".join(
        v for k, v in el.items() if k.endswith("style")) + " " +
        (el.get("fill", "") or "")).lower()
    if "fill:" in s:
        val = s.split("fill:")[1].split(";")[0].strip()
    elif s.strip() in ("#000000", "#fff", "#ffffff") or s.strip().startswith("#"):
        val = s.strip().split()[0]
    else:
        return inherit
    val = val.strip("#")
    if len(val) == 3:
        val = "".join(c * 2 for c in val)
    if len(val) != 6:
        return inherit
    r, g, b = (int(val[0:2], 16), int(val[2:4], 16), int(val[4:6], 16))
    if r < 8 and g < 8 and b < 8:
        return 0x00  # black canvas: skip
    code = 0xC0 | (r >> 6) << 4 | (g >> 6) << 2 | (b >> 6)
    return code


def collect_shapes(root, classes):
    """Flatten tree, honour translate, yield (kind, params, fill)."""
    out = []

    def visit(node, dx, dy):
        tdx, tdy = parse_translate(node.attrib)
        dx += tdx
        dy += tdy
        tag = node.tag.replace(NS, "")
        fill = style_fill(node, 0xFF)
        if tag in ("g", "svg", "layer"):
            for child in node:
                visit(child, dx, dy)
        elif tag == "rect":
            a = node.attrib
            out.append(("rect", (float(a["x"]) + dx, float(a["y"]) + dy,
                                 float(a["width"]), float(a["height"])), fill))
        elif tag == "circle":
            a = node.attrib
            out.append(("circle", (float(a["cx"]) + dx, float(a["cy"]) + dy,
                                   float(a["r"])), fill))
        elif tag == "line":
            a = node.attrib
            x1, y1 = float(a["x1"]) + dx, float(a["y1"]) + dy
            x2, y2 = float(a["x2"]) + dx, float(a["y2"]) + dy
            w = float(a.get("stroke-width", 1))
            out.append(("polygon", [(x1, y1 - w / 2), (x2, y1 - w / 2),
                                    (x2, y2 + w / 2), (x1, y2 + w / 2)], fill))
        elif tag == "polygon" or tag == "polyline":
            pts = [tuple(map(float, p.split(","))) for p in
                   node.attrib["points"].split()]
            out.append(("polygon", [(x + dx, y + dy) for x, y in pts], fill))
        elif tag == "path":
            d = node.attrib["d"]
            pts = []
            x = y = 0.0
            import re
            tokens = re.findall(r"[MmLlHhVvZz]|[-\d.]+", d)
            i = 0
            cmd = None
            while i < len(tokens):
                tk = tokens[i]
                if not tk[0].isdigit() and tk[0] not in "-.":
                    cmd = tk
                    i += 1
                    continue
                if cmd == "M" or cmd == "L":
                    x = float(tokens[i]) + dx
                    y = float(tokens[i + 1]) + dy
                    i += 2
                    pts.append((x, y))
                    if cmd == "M":
                        cmd = "L"
                elif cmd in ("m", "l"):
                    x += float(tokens[i])
                    y += float(tokens[i + 1])
                    i += 2
                    pts.append((x, y))
                    if cmd == "m":
                        cmd = "l"
                elif cmd == "H":
                    x = float(tokens[i]) + dx
                    i += 1
                    pts.append((x, y))
                elif cmd == "h":
                    x += float(tokens[i])
                    i += 1
                    pts.append((x, y))
                elif cmd == "V":
                    y = float(tokens[i]) + dy
                    i += 1
                    pts.append((x, y))
                elif cmd == "v":
                    y += float(tokens[i])
                    i += 1
                    pts.append((x, y))
                elif cmd in ("Z", "z"):
                    i += 1
                else:
                    raise ValueError("unsupported path command %r" % cmd)
            if len(pts) >= 3:
                out.append(("polygon", pts, fill))
        return out

    visit(root, 0.0, 0.0)
    return out


def encode(shapes, vb_w, vb_h, scale):
    cmds = []
    for kind, params, fill in shapes:
        if fill == 0x00:
            continue  # black canvas rects from vector editors
        if kind == "rect":
            x, y, w, h = params
            # Firmware scanline fill is INCLUSIVE on both axes: a w x h
            # rect fills columns x..x+w-2 and rows y..y+h. Measured on
            # gabbro (m6c/m6d run-length census). To land exactly 4x4
            # pixels with 1px gaps, widen by 1 and shorten by 1.
            pts = [(x, y), (x + w + 1, y), (x + w + 1, y + h - 1), (x, y + h - 1)]
            cmds.append((CMD_PRECISE_PATH, 0, 0x00, 0, fill, 0, pts, scale))
        elif kind == "polygon":
            cmds.append((CMD_PRECISE_PATH, 0, 0x00, 0, fill, 0, params, scale))
        elif kind == "circle":
            cx, cy, r = params
            cmds.append((CMD_CIRCLE, 0, 0x00, 0, fill, int(round(r * scale)),
                         [(cx * scale, cy * scale)], None))
    data = b""
    for typ, flags, stroke, width, fillc, openr, pts, sc in cmds:
        n = len(pts)
        header = struct.pack("<BBBBB", typ, flags, stroke, width, fillc)
        header += struct.pack("<HH", openr, n)
        if typ == CMD_CIRCLE:
            px, py = pts[0]
            data += header + struct.pack("<hh", int(round(px)), int(round(py)))
        else:
            scaled = [(p[0] * sc, p[1] * sc) for p in pts]
            body = b""
            for x, y in scaled:
                body += struct.pack("<hh", q8(x), q8(y))
            data += header + body
    ncmds = len(cmds)
    body = struct.pack("<BBhh", 1, 0, int(round(vb_w * scale)),
                       int(round(vb_h * scale)))
    body += struct.pack("<H", ncmds) + data
    return b"PDCI" + struct.pack("<I", len(body)) + body


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    scale = 1.0
    for a in sys.argv[1:]:
        if a.startswith("--scale"):
            scale = float(a.split("=")[1])
    src, dst = args[0], args[1]
    tree = ET.parse(src)
    root = tree.getroot()
    vb = [float(v) for v in root.attrib["viewBox"].split()]
    shapes = collect_shapes(root, {})
    blob = encode(shapes, vb[2], vb[3], scale)
    open(dst, "wb").write(blob)
    print("wrote %s: %d bytes, %d commands" % (dst, len(blob), len(shapes)))


if __name__ == "__main__":
    main()
