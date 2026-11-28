#!/usr/bin/env python3
"""ImageStudio icon set.

Original, flat, monochrome icons drawn on a 32x32 grid. Every icon is written
once using the placeholder colour token "C"; the build step emits two files per
icon, the way Krita's icon loader expects them:

  dark_<name>.svg   dark glyphs, used on light themes
  light_<name>.svg  light glyphs, used on dark themes

Only SVG Tiny 1.2 features are used (no masks, clip paths or filters), because
Qt's SVG renderer does not support the rest.

Usage:  python3 iconset.py <out_dir>
"""
import math
import os
import sys

DARK = "#373737"   # same tones Krita's own icons use
LIGHT = "#d2d2d2"

# --------------------------------------------------------------------------
# helpers


def circle_path(cx, cy, r):
    """A circle as path data, so it can be combined with evenodd holes."""
    return (f"M{cx - r:g} {cy:g}a{r:g} {r:g} 0 1 0 {2 * r:g} 0"
            f"a{r:g} {r:g} 0 1 0 {-2 * r:g} 0Z")


def rot(deg, inner, cx=16, cy=16):
    return f'<g transform="rotate({deg:g} {cx:g} {cy:g})">{inner}</g>'


def dashed_rect(x0, y0, x1, y1, corner=4, w=2):
    """Marching-ants rectangle: L-shaped corners plus one dash per side."""
    def side_dashes(a, b):
        mid = (a + b) / 2
        length = (b - a) - 2 * corner - 6
        return mid - length / 2, mid + length / 2

    d = (f"M{x0} {y0 + corner}V{y0}H{x0 + corner}"
         f"M{x1 - corner} {y0}H{x1}V{y0 + corner}"
         f"M{x1} {y1 - corner}V{y1}H{x1 - corner}"
         f"M{x0 + corner} {y1}H{x0}V{y1 - corner}")
    a, b = side_dashes(x0, x1)
    d += f"M{a:g} {y0}H{b:g}M{a:g} {y1}H{b:g}"
    a, b = side_dashes(y0, y1)
    d += f"M{x0} {a:g}V{b:g}M{x1} {a:g}V{b:g}"
    return (f'<path d="{d}" fill="none" stroke="C" stroke-width="{w}" '
            f'stroke-linejoin="miter"/>')


def dashed_circle(cx, cy, r, n=12, w=2, gap_ratio=0.38, start=0):
    """Dashed circle built from explicit arcs (no stroke-dasharray)."""
    step = 2 * math.pi / n
    d = ""
    for i in range(n):
        a0 = start + i * step
        a1 = a0 + step * (1 - gap_ratio)
        x0, y0 = cx + r * math.cos(a0), cy + r * math.sin(a0)
        x1, y1 = cx + r * math.cos(a1), cy + r * math.sin(a1)
        d += f"M{x0:.2f} {y0:.2f}A{r:g} {r:g} 0 0 1 {x1:.2f} {y1:.2f}"
    return f'<path d="{d}" fill="none" stroke="C" stroke-width="{w}"/>'


def sparkle(cx, cy, r, waist=0.22):
    k = r * waist
    return (f'<path fill="C" d="M{cx} {cy - r}L{cx + k:g} {cy - k:g}L{cx + r} {cy}'
            f'L{cx + k:g} {cy + k:g}L{cx} {cy + r}L{cx - k:g} {cy + k:g}'
            f'L{cx - r} {cy}L{cx - k:g} {cy - k:g}Z"/>')


S = 'fill="none" stroke="C" stroke-width="2" stroke-linejoin="round" stroke-linecap="round"'

# Shared parts -------------------------------------------------------------

ARROW_D = "M8 3V26l5.6-5.4 3.6 8.4 3.6-1.6-3.6-8.2H25Z"

LASSO_LOOP = ("M11.5 19.6C6.4 18.6 3 15.6 3 12 3 7.6 8.8 4 16 4s13 3.6 13 8-5.8 8-13 8"
              "c-1.6 0-3.1-.15-4.5-.4")


def brush_upright():
    # artist's round brush, drawn pointing down (long axis -4..36), rotated by callers
    return ('<path fill="C" d="M15.3-4h1.4l1.6 15.5-.4 6.5h-3.8l-.4-6.5Z"/>'
            '<path fill="C" d="M14.1 19h3.8l-.3 5h-3.2Z"/>'
            '<path fill="C" d="M13.9 25h4.2c1.3 2.5 1.3 5.5 0 7.5L16 36l-2.1-3.5c-1.3-2-1.3-5 0-7.5Z"/>')


def nib_upright():
    nib = ("M16 31 9.5 19.5C9.5 16 11 13 12 11h8c1 2 2.5 5 2.5 8.5Z"
           + circle_path(16, 19, 2)
           + "M15.4 21.8h1.2V29l-.6 1-.6-1Z")
    return (f'<path fill="C" fill-rule="evenodd" d="{nib}"/>'
            '<rect x="11.5" y="5" width="9" height="4.5" rx="1" fill="C"/>')


# --------------------------------------------------------------------------
# icon definitions: name -> (label, svg body)
#
# names are the Krita icon names they replace (without dark_/light_), or a new
# name for tools ImageStudio will add.

ICONS = {}


def icon(name, label):
    def deco(fn):
        ICONS[name] = (label, fn())
        return fn
    return deco


# ---- Move / selection -----------------------------------------------------

@icon("krita_tool_move", "Move")
def _():
    arrow = '<path fill="C" d="M4 2v17.5l4.2-4 2.7 6.2 2.7-1.2-2.7-6.1H17Z"/>'
    cross = '<path d="M23 17.5v11M17.5 23h11" fill="none" stroke="C" stroke-width="2"/>'
    heads = ('<path fill="C" d="M23 15l3.2 3.6h-6.4ZM23 31l3.2-3.6h-6.4Z'
             'M15 23l3.6-3.2v6.4ZM31 23l-3.6-3.2v6.4Z"/>')
    return arrow + cross + heads


@icon("tool_rect_selection", "Rectangular Marquee")
def _():
    return dashed_rect(5, 5, 27, 27)


@icon("tool_elliptical_selection", "Elliptical Marquee")
def _():
    return dashed_circle(16, 16, 11.5, n=10, start=-math.pi / 2 + 0.17)


@icon("tool_outline_selection", "Lasso")
def _():
    tail = "M11.5 19.6c-3.2 1.8-3 4.6 0 5.6 2.4.8 1.8 3.4-1 4.6"
    return (f'<path {S} d="{LASSO_LOOP}"/><path {S} d="{tail}"/>'
            '<circle cx="11.5" cy="19.8" r="2" fill="C"/>')


@icon("tool_polygonal_selection", "Polygonal Lasso")
def _():
    loop = "M11.5 19.6 3.5 12.5 8 4.5 19 3l9.5 4.5-1.5 10-8-4.5Z"
    tail = "M11.5 19.6 9 25l4 4.5"
    return (f'<path {S} d="{loop}"/><path {S} d="{tail}"/>'
            '<circle cx="11.5" cy="19.8" r="2" fill="C"/>')


@icon("tool_magnetic_selection", "Magnetic Lasso")
def _():
    loop = "M9.5 17.4C5.5 16.3 3 13.9 3 11 3 7.1 8.4 4 15 4s12 3.1 12 7c0 1.7-1 3.2-2.6 4.4"
    tail = "M9.5 17.4c-2.8 1.6-2.6 4 0 5 2.2.8 1.6 3.2-.8 4.6"
    magnet = ('<path d="M19.5 19v5.5a4.5 4.5 0 0 0 9 0V19" fill="none" stroke="C" stroke-width="3.4"/>'
              '<rect x="17.8" y="17" width="3.4" height="2.4" fill="C" opacity=".45"/>'
              '<rect x="26.8" y="17" width="3.4" height="2.4" fill="C" opacity=".45"/>')
    return (f'<path {S} d="{loop}"/><path {S} d="{tail}"/>'
            '<circle cx="9.5" cy="17.6" r="2" fill="C"/>' + magnet)


@icon("tool_contiguous_selection", "Magic Wand")
def _():
    stick = '<path d="M4 28 17.5 14.5" fill="none" stroke="C" stroke-width="3.2" stroke-linecap="round"/>'
    return (stick + sparkle(23, 9, 7) + '<circle cx="13" cy="5" r="1.4" fill="C"/>'
            '<circle cx="28.5" cy="19" r="1.4" fill="C"/>')


@icon("tool_quick_selection", "Quick Selection  (new)")
def _():
    brush = rot(45, brush_upright(), 16, 16)
    brush = f'<g transform="translate(5 -5) scale(.72)">{brush}</g>'
    return dashed_circle(11, 21, 8.5, n=9, start=0.3) + brush


@icon("tool_similar_selection", "Select Color Range")
def _():
    # three swatches joined by marching ants: "everything this colour"
    return (dashed_rect(3, 3, 29, 29, corner=4)
            + '<circle cx="11" cy="11" r="3.2" fill="C"/>'
            + '<circle cx="21" cy="13" r="3.2" fill="C"/>'
            + '<circle cx="14" cy="21.5" r="3.2" fill="C"/>')


@icon("tool_path_selection", "Bezier Selection")
def _():
    nib = rot(-35, nib_upright())
    nib = f'<g transform="translate(9 -3) scale(.66)">{nib}</g>'
    return dashed_circle(12, 21, 8, n=8, start=0.5) + nib


@icon("tool_crop", "Crop")
def _():
    return ('<path d="M8 1v23h23M1 8h23v23" fill="none" stroke="C" stroke-width="4" '
            'stroke-linejoin="miter"/>')


# ---- Retouch / paint ------------------------------------------------------

@icon("krita_tool_color_sampler", "Eyedropper")
def _():
    body = ('<rect x="12.5" y="0" width="7" height="8.5" rx="3.5" fill="C"/>'
            '<rect x="10" y="9.5" width="12" height="3" rx="1" fill="C"/>'
            '<path d="M14 13.5v11l2 4.5 2-4.5v-11" fill="none" stroke="C" stroke-width="2" stroke-linejoin="round"/>'
            '<path d="M14 19h4v5.5L16 29l-2-4.5Z" fill="C"/>')
    return rot(45, body)


@icon("krita_tool_smart_patch", "Healing Brush")
def _():
    band = ('<rect x="1" y="10" width="30" height="12" rx="6" fill="none" stroke="C" stroke-width="2"/>'
            '<path fill="C" fill-rule="evenodd" d="M10.5 10h11v12h-11Z'
            + circle_path(14, 14, 1.1) + circle_path(18, 14, 1.1)
            + circle_path(14, 18, 1.1) + circle_path(18, 18, 1.1) + '"/>')
    return rot(-45, band)


@icon("krita_tool_freehand", "Brush")
def _():
    return rot(45, brush_upright())


@icon("tool_pencil", "Pencil  (new)")
def _():
    body = ('<rect x="12" y="0.5" width="8" height="3.5" rx="1" fill="C" opacity=".5"/>'
            '<rect x="12" y="5" width="8" height="16" fill="C"/>'
            '<path d="M12 22h8l-4 9Z" fill="C" opacity=".45"/>'
            '<path d="M14.3 27.2h3.4L16 31Z" fill="C"/>')
    return rot(45, body)


@icon("tool_clone_stamp", "Clone Stamp  (new)")
def _():
    return ('<circle cx="16" cy="6" r="4.5" fill="C"/>'
            '<path d="M14 10h4l1.2 6.5h-6.4Z" fill="C"/>'
            '<rect x="5" y="17" width="22" height="5" rx="1.5" fill="C"/>'
            '<rect x="7" y="23" width="18" height="3" fill="C" opacity=".5"/>'
            '<rect x="3" y="28" width="26" height="2" fill="C"/>')


@icon("tool_eraser", "Eraser  (new)")
def _():
    body = ('<path d="M9.5 6a2 2 0 0 1 2-2h9a2 2 0 0 1 2 2v12h-13Z" fill="C"/>'
            '<path d="M10.5 19.5h11v8.5a1 1 0 0 1-1 1h-9a1 1 0 0 1-1-1Z" fill="none" '
            'stroke="C" stroke-width="2" stroke-linejoin="round"/>')
    return rot(45, body, 16, 15) + '<rect x="14" y="29" width="16" height="2" fill="C"/>'


@icon("krita_tool_gradient", "Gradient")
def _():
    return ('<linearGradient id="g" x1="0" y1="0" x2="1" y2="0">'
            '<stop offset="0" stop-color="C" stop-opacity="1"/>'
            '<stop offset="1" stop-color="C" stop-opacity="0"/></linearGradient>'
            '<rect x="3" y="6" width="26" height="20" fill="url(#g)"/>'
            '<rect x="3" y="6" width="26" height="20" fill="none" stroke="C" stroke-width="2"/>')


@icon("krita_tool_color_fill", "Paint Bucket")
def _():
    bucket = ('<path d="M5 13h17l-2 13.5a2 2 0 0 1-2 1.5H9a2 2 0 0 1-2-1.5Z" fill="C"/>'
              '<path d="M7.5 13c0-9 12-9 12 0" fill="none" stroke="C" stroke-width="2"/>'
              '<ellipse cx="13.5" cy="13" rx="8.5" ry="2" fill="C" opacity=".5"/>')
    drip = '<path fill="C" d="M27 15s4 5 4 8a4 4 0 0 1-8 0c0-3 4-8 4-8Z"/>'
    return rot(-35, bucket, 13, 18) + drip


@icon("tool_blur", "Blur  (new)")
def _():
    return ('<path fill="C" d="M16 2s-9.5 11.2-9.5 18a9.5 9.5 0 0 0 19 0C25.5 13.2 16 2 16 2Z"/>')


@icon("tool_sharpen", "Sharpen  (new)")
def _():
    return '<path fill="C" d="M16 2 26.5 29h-21Z"/>'


@icon("tool_smudge", "Smudge  (new)")
def _():
    # pointing hand: extended index finger, three curled fingers, thumb, cuff.
    # Drawn pointing up, then turned so the fingertip points down-left.
    hand = ('<rect x="8.5" y="0" width="5" height="17" rx="2.5" fill="C"/>'
            '<rect x="14.5" y="9.5" width="4.5" height="8" rx="2.25" fill="C"/>'
            '<rect x="20" y="10.5" width="4.5" height="7" rx="2.25" fill="C"/>'
            '<rect x="25.5" y="12" width="4" height="6" rx="2" fill="C"/>'
            '<path fill="C" d="M8.5 15.5h21V20c0 4.4-3.6 7-8 7h-6c-2.4 0-4.3-1-5.6-2.8L3.4 16.6'
            'c-.8-1.2-.4-2.6.8-3.1 1.1-.5 2.3-.1 3 .9L8.5 16Z"/>'
            '<rect x="11.5" y="28" width="15" height="4" rx="1" fill="C" opacity=".55"/>')
    hand = f'<g transform="translate(16 16) rotate(-145) scale(.9) translate(-16.5 -16)">{hand}</g>'
    return hand + ('<path d="M1.5 23.5c1.5 2.5 3 4 6.5 5" fill="none" stroke="C" stroke-width="1.8" '
                   'stroke-linecap="round" opacity=".55"/>')


@icon("tool_dodge", "Dodge  (new)")
def _():
    return ('<circle cx="18" cy="12" r="9" fill="C" opacity=".35"/>'
            '<circle cx="18" cy="12" r="9" fill="none" stroke="C" stroke-width="2"/>'
            '<path d="M18 21v10" fill="none" stroke="C" stroke-width="2.4" stroke-linecap="round"/>')


def arc(cx, cy, r, a0, a1):
    """Arc path from angle a0 to a1 (degrees, SVG y-down), going counter-clockwise."""
    p = lambda a: (cx + r * math.cos(math.radians(a)), cy + r * math.sin(math.radians(a)))
    (x0, y0), (x1, y1) = p(a0), p(a1)
    large = 1 if abs(a1 - a0) > 180 else 0
    return f"M{x0:.2f} {y0:.2f}A{r:g} {r:g} 0 {large} 0 {x1:.2f} {y1:.2f}"


# Outline generated by burn_shape.py (needs shapely); pasted here so the
# build has no dependencies.
BURN_D = "M6.41 19.68L6.94 19.36L7.28 19.26L7.57 19.25L7.86 19.29L9.09 17.67L8.82 17.32L8.54 16.79L8.36 16.20L8.31 15.80L8.33 15.20L8.46 14.60L8.62 14.23L8.94 13.71L9.21 13.41L9.51 13.14L9.85 12.92L10.21 12.74L10.80 12.56L11.20 12.51L11.60 12.51L12.00 12.56L12.59 12.74L13.12 13.02L13.44 13.27L13.86 13.71L14.18 14.23L14.39 14.80L14.49 15.40L14.47 16.00L14.34 16.60L14.08 17.15L13.73 17.64L13.44 17.93L12.95 18.28L12.59 18.46L12.20 18.59L11.60 18.69L11.20 18.69L10.86 18.65L9.02 21.07L9.04 21.47L8.92 22.06L8.90 22.39L8.92 22.73L9.00 23.09L9.16 23.51L9.41 23.91L9.67 24.20L10.05 24.51L10.48 24.72L10.95 24.86L15.15 25.66L15.58 25.70L15.94 25.68L16.40 25.57L21.92 23.73L22.40 23.47L22.94 23.00L23.18 22.85L24.05 22.54L24.41 22.48L24.88 22.55L29.98 24.38L30.14 24.39L30.31 24.33L30.42 24.23L30.49 24.06L30.49 23.93L29.38 17.18L29.39 16.82L29.62 15.75L29.68 15.14L29.68 14.07L29.62 13.49L29.52 12.91L29.38 12.34L29.01 11.34L28.76 10.81L28.16 9.84L27.33 8.80L27.20 8.49L27.09 8.01L26.98 7.68L26.71 7.16L26.44 6.80L26.01 6.41L25.71 6.21L25.37 6.04L24.76 5.85L24.38 5.81L24.02 5.81L23.17 5.93L22.70 5.86L22.29 5.64L21.77 5.13L21.33 4.82L20.92 4.62L20.37 4.46L19.78 4.40L19.19 4.46L18.63 4.64L17.80 5.07L17.33 5.14L11.99 4.34L11.38 4.30L10.91 4.35L10.49 4.46L10.11 4.61L5.39 6.81L4.85 7.14L4.38 7.55L4.01 8.04L1.61 11.83L1.40 12.23L1.21 12.75L1.12 13.21L1.11 13.82L1.56 17.44L1.67 17.86L1.82 18.23L2.04 18.60L2.29 18.94L2.60 19.26L2.92 19.51L3.54 19.85L3.94 19.99L4.36 20.07L4.76 20.10L5.19 20.08L5.62 20.00L6.02 19.87Z"


@icon("tool_burn", "Burn  (new)")
def _():
    # profile of a cupped hand; the curled index finger nearly meets the
    # thumb, leaving a hole (with a small gap) that lets light through.
    return f'<path fill="C" fill-rule="evenodd" d="{BURN_D}"/>'


@icon("tool_sponge", "Sponge  (new)")
def _():
    blob = ("M6 10C4.5 6 9 3 13 5c3-3 10-2 12 2 4 1 5 7 2 10 2 4-1 10-6 9-3 3-10 3-12-1"
            "-5 0-7-6-4-9-2-3-1-5 1-6Z")
    holes = "".join(circle_path(x, y, r) for x, y, r in
                    [(11, 11, 2), (19.5, 9, 1.5), (22, 16.5, 2.2),
                     (14.5, 18, 2.5), (9, 19.5, 1.2), (19, 23, 1.3)])
    return f'<path fill="C" fill-rule="evenodd" d="{blob}{holes}"/>'


# ---- Vector / type --------------------------------------------------------

@icon("krita_draw_path", "Pen")
def _():
    return rot(30, nib_upright())


@icon("krita_tool_freehandvector", "Freeform Pen")
def _():
    nib = f'<g transform="translate(10 -2) scale(.7)">{rot(30, nib_upright())}</g>'
    return nib + '<path d="M2 24c3-6 6-6 7-2s4 6 7 1" fill="none" stroke="C" stroke-width="2" stroke-linecap="round"/>'


@icon("draw-text", "Type")
def _():
    return ('<path fill="C" d="M5 3h22v7.5h-1.8C25 7.8 24 6.6 21.8 6.6H18.6v18.6c0 2 .9 2.6 3.4 2.6'
            'V29.5H10V27.8c2.5 0 3.4-.6 3.4-2.6V6.6H10.2C8 6.6 7 7.8 6.8 10.5H5Z"/>')


@icon("select", "Path Selection")
def _():
    return f'<path fill="C" d="{ARROW_D}"/>'


@icon("shape_handling", "Direct Selection")
def _():
    return f'<path d="{ARROW_D}" fill="none" stroke="C" stroke-width="2" stroke-linejoin="round"/>'


@icon("krita_tool_rectangle", "Rectangle")
def _():
    return '<rect x="3" y="6" width="26" height="20" rx="1" fill="C"/>'


@icon("krita_tool_ellipse", "Ellipse")
def _():
    return '<circle cx="16" cy="16" r="12.5" fill="C"/>'


@icon("krita_tool_polygon", "Polygon")
def _():
    pts = " ".join(f"{16 + 13.5 * math.cos(math.radians(a)):.2f},"
                   f"{16 + 13.5 * math.sin(math.radians(a)):.2f}"
                   for a in range(-90, 270, 60))
    return f'<polygon points="{pts}" fill="C"/>'


@icon("krita_tool_line", "Line")
def _():
    return '<path d="M5 27 27 5" fill="none" stroke="C" stroke-width="3" stroke-linecap="round"/>'


@icon("polyline", "Polyline")
def _():
    return (f'<path {S} d="M4 26 11 9l9 13 8-16"/>'
            '<rect x="2" y="24" width="4" height="4" fill="C"/><rect x="9" y="7" width="4" height="4" fill="C"/>'
            '<rect x="18" y="20" width="4" height="4" fill="C"/><rect x="26" y="4" width="4" height="4" fill="C"/>')


# ---- Navigation / measure -------------------------------------------------

@icon("tool_pan", "Hand")
def _():
    # four slim fingers to the right; the thumb grows out of the palm
    fingers = "".join(f'<rect x="{x}" y="{y}" width="3.8" height="{h}" rx="1.9" fill="C"/>'
                      for x, y, h in [(11.5, 4.5, 15), (16.1, 2, 17), (20.7, 3, 16), (25.3, 6.5, 13)])
    palm = ('<path fill="C" d="M11.5 19 7.6 15.4c-1.1-1-2.7-1-3.6.1-.8 1-.7 2.4.1 3.4l6 6.5'
            'c1.8 2.9 4.4 4.6 7.9 4.6h1.8c5.3 0 9.3-4.1 9.3-9.5V15h-17.6Z"/>')
    return fingers + palm


@icon("tool_zoom", "Zoom")
def _():
    return ('<circle cx="13" cy="13" r="9" fill="none" stroke="C" stroke-width="3"/>'
            '<path d="m20.5 20.5 8 8" fill="none" stroke="C" stroke-width="5" stroke-linecap="round"/>')


@icon("krita_tool_measure", "Ruler")
def _():
    ticks = "".join(f"M{x} 11.5v{4 if i % 2 == 0 else 2.5}" for i, x in enumerate(range(6, 28, 3)))
    ruler = ('<rect x="1.5" y="10.5" width="29" height="11" rx="1" fill="none" stroke="C" stroke-width="2"/>'
             f'<path d="{ticks}" fill="none" stroke="C" stroke-width="1.6"/>')
    return rot(-45, ruler)


@icon("krita_tool_transform", "Free Transform")
def _():
    handles = "".join(f'<rect x="{x - 2.5}" y="{y - 2.5}" width="5" height="5" fill="C"/>'
                      for x in (5, 16, 27) for y in (5, 16, 27) if not (x == 16 and y == 16))
    return ('<rect x="5" y="5" width="22" height="22" fill="none" stroke="C" stroke-width="1.4" opacity=".7"/>'
            + handles)


# ---- Krita extras kept ----------------------------------------------------

@icon("krita_tool_assistant", "Assistant (perspective guides)")
def _():
    return ('<path fill="C" fill-rule="evenodd" d="M3 29V3l26 26Zm4-4V12.6L19.4 25Z"/>'
            '<path d="M3 11a18 18 0 0 1 18 18" fill="none" stroke="C" stroke-width="1.6" opacity=".55"/>')


@icon("tool_perspectivegrid", "Perspective Grid")
def _():
    return ('<path d="M1 5h30" fill="none" stroke="C" stroke-width="1.6" opacity=".55"/>'
            '<circle cx="16" cy="5" r="2" fill="C"/>'
            '<path d="M16 5 2 29M16 5 9 29M16 5 23 29M16 5 30 29M7.3 20h17.4M4.6 24.6h22.8M2 29h28"'
            ' fill="none" stroke="C" stroke-width="1.8" stroke-linecap="round"/>')


@icon("krita_tool_grid", "Grid")
def _():
    return ('<rect x="4" y="4" width="24" height="24" fill="none" stroke="C" stroke-width="2"/>'
            '<path d="M12 4v24M20 4v24M4 12h24M4 20h24" fill="none" stroke="C" stroke-width="1.6"/>')


# --------------------------------------------------------------------------

def render(body, color):
    body = body.replace('"C"', f'"{color}"')
    return ('<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16" viewBox="0 0 32 32">'
            f'<!-- ImageStudio icon set, CC BY-SA 4.0 -->{body}</svg>\n')


def build(out_dir):
    os.makedirs(out_dir, exist_ok=True)
    for name, (_, body) in ICONS.items():
        for prefix, color in (("dark_", DARK), ("light_", LIGHT)):
            with open(os.path.join(out_dir, prefix + name + ".svg"), "w") as f:
                f.write(render(body, color))
    return ICONS


if __name__ == "__main__":
    build(sys.argv[1] if len(sys.argv) > 1 else "build")
