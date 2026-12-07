#!/usr/bin/env python3
"""Zoom tool cursors in Photoshop's shape (our own drawing).

Photoshop's zoom cursor is a magnifier whose lens is white with the + or -
sign inside it, a short black handle to the lower right, everything ringed
by a 1 px white outline so it reads on any image, and the click point in the
middle of the lens.

Writes, at 32x32:
  libs/flake/pics/zoom_in_cursor.png / zoom_out_cursor.png  (Zoom tool)
  krita/data/cursors/zoom_smooth.xpm   (Ctrl+Space, zoom in)
  krita/data/cursors/zoom_discrete.xpm (Ctrl+Alt+Space, zoom out)
Hotspot = LENS centre below (KoZoomTool.cpp and kis_cursor.cc use it).

Usage: python3 tools/icons/zoom_cursors.py [repo-root]
"""
import math
import os
import sys

from PIL import Image, ImageDraw

SIZE = 32
SS = 16                      # supersampling
LENS = (11, 11)              # lens centre = hotspot (a pixel corner)
R_OUT, RING = 8.0, 2.0       # lens radius (outer edge of black ring), ring width
HANDLE_FROM, HANDLE_TO, HANDLE_W = 7.0, 18.5, 3.6   # along the 45 degree axis
SIGN_LEN, SIGN_W = 8.0, 2.0


def _coverage(draw_fn):
    im = Image.new("L", (SIZE * SS, SIZE * SS), 0)
    draw_fn(ImageDraw.Draw(im), lambda v: v * SS)
    return im.resize((SIZE, SIZE), Image.BOX)


def _handle(d, s, grow):
    cx, cy = LENS
    ux = uy = 1 / math.sqrt(2)
    a, b = HANDLE_FROM - grow, HANDLE_TO + grow
    w = HANDLE_W / 2 + grow
    pts = [(cx + ux * t - uy * n * sgn, cy + uy * t + ux * n * sgn)
           for t, n, sgn in ((a, w, 1), (b, w, 1), (b, w, -1), (a, w, -1))]
    d.polygon([(s(x), s(y)) for x, y in pts], fill=255)
    ex, ey = cx + ux * b, cy + uy * b
    d.ellipse([s(ex - w), s(ey - w), s(ex + w), s(ey + w)], fill=255)


def _disc(d, s, r):
    cx, cy = LENS
    d.ellipse([s(cx - r), s(cy - r), s(cx + r), s(cy + r)], fill=255)


def cursor(sign):
    cx, cy = LENS

    def black(d, s):
        _disc(d, s, R_OUT)
        _handle(d, s, 0)

    def lens_white(d, s):
        _disc(d, s, R_OUT - RING)

    def sign_black(d, s):
        h = SIGN_LEN / 2
        t = SIGN_W / 2
        d.rectangle([s(cx - h), s(cy - t), s(cx + h), s(cy + t)], fill=255)
        if sign == "+":
            d.rectangle([s(cx - t), s(cy - h), s(cx + t), s(cy + h)], fill=255)

    def outline(d, s):
        _disc(d, s, R_OUT + 1.2)
        _handle(d, s, 1.2)

    blk, wht, sgn, out = (_coverage(f) for f in (black, lens_white, sign_black, outline))
    img = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    px = img.load()
    for y in range(SIZE):
        for x in range(SIZE):
            if sgn.getpixel((x, y)) > 110 or (blk.getpixel((x, y)) > 110 and wht.getpixel((x, y)) < 140):
                px[x, y] = (0, 0, 0, 255)
            elif out.getpixel((x, y)) > 90:
                px[x, y] = (255, 255, 255, 255)
    return img


def to_xpm(img, name):
    rows = []
    for y in range(SIZE):
        row = ""
        for x in range(SIZE):
            r, g, b, a = img.getpixel((x, y))
            row += " " if a == 0 else ("+" if r == 0 else ".")
        rows.append(f'"{row}"')
    return (f"/* XPM */\n/* ImageStudio zoom cursor, see tools/icons/zoom_cursors.py */\n"
            f"static char * {name}_xpm[] = {{\n\"{SIZE} {SIZE} 3 1\",\n"
            "\" \tc None\",\n\".\tc #FFFFFF\",\n\"+\tc #000000\",\n"
            + ",\n".join(rows) + "};\n")


def main(root):
    zin, zout = cursor("+"), cursor("-")
    zin.save(os.path.join(root, "libs/flake/pics/zoom_in_cursor.png"))
    zout.save(os.path.join(root, "libs/flake/pics/zoom_out_cursor.png"))
    for img, name in ((zin, "zoom_smooth"), (zout, "zoom_discrete")):
        with open(os.path.join(root, "krita/data/cursors", name + ".xpm"), "w") as f:
            f.write(to_xpm(img, name))


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else ".")
