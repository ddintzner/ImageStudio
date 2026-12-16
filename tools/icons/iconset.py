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
    # a four-way cross with solid heads: reads as "move", not as a pointer
    cross = '<path d="M16 7v18M7 16h18" fill="none" stroke="C" stroke-width="2.6"/>'
    heads = ('<path fill="C" d="M16 1.5l5.5 6.5h-11ZM16 30.5l5.5-6.5h-11Z'
             'M1.5 16l6.5-5.5v11ZM30.5 16l-6.5-5.5v11Z"/>')
    return cross + heads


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


@icon("tool_refine_edge_brush", "Refine Edge Brush  (new)")
def _():
    # brush over a half-solid, half-dashed edge: "refine this border"
    brush = rot(45, brush_upright(), 16, 16)
    brush = f'<g transform="translate(6 -6) scale(.72)">{brush}</g>'
    solid = '<path fill="none" stroke="C" stroke-width="2" d="M3.5 21a8.5 8.5 0 0 0 8.5 8.5"/>'
    return solid + dashed_circle(12, 21, 8.5, n=7, start=0.55) + brush


@icon("tool_object_selection", "Object Selection  (new)")
def _():
    arrow = '<path fill="C" d="M15 14l13 8.5-6 1.2 3.6 6.3-2.6 1.5-3.6-6.3-4.4 4.2Z"/>'
    return dashed_rect(3, 3, 25, 25, corner=3) + arrow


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


@icon("krita_tool_smart_patch", "Smart Patch (Krita)")
def _():
    band = ('<rect x="1" y="10" width="30" height="12" rx="6" fill="none" stroke="C" stroke-width="2"/>'
            '<path fill="C" fill-rule="evenodd" d="M10.5 10h11v12h-11Z'
            + circle_path(14, 14, 1.1) + circle_path(18, 14, 1.1)
            + circle_path(14, 18, 1.1) + circle_path(18, 18, 1.1) + '"/>')
    return rot(-45, band)


# Dk's own Brush icon (2026-12-05): traced from Dk's drawing on the 32 grid,
# kept in the trace's own units (4x px, y up) and placed by one matrix.
BRUSH_DK_D = ("M1575 1652 c-2 -1 -10 -6 -17 -12 -7 -7 -20 -17 -28 -23 -8 -7 -21 -17 -28 -23 -7 -6 -23 -19 -35 -29 -13 -9 -30 -24 -39 -31 -9 -8 -24 -20 -33 -27 -10 -8 -21 -17 -26 -21 -5 -4 -18 -15 -30 -25 -13 -9 -27 -21 -32 -25 -5 -5 -19 -16 -30 -25 -11 -9 -25 -20 -31 -25 -7 -5 -18 -15 -26 -22 -9 -6 -22 -17 -31 -24 -9 -7 -28 -23 -43 -35 -15 -12 -32 -26 -36 -30 -5 -4 -14 -11 -20 -16 -13 -11 -17 -15 -37 -39 -9 -9 -19 -21 -23 -26 -4 -4 -14 -15 -22 -24 -7 -8 -20 -22 -27 -31 -7 -8 -21 -23 -30 -33 -9 -10 -21 -25 -28 -32 -25 -28 -28 -21 32 -81 63 -63 52 -61 98 -20 10 9 23 20 29 26 6 5 16 14 23 19 6 6 18 17 28 25 9 8 22 20 29 26 7 6 20 18 30 26 18 16 22 20 32 32 3 5 10 13 14 18 4 4 16 19 25 31 10 12 21 25 24 29 4 4 14 17 23 28 9 11 21 26 27 33 5 7 19 24 31 39 11 14 24 30 28 35 4 4 15 18 24 29 9 11 21 26 26 32 5 6 16 19 24 29 7 10 17 22 21 26 7 9 20 24 76 95 14 17 30 36 35 43 20 24 20 26 -1 46 -15 14 -19 16 -26 12z M865 1011 c-2 -1 -32 -35 -69 -77 -11 -12 -27 -30 -36 -40 -23 -26 -25 -31 -20 -38 2 -4 77 -78 81 -80 8 -5 8 -5 118 93 10 9 21 19 26 23 18 16 20 13 -40 72 -53 52 -51 51 -60 47z M657 844 c-5 -2 -13 -3 -17 -4 -9 -1 -18 -5 -39 -15 -9 -4 -19 -9 -23 -10 -20 -7 -53 -32 -70 -52 -26 -34 -38 -57 -41 -78 -1 -5 -2 -13 -4 -19 -1 -6 -3 -17 -3 -24 -1 -14 -3 -32 -5 -41 -1 -3 -2 -11 -3 -18 -1 -7 -2 -17 -4 -24 -2 -6 -4 -17 -5 -23 -1 -6 -3 -16 -4 -21 -13 -51 -12 -51 38 -39 13 3 39 9 57 13 35 9 59 15 70 19 4 1 12 3 17 4 5 1 13 3 17 4 4 1 13 3 19 4 35 8 78 35 104 67 15 18 17 21 22 34 3 7 7 17 11 23 14 26 20 71 12 85 -4 6 -110 112 -115 115 -6 3 -22 3 -34 0z")


def brush_dk():
    s = 1 / 41.44
    return (f'<g transform="matrix({s:.6f} 0 0 {-s:.6f} -8.456 41.351)">'
            f'<path fill="C" d="{BRUSH_DK_D}"/></g>')


@icon("krita_tool_freehand", "Brush")
def _():
    return brush_dk()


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
    # dodging wand: a round paddle on a thin stick, held at an angle
    return ('<circle cx="12.5" cy="12.5" r="9" fill="C" opacity=".35"/>'
            '<circle cx="12.5" cy="12.5" r="9" fill="none" stroke="C" stroke-width="2"/>'
            '<path d="m19.6 19.6 8.4 8.4" fill="none" stroke="C" stroke-width="2" stroke-linecap="round"/>')


# Outline drawn by Dk (Illustrator, 512 grid; scaled to 32 at render time).
BURN_D = "M62.4,261.4c0,0,3.6,13.4,22.1,15.5c3.4,0.4,12.4-3.2,16.6-8.2c11.4-13.5,32-51.1,32-51.1s5.3-8.9,15.3-18.3 c10-9.4,44.8-23.6,56.9-14c30.8,24.5,55,50.8,53.3,67.3c-2.4,22.3-0.9,25.1-20,42.4c-13.3,12.1-55,24.1-70.8,22.3 c-6.3-0.7-26.5-15.9-30-19c-10.5-9.5-48.6-25.5-59.4-9.5c-10.8,16.1-3.5,18-2.2,20.8c2.1,4.5,26.8,36.3,35.1,46.9 c1.3,1.7,3,3.1,5,4.1c12.6,6.4,62.9,20.8,73.5,22c16.6,1.9,54.2,6.9,147.8-36.7c22.9-10.7,44.8-16,55.6-11.5s59.2,34.4,60.3,34 c1.7-0.7,40.7-124.8,40.7-124.8s-57.9-7.4-105.1-46.2c-50.5-41.5-87.4-74.1-104.6-79.5c-6.5-2.1-105.4-19.5-126-4.2 s-65,49.8-66.9,52.4C81.4,180.6,62.4,261.4,62.4,261.4z"


@icon("tool_burn", "Burn  (new)")
def _():
    # profile of a cupped hand; the curled index finger nearly meets the
    # thumb, leaving a hole (with a small gap) that lets light through.
    return f'<path fill="C" transform="scale(.0625)" d="{BURN_D}"/>'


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


# ---- Flyout members and toolbar extras -----------------------------------
# Every tool in Photoshop's toolbox groups (CS2 to CC 2016 era) that the first
# batch did not cover, plus the controls at the bottom of the toolbox.

def scaled(inner, x, y, s):
    return f'<g transform="translate({x:g} {y:g}) scale({s:g})">{inner}</g>'


def eyedropper_body():
    return ('<rect x="12.5" y="0" width="7" height="8.5" rx="3.5" fill="C"/>'
            '<rect x="10" y="9.5" width="12" height="3" rx="1" fill="C"/>'
            '<path d="M14 13.5v11l2 4.5 2-4.5v-11" fill="none" stroke="C" stroke-width="2" stroke-linejoin="round"/>'
            '<path d="M14 19h4v5.5L16 29l-2-4.5Z" fill="C"/>')


def eraser_body():
    return rot(45, '<path d="M9.5 6a2 2 0 0 1 2-2h9a2 2 0 0 1 2 2v12h-13Z" fill="C"/>'
               '<path d="M10.5 19.5h11v8.5a1 1 0 0 1-1 1h-9a1 1 0 0 1-1-1Z" fill="none" '
               'stroke="C" stroke-width="2" stroke-linejoin="round"/>', 16, 15)


def bandage():
    return rot(-45, '<rect x="1" y="10" width="30" height="12" rx="6" fill="none" stroke="C" stroke-width="2"/>'
               '<path fill="C" fill-rule="evenodd" d="M10.5 10h11v12h-11Z'
               + circle_path(14, 14, 1.1) + circle_path(18, 14, 1.1)
               + circle_path(14, 18, 1.1) + circle_path(18, 18, 1.1) + '"/>')


def stamp():
    return ('<circle cx="16" cy="6" r="4.5" fill="C"/>'
            '<path d="M14 10h4l1.2 6.5h-6.4Z" fill="C"/>'
            '<rect x="5" y="17" width="22" height="5" rx="1.5" fill="C"/>'
            '<rect x="7" y="23" width="18" height="3" fill="C" opacity=".5"/>')


def bucket():
    return rot(-35, '<path d="M5 13h17l-2 13.5a2 2 0 0 1-2 1.5H9a2 2 0 0 1-2-1.5Z" fill="C"/>'
               '<path d="M7.5 13c0-9 12-9 12 0" fill="none" stroke="C" stroke-width="2"/>'
               '<ellipse cx="13.5" cy="13" rx="8.5" ry="2" fill="C" opacity=".5"/>', 13, 18)


def cube(x, y, s=7):
    """Small isometric cube outline with its top face filled."""
    h = s / 2
    top = f"M{x} {y - h}l{s:g} {h * .6:g}-{s:g} {h * .6:g}-{s:g}-{h * .6:g}Z"
    body = (f"M{x - s} {y - h + h * .6:g}v{s:g}l{s:g} {h * .6:g} {s:g}-{h * .6:g}v-{s:g}"
            f"M{x} {y + h * .2:g}v{s:g}")
    return (f'<path d="{top}" fill="C"/>'
            f'<path d="{body}" fill="none" stroke="C" stroke-width="1.6" stroke-linejoin="round"/>')


def plus(x, y, r=3.5, w=2):
    return f'<path d="M{x - r:g} {y}h{2 * r:g}M{x} {y - r:g}v{2 * r:g}" fill="none" stroke="C" stroke-width="{w}"/>'


def minus(x, y, r=3.5, w=2):
    return f'<path d="M{x - r:g} {y}h{2 * r:g}" fill="none" stroke="C" stroke-width="{w}"/>'


def curved_arrow(cx, cy, r, a0, a1, w=2, head=3.2):
    """Arc from a0 to a1 (degrees, clockwise) with an arrowhead at a1."""
    p = lambda a: (cx + r * math.cos(math.radians(a)), cy + r * math.sin(math.radians(a)))
    (x0, y0), (x1, y1) = p(a0), p(a1)
    large = 1 if (a1 - a0) % 360 > 180 else 0
    t = math.radians(a1 + 90)                    # tangent direction at the end
    tx, ty = math.cos(t), math.sin(t)
    nx, ny = -ty, tx
    hx, hy = x1 + tx * head, y1 + ty * head
    b1 = (x1 - nx * head * .6, y1 - ny * head * .6)
    b2 = (x1 + nx * head * .6, y1 + ny * head * .6)
    return (f'<path d="M{x0:.2f} {y0:.2f}A{r:g} {r:g} 0 {large} 1 {x1:.2f} {y1:.2f}" fill="none" '
            f'stroke="C" stroke-width="{w}" stroke-linecap="round"/>'
            f'<path d="M{hx:.2f} {hy:.2f}L{b1[0]:.2f} {b1[1]:.2f}L{b2[0]:.2f} {b2[1]:.2f}Z" fill="C"/>')


TYPE_T = ("M5 3h22v7.5h-1.8C25 7.8 24 6.6 21.8 6.6H18.6v18.6c0 2 .9 2.6 3.4 2.6"
          "V29.5H10V27.8c2.5 0 3.4-.6 3.4-2.6V6.6H10.2C8 6.6 7 7.8 6.8 10.5H5Z")


@icon("tool_artboard", "Artboard  (new)")
def _():
    return ('<rect x="8" y="8" width="16" height="16" fill="C" opacity=".35"/>'
            '<path d="M8 2v28M24 2v28M2 8h28M2 24h28" fill="none" stroke="C" stroke-width="2"/>')


@icon("tool_single_row_selection", "Single Row Marquee  (new)")
def _():
    d = "".join(f"M{x} 16h3" for x in range(2, 30, 5))
    return (f'<path d="{d}" fill="none" stroke="C" stroke-width="2"/>'
            '<path d="M2 11v10M30 11v10" fill="none" stroke="C" stroke-width="1.6" opacity=".55"/>')


@icon("tool_single_column_selection", "Single Column Marquee  (new)")
def _():
    d = "".join(f"M16 {y}v3" for y in range(2, 30, 5))
    return (f'<path d="{d}" fill="none" stroke="C" stroke-width="2"/>'
            '<path d="M11 2h10M11 30h10" fill="none" stroke="C" stroke-width="1.6" opacity=".55"/>')


@icon("tool_perspective_crop", "Perspective Crop  (new)")
def _():
    return ('<path d="M10 2 7 24h23M3 9h20l3 21" fill="none" stroke="C" stroke-width="3.4" '
            'stroke-linejoin="miter"/>'
            '<path d="M12.5 13h10M11.5 18.5h12" fill="none" stroke="C" stroke-width="1.4" opacity=".55"/>')


def knife():
    return ('<path d="M13 13 16 1l3 12Z" fill="C" opacity=".55"/>'
            '<rect x="12.5" y="13.5" width="7" height="3" fill="C"/>'
            '<rect x="13" y="17.5" width="6" height="13" rx="1.5" fill="C"/>')


@icon("tool_slice", "Slice  (new)")
def _():
    return rot(-135, knife()) + '<path d="M2 30 12 20" fill="none" stroke="C" stroke-width="1.4" stroke-dasharray="2 2" opacity=".7"/>'


@icon("tool_slice_select", "Slice Select  (new)")
def _():
    arrow = f'<path fill="C" d="{ARROW_D}"/>'
    return scaled(rot(-135, knife()), 0, 0, .62) + scaled(arrow, 12, 9, .78)


@icon("tool_3d_material_eyedropper", "3D Material Eyedropper  (new)")
def _():
    return scaled(rot(45, eyedropper_body()), 8, 0, .75) + cube(9, 23, 7)


@icon("tool_color_sampler", "Color Sampler  (new)")
def _():
    return (scaled(rot(45, eyedropper_body()), 8, 0, .75)
            + '<circle cx="9" cy="23" r="5.5" fill="none" stroke="C" stroke-width="1.8"/>'
            + '<path d="M9 15.5v4M9 26.5v4M1.5 23h4M12.5 23h4" fill="none" stroke="C" stroke-width="1.8"/>')


@icon("tool_note", "Note  (new)")
def _():
    return ('<path fill="C" fill-rule="evenodd" d="M4 4h24v16l-8 8H4Z'
            'M8 9h16v2H8ZM8 13.5h16v2H8ZM8 18h9v2H8Z"/>'
            '<path d="M20 28v-6a2 2 0 0 1 2-2h6" fill="none" stroke="C" stroke-width="1.6" opacity=".55"/>')


@icon("tool_count", "Count  (new)")
def _():
    one = '<path d="M5 11.5 9 9v14" fill="none" stroke="C" stroke-width="2.4" stroke-linecap="round" stroke-linejoin="round"/>'
    two = ('<path d="M13.5 12.5c0-2.2 1.7-3.5 3.8-3.5s3.7 1.4 3.7 3.4c0 4-7.5 6.4-7.5 10.6h7.8" fill="none" '
           'stroke="C" stroke-width="2.4" stroke-linecap="round" stroke-linejoin="round"/>')
    return one + two + scaled(f'<path fill="C" d="{ARROW_D}"/>', 20, 14, .55)


@icon("tool_spot_healing", "Spot Healing Brush  (new)")
def _():
    return scaled(bandage(), 4, 0, .78) + dashed_circle(9, 23, 6.5, n=7, w=1.8, start=0.2)


@icon("tool_healing_brush", "Healing Brush  (new)")
def _():
    return bandage()


@icon("tool_patch", "Patch  (new)")
def _():
    patch = ('<rect x="5" y="5" width="22" height="22" rx="3" fill="C"/>'
             '<rect x="9" y="9" width="14" height="14" fill="none" stroke="C" stroke-width="1.4" '
             'stroke-dasharray="2.4 1.6" opacity=".001"/>')
    stitches = "".join(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" fill="C"/>'
                       for x, y, w, h in [])
    body = ('<path fill="C" fill-rule="evenodd" d="M8 5h16a3 3 0 0 1 3 3v16a3 3 0 0 1-3 3H8a3 3 0 0 1-3-3V8a3 3 0 0 1 3-3Z'
            + "".join(f"M{x} 9h2.4v1.4H{x}Z" for x in (9.5, 13.5, 17.5))
            + "".join(f"M{x} 21.6h2.4v1.4H{x}Z" for x in (9.5, 13.5, 17.5))
            + "".join(f"M9 {y}h1.4v2.4H9Z" for y in (12.5, 16.5))
            + "".join(f"M21.6 {y}h1.4v2.4h-1.4Z" for y in (12.5, 16.5)) + '"/>')
    return rot(-12, body)


@icon("tool_content_aware_move", "Content-Aware Move  (new)")
def _():
    cross = ('<path d="M18 13v14M11 20h14" fill="none" stroke="C" stroke-width="2"/>'
             '<path fill="C" d="M18 10.5l3 3.5h-6ZM18 29.5l3-3.5h-6ZM8.5 20l3.5-3v6ZM27.5 20 24 17v6Z"/>')
    return dashed_rect(2, 2, 14, 14, corner=3) + cross


@icon("tool_red_eye", "Red Eye  (new)")
def _():
    return ('<path d="M2 18c3.5-5.5 8.4-8.5 14-8.5s10.5 3 14 8.5c-3.5 5.5-8.4 8.5-14 8.5S5.5 23.5 2 18Z" '
            'fill="none" stroke="C" stroke-width="2" stroke-linejoin="round"/>'
            '<circle cx="16" cy="18" r="5" fill="C"/>' + plus(26, 5, 3.2))


@icon("tool_color_replacement", "Color Replacement  (new)")
def _():
    return (scaled(rot(45, brush_upright()), 8, 0, .75)
            + '<circle cx="7" cy="21" r="4.5" fill="C"/>'
            + '<circle cx="13" cy="26" r="4.5" fill="none" stroke="C" stroke-width="1.8"/>')


@icon("tool_mixer_brush", "Mixer Brush  (new)")
def _():
    return (scaled(rot(45, brush_upright()), 8, 0, .75)
            + '<path fill="C" d="M8 15s5 6 5 9.5a5 5 0 0 1-10 0C3 21 8 15 8 15Z"/>')


@icon("tool_pattern_stamp", "Pattern Stamp  (new)")
def _():
    checks = "".join(f'<rect x="{x}" y="{y}" width="3" height="2" fill="C"/>'
                     for i, x in enumerate(range(4, 28, 3)) for y in ((27,) if i % 2 == 0 else (29,)))
    return stamp() + checks


def history_arrow():
    return curved_arrow(16, 16, 12.5, 200, 120, w=2, head=3.4)


@icon("tool_history_brush", "History Brush  (new)")
def _():
    return history_arrow() + scaled(rot(45, brush_upright()), 7, 7, .56)


@icon("tool_art_history_brush", "Art History Brush  (new)")
def _():
    curl = ('<path d="M3 27c2-4 5-4 6-1.5S8 31 5.5 29.5" fill="none" stroke="C" stroke-width="1.8" '
            'stroke-linecap="round"/>')
    return history_arrow() + scaled(rot(45, brush_upright()), 7, 7, .56) + curl


@icon("tool_background_eraser", "Background Eraser  (new)")
def _():
    checks = "".join(f'<rect x="{x}" y="{y}" width="3" height="3" fill="C" opacity=".55"/>'
                     for x in range(14, 30, 3) for y in (24, 27) if ((x - 14) // 3 + (y - 24) // 3) % 2 == 0)
    return scaled(eraser_body(), 0, -2, .8) + checks


@icon("tool_magic_eraser", "Magic Eraser  (new)")
def _():
    return scaled(eraser_body(), 0, 6, .8) + sparkle(25, 7, 6)


@icon("tool_3d_material_drop", "3D Material Drop  (new)")
def _():
    return scaled(bucket(), 0, 0, .8) + cube(24, 23, 6.5)


def small_nib():
    return scaled(rot(30, nib_upright()), 0, 2, .8)


@icon("tool_add_anchor", "Add Anchor Point  (new)")
def _():
    return small_nib() + plus(25, 7, 4.5, 2.4)


@icon("tool_delete_anchor", "Delete Anchor Point  (new)")
def _():
    return small_nib() + minus(25, 7, 4.5, 2.4)


@icon("tool_convert_anchor", "Convert Point  (new)")
def _():
    return ('<path d="M4 28 16 8l12 20" fill="none" stroke="C" stroke-width="2.6" stroke-linejoin="miter"/>'
            '<path d="M4 8h24" fill="none" stroke="C" stroke-width="1.6" opacity=".7"/>'
            '<rect x="13.5" y="5.5" width="5" height="5" fill="C"/>'
            '<circle cx="4" cy="8" r="2.4" fill="C"/><circle cx="28" cy="8" r="2.4" fill="C"/>')


def down_arrow(x):
    return (f'<path d="M{x} 4v20" fill="none" stroke="C" stroke-width="2"/>'
            f'<path fill="C" d="M{x - 3.5:g} 22h7L{x} 29Z"/>')


@icon("tool_type_vertical", "Vertical Type  (new)")
def _():
    return scaled(f'<path fill="C" d="{TYPE_T}"/>', 0, 4, .72) + down_arrow(27)


def t_outline():
    return (f'<path d="{TYPE_T}" fill="none" stroke="C" stroke-width="1.8" '
            'stroke-dasharray="2.6 1.8" stroke-linejoin="round"/>')


@icon("tool_type_mask", "Horizontal Type Mask  (new)")
def _():
    return t_outline()


@icon("tool_type_mask_vertical", "Vertical Type Mask  (new)")
def _():
    return scaled(t_outline(), 0, 4, .72) + down_arrow(27)


@icon("tool_rounded_rectangle", "Rounded Rectangle  (new)")
def _():
    return '<rect x="3" y="6" width="26" height="20" rx="6" fill="C"/>'


@icon("tool_custom_shape", "Custom Shape  (new)")
def _():
    pts = []
    for i in range(10):
        a = math.radians(-90 + i * 36)
        r = 14 if i % 2 == 0 else 6.2
        pts.append(f"{16 + r * math.cos(a):.2f},{17 + r * math.sin(a):.2f}")
    return f'<polygon points="{" ".join(pts)}" fill="C" stroke="C" stroke-width="2" stroke-linejoin="round"/>'


@icon("tool_rotate_view", "Rotate View  (new)")
def _():
    page = rot(-20, '<rect x="9" y="7" width="14" height="18" rx="1" fill="C"/>')
    return page + curved_arrow(16, 16, 14, 205, 290, w=2, head=3.2) + curved_arrow(16, 16, 14, 25, 110, w=2, head=3.2)


# ---- Toolbox controls -----------------------------------------------------

@icon("toolbox_default_colors", "Default Colors (D)")
def _():
    # fixed black over white on every theme, as in the classic editor, with
    # a mid-gray edge so both squares read on light and dark toolbars
    return ('<rect x="11.5" y="11.5" width="19" height="19" fill="#ffffff" stroke="#8c8c8c" stroke-width="3"/>'
            '<rect x="1.5" y="1.5" width="19" height="19" fill="#000000" stroke="#bdbdbd" stroke-width="3"/>')


@icon("toolbox_swap_colors", "Swap Colors (X)")
def _():
    # the bend sits top-right; one head points left at the foreground
    # square, the other points down at the background square
    return ('<path d="M9 8h9a7 7 0 0 1 7 7v9" fill="none" stroke="C" stroke-width="3.4"/>'
            '<path fill="C" d="M1 8 10 1v14ZM25 31l-7-9h14Z"/>')


@icon("toolbox_quick_mask", "Quick Mask (Q)")
def _():
    return ('<path fill="C" fill-rule="evenodd" d="M4 5h24a1 1 0 0 1 1 1v20a1 1 0 0 1-1 1H4a1 1 0 0 1-1-1V6a1 1 0 0 1 1-1Z'
            + circle_path(16, 16, 6.5) + '"/>')


@icon("toolbox_screen_mode", "Screen Mode (F)")
def _():
    return ('<rect x="3" y="5" width="26" height="20" rx="1" fill="none" stroke="C" stroke-width="2"/>'
            '<rect x="7" y="9" width="18" height="12" fill="C"/>'
            '<path d="M11 29h10" fill="none" stroke="C" stroke-width="2"/>')


@icon("toolbox_edit_toolbar", "Edit Toolbar (...)")
def _():
    return ('<circle cx="7" cy="16" r="2.6" fill="C"/><circle cx="16" cy="16" r="2.6" fill="C"/>'
            '<circle cx="25" cy="16" r="2.6" fill="C"/>')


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


# ---- Layers panel ----------------------------------------------------------
# bottom bar, Kind filter and Lock row

@icon("layer_link", "Link Layers")
def _():
    link = ('<path d="M13 11h-4a5 5 0 0 0 0 10h4M19 11h4a5 5 0 0 1 0 10h-4M11 16h10" '
            'fill="none" stroke="C" stroke-width="2.4" stroke-linecap="round"/>')
    return link


@icon("layer_fx", "Add a Layer Style")
def _():
    f = ('<path d="M15 6.5c-2.6-1-4.6 0-5.2 3L7.4 26c-.5 2.6-2.2 3.4-4.4 2.6M6 13.5h7.5" '
         'fill="none" stroke="C" stroke-width="2.2" stroke-linecap="round"/>')
    x = ('<path d="M15.5 14.5l9.5 11M25.5 14.5l-10 11" fill="none" stroke="C" stroke-width="2.2" '
         'stroke-linecap="round"/>')
    return f + x


@icon("layer_mask", "Add Layer Mask")
def _():
    return ('<path fill="C" fill-rule="evenodd" d="M5 6h22a1 1 0 0 1 1 1v18a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1V7a1 1 0 0 1 1-1Z'
            + circle_path(16, 16, 6) + '"/>')


@icon("layer_adjustment", "Create New Fill or Adjustment Layer")
def _():
    return ('<circle cx="16" cy="16" r="11" fill="none" stroke="C" stroke-width="2.2"/>'
            '<path fill="C" d="M16 5a11 11 0 0 0 0 22Z" transform="rotate(45 16 16)"/>')


@icon("layer_group", "Create a New Group")
def _():
    return ('<path fill="C" d="M3 8a2 2 0 0 1 2-2h7l3 3h12a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2Z"/>')


@icon("layer_new", "Create a New Layer")
def _():
    return ('<rect x="5" y="5" width="22" height="22" rx="1" fill="none" stroke="C" stroke-width="2.2"/>'
            '<path d="M16 10.5v11M10.5 16h11" fill="none" stroke="C" stroke-width="2.2"/>')


@icon("layer_delete", "Delete Layer")
def _():
    return ('<path d="M5 8h22M12.5 8V5h7v3" fill="none" stroke="C" stroke-width="2.2" stroke-linejoin="round"/>'
            '<path d="M8 11h16l-1.4 16a2 2 0 0 1-2 1.8h-9.2a2 2 0 0 1-2-1.8Z" fill="none" stroke="C" '
            'stroke-width="2.2" stroke-linejoin="round"/>'
            '<path d="M13 15v9M16 15v9M19 15v9" fill="none" stroke="C" stroke-width="1.8"/>')


@icon("layer_filter_pixel", "Filter for Pixel Layers")
def _():
    return ('<rect x="4" y="6" width="24" height="20" fill="none" stroke="C" stroke-width="2.2"/>'
            '<path fill="C" d="M7 23l6-8 4 5 3-3.5 5 6.5Z"/><circle cx="21.5" cy="11.5" r="2.2" fill="C"/>')


@icon("layer_filter_adjustment", "Filter for Adjustment Layers")
def _():
    return ('<circle cx="16" cy="16" r="10.5" fill="none" stroke="C" stroke-width="2.2"/>'
            '<path fill="C" d="M16 5.5a10.5 10.5 0 0 0 0 21Z"/>')


@icon("layer_filter_type", "Filter for Type Layers")
def _():
    return '<path fill="C" d="M5 5h22v6h-2.6l-.8-3.2H18v17.4l3 .8V28H11v-2l3-.8V7.8H8.4L7.6 11H5Z"/>'


@icon("layer_filter_shape", "Filter for Shape Layers")
def _():
    handles = "".join(f'<rect x="{x}" y="{y}" width="6" height="6" fill="C"/>'
                      for x, y in ((3, 3), (23, 3), (3, 23), (23, 23)))
    return ('<path d="M6 9v14M26 9v14M9 6h14M9 26h14" fill="none" stroke="C" stroke-width="2"/>' + handles)


@icon("layer_filter_embedded", "Filter for Embedded Objects")
def _():
    return ('<path d="M7 3h12l7 7v19H7Z" fill="none" stroke="C" stroke-width="2.2" stroke-linejoin="round"/>'
            '<path d="M18.5 3.5V10.5H25.5" fill="none" stroke="C" stroke-width="2"/>'
            '<rect x="11" y="15" width="11" height="10" fill="C"/>')


@icon("layer_filter_search", "Search Layers")
def _():
    return ('<circle cx="13" cy="13" r="8.5" fill="none" stroke="C" stroke-width="2.6"/>'
            '<path d="M19.5 19.5 28 28" fill="none" stroke="C" stroke-width="3.6" stroke-linecap="round"/>')


@icon("layer_visible", "Layer Visible (eye)")
def _():
    # full almond eye, large dark iris and a bright pupil, like the
    # classic editor's visibility eye
    return ('<path fill="C" fill-rule="evenodd" d="M1 16C5 9.2 10.2 6 16 6s11 3.2 15 10c-4 6.8-9.2 10-15 10S5 22.8 1 16Z'
            'M16 9.8a6.2 6.2 0 1 0 0 12.4 6.2 6.2 0 1 0 0-12.4Z"/>'
            '<circle cx="16" cy="16" r="3" fill="C"/>')


@icon("layer_hidden", "Layer Hidden (empty box)")
def _():
    return '<rect x="6" y="6" width="20" height="20" fill="none" stroke="C" stroke-width="1.8"/>'


@icon("channel_load_selection", "Load Channel or Path as Selection")
def _():
    return dashed_circle(16, 16, 11, n=12, w=2.2)


@icon("path_fill", "Fill Path with Foreground Color")
def _():
    return '<circle cx="16" cy="16" r="11.5" fill="C"/>'


@icon("path_stroke", "Stroke Path with Brush")
def _():
    return '<circle cx="16" cy="16" r="11" fill="none" stroke="C" stroke-width="2.4"/>'


@icon("path_from_selection", "Make Work Path from Selection")
def _():
    knots = "".join(f'<rect x="{x - 3}" y="{y - 3}" width="6" height="6" fill="C"/>'
                    for x, y in ((16, 4), (28, 16), (16, 28), (4, 16)))
    return '<circle cx="16" cy="16" r="12" fill="none" stroke="C" stroke-width="2"/>' + knots


@icon("layer_row_locked", "Layer Locked (row badge)")
def _():
    # outlined padlock with a keyhole dot, as shown at the end of a layer row
    return ('<path d="M9.5 13.5V9a6.5 6.5 0 0 1 13 0v4.5" fill="none" stroke="C" stroke-width="2.6"/>'
            '<rect x="4.3" y="13.8" width="23.4" height="16.4" rx="2.4" fill="none" stroke="C" stroke-width="2.6"/>'
            '<circle cx="16" cy="22" r="2.6" fill="C"/>')


@icon("layer_row_unlocked", "Layer Unlocked (row badge)")
def _():
    return ('<path d="M9.5 13.5V9a6.5 6.5 0 0 1 12.6-2.3" fill="none" stroke="C" stroke-width="2.6"/>'
            '<rect x="4.3" y="13.8" width="23.4" height="16.4" rx="2.4" fill="none" stroke="C" stroke-width="2.6"/>'
            '<circle cx="16" cy="22" r="2.6" fill="C"/>')


@icon("layer_filter_switch", "Turn Layer Filtering On or Off")
def _():
    return ('<rect x="10" y="3" width="12" height="26" rx="6" fill="none" stroke="C" stroke-width="2"/>'
            '<circle cx="16" cy="10" r="4" fill="C"/>')


@icon("layer_lock_transparent", "Lock Transparent Pixels")
def _():
    cells = "".join(f'<rect x="{x}" y="{y}" width="6" height="6" fill="C"/>'
                    for x, y in ((5, 5), (17, 5), (11, 11), (23, 11), (5, 17), (17, 17), (11, 23), (23, 23)))
    return '<rect x="5" y="5" width="24" height="24" fill="none" stroke="C" stroke-width="1.6"/>' + cells


@icon("layer_lock_pixels", "Lock Image Pixels")
def _():
    return ('<path fill="C" d="M27.5 3.2c1 .8 1 2 .2 3L18 18.5l-3.4-3.2L25 3.6c.8-.9 1.8-1.1 2.5-.4Z"/>'
            '<path fill="C" d="M13.2 16.7l3.1 2.9c-.3 4.8-3.5 8.4-11.3 9.2 2.4-2.1 2-5.1 3.4-8 1-2 2.7-3.5 4.8-4.1Z"/>')


@icon("layer_lock_position", "Lock Position")
def _():
    return ('<path d="M16 6v20M6 16h20" fill="none" stroke="C" stroke-width="2.2"/>'
            '<path fill="C" d="M16 2l4.4 5h-8.8ZM16 30l4.4-5h-8.8ZM2 16l5-4.4v8.8ZM30 16l-5-4.4v8.8Z"/>')


@icon("layer_lock_all", "Lock All")
def _():
    return ('<path d="M10.5 14v-3.5a5.5 5.5 0 0 1 11 0V14" fill="none" stroke="C" stroke-width="2.4"/>'
            '<path fill="C" fill-rule="evenodd" d="M7 14h18v14H7Z' + circle_path(16, 20, 2) + 'M15 21h2v4h-2Z"/>')



# ---- Options bar (brush) --------------------------------------------------

@icon("optionsbar_home", "Home")
def _():
    return ('<path fill="none" stroke="C" stroke-width="2.4" stroke-linejoin="round" '
            'd="M5 15 16 5.5 27 15M8.5 12.5V27h5.5v-7.5h4V27h5.5V12.5"/>')


# ---- Options bar (selection tools) ---------------------------------------

@icon("optionsbar_sel_new", "New Selection")
def _():
    return '<path fill="C" d="M7 7h18v18H7Z"/>'


@icon("optionsbar_sel_add", "Add to Selection")
def _():
    return '<path fill="C" d="M4 4h16v8h8v16H12v-8H4Z"/>'


@icon("optionsbar_sel_subtract", "Subtract from Selection")
def _():
    return ('<path fill="C" d="M4 4h16v8h-8v8H4Z"/>'
            '<path fill="none" stroke="C" stroke-width="1.6" d="M12.8 12.8h14.4v14.4H12.8Z"/>')


@icon("optionsbar_sel_intersect", "Intersect with Selection")
def _():
    return ('<path fill="none" stroke="C" stroke-width="1.6" d="M4.8 4.8h14.4v14.4H4.8ZM12.8 12.8h14.4v14.4H12.8Z"/>'
            '<path fill="C" d="M12 12h8v8h-8Z"/>')


@icon("optionsbar_swap", "Swap Width and Height")
def _():
    return ('<path fill="none" stroke="C" stroke-width="2" d="M6 12h17M17 21H26"/>'
            '<path fill="C" d="M23 7.5l5 4.5-5 4.5ZM9 16.5 4 21l5 4.5Z"/>'
            '<path fill="none" stroke="C" stroke-width="2" d="M9 21h8"/>')


@icon("optionsbar_brush_settings", "Brush Settings Panel")
def _():
    folder = ('<path fill="none" stroke="C" stroke-width="2" stroke-linejoin="round" '
              'd="M3.5 9.5h8l2.5 2.5h14.5v14.5H3.5Z"/>')
    brush = ('<path fill="C" d="M28.6 2.2c.8.6.9 1.6.3 2.4L22 13.4l-2.4-2.2 7-8.6c.5-.7 1.4-.9 2-.4Z"/>'
             '<path fill="C" d="M18.6 12.3l2.3 2.1c-.3 3.4-2.6 5.7-7.4 6.1 1.6-1.4 1.3-3.4 2.3-5.3.7-1.4 1.6-2.4 2.8-2.9Z"/>')
    return folder + brush


def _stylus():
    # a stylus pressing down on the bottom right, shared by the pressure toggles
    return ('<path fill="C" d="M27.6 2.4c1 1 1 2.4.1 3.4L18.4 15l-3.4-3.4L24.2 2.4c1-.9 2.4-.9 3.4 0Z"/>'
            '<path fill="C" d="M14 12.6l3.4 3.4-4.6 1.8c-.5.2-1-.3-.8-.8Z"/>')


@icon("optionsbar_pressure_opacity", "Pressure for Opacity")
def _():
    ring = ('<path fill="C" fill-rule="evenodd" d="' + circle_path(11, 21, 8.5) + circle_path(11, 21, 6.5) + '"/>'
            '<path fill="C" d="M11 14.5a6.5 6.5 0 0 0 0 13Z"/>')
    return ring + _stylus()


@icon("optionsbar_pressure_size", "Pressure for Size")
def _():
    rings = ('<path fill="C" fill-rule="evenodd" d="' + circle_path(11, 21, 8.5) + circle_path(11, 21, 6.7)
             + circle_path(11, 21, 4) + circle_path(11, 21, 2.2) + '"/>')
    return rings + _stylus()


@icon("optionsbar_airbrush", "Airbrush")
def _():
    body = ('<path fill="C" d="M7 13.5h13.5c1.4 0 2.5 1.1 2.5 2.5s-1.1 2.5-2.5 2.5H7Z"/>'
            '<path fill="C" d="M7 13.5 3 15v2l4 1.5Z"/>'
            '<path fill="C" d="M14 18.5h3.4l1 9.5h-5.4Z"/>'
            '<path fill="C" d="M13 9.5h4v4h-4Z"/>'
            '<rect x="12" y="7.5" width="6" height="2" rx="1" fill="C"/>')
    spray = ('<circle cx="26" cy="12" r="1.2" fill="C"/><circle cx="28.5" cy="16" r="1.2" fill="C"/>'
             '<circle cx="26" cy="20" r="1.2" fill="C"/><circle cx="29.5" cy="11" r=".9" fill="C"/>'
             '<circle cx="29.5" cy="21" r=".9" fill="C"/>')
    return body + spray


@icon("optionsbar_settings", "Smoothing Options")
def _():
    teeth = 8
    pts = []
    for i in range(teeth * 4):
        a = 2 * math.pi * i / (teeth * 4) - math.pi / 2
        r = 12.5 if (i % 4) in (1, 2) else 9.8
        pts.append(f"{16 + r * math.cos(a):.2f} {16 + r * math.sin(a):.2f}")
    gear = "M" + "L".join(pts) + "Z" + circle_path(16, 16, 4.2)
    return f'<path fill="C" fill-rule="evenodd" d="{gear}"/>'


@icon("optionsbar_angle", "Brush Angle")
def _():
    return ('<path fill="none" stroke="C" stroke-width="2.2" stroke-linejoin="round" d="M27 26H5L22 7"/>'
            '<path fill="none" stroke="C" stroke-width="1.8" d="M15 26a10 10 0 0 0-3.3-7.4"/>')


@icon("optionsbar_symmetry", "Paint Symmetry")
def _():
    wings = ('<path fill="none" stroke="C" stroke-width="2" stroke-linejoin="round" '
             'd="M14.6 15C12 9.5 7.5 5 4 5.5 2.5 6 3 10 4.5 13c1 2 3 3 5 3.2-2.5.8-4.4 2.8-4.4 5.4 0 3 2.6 4.6 4.8 4 2.4-.6 3.8-4 4.7-7.6'
             'M17.4 15C20 9.5 24.5 5 28 5.5c1.5.5 1 4.5-.5 7.5-1 2-3 3-5 3.2 2.5.8 4.4 2.8 4.4 5.4 0 3-2.6 4.6-4.8 4-2.4-.6-3.8-4-4.7-7.6"/>')
    body = '<path fill="C" d="M15 11h2v14.5l-1 1.5-1-1.5Z"/>'
    return wings + body


# ---- Options bar (other tools) --------------------------------------------

def _steps(xs, w, y0=6, y1=26):
    return "".join(f'<rect x="{x:g}" y="{y0}" width="{w:g}" height="{y1 - y0}" fill="C" fill-opacity="{o:.2f}"/>'
                   for x, o in xs)


@icon("optionsbar_gradient_linear", "Linear Gradient")
def _():
    return _steps([(5 + i * 4, 0.12 + i * 0.16) for i in range(6)], 4) + \
        '<rect x="5" y="6" width="24" height="20" fill="none" stroke="C" stroke-width="1.4"/>'


@icon("optionsbar_gradient_radial", "Radial Gradient")
def _():
    rings = "".join(f'<circle cx="17" cy="16" r="{r}" fill="C" fill-opacity="{o}"/>'
                    for r, o in ((10, .25), (7.5, .3), (5, .45), (2.6, .9)))
    return '<rect x="5" y="6" width="24" height="20" fill="none" stroke="C" stroke-width="1.4"/>' + rings


@icon("optionsbar_gradient_angle", "Angle Gradient")
def _():
    out = '<rect x="5" y="6" width="24" height="20" fill="none" stroke="C" stroke-width="1.4"/>'
    n = 8
    for i in range(n):
        a0, a1 = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
        x0, y0 = 17 + 13 * math.cos(a0), 16 + 13 * math.sin(a0)
        x1, y1 = 17 + 13 * math.cos(a1), 16 + 13 * math.sin(a1)
        out += (f'<path fill="C" fill-opacity="{0.1 + i * 0.11:.2f}" '
                f'd="M17 16L{max(5, min(29, x0)):.2f} {max(6, min(26, y0)):.2f}L{max(5, min(29, x1)):.2f} {max(6, min(26, y1)):.2f}Z"/>')
    return out


@icon("optionsbar_gradient_reflected", "Reflected Gradient")
def _():
    ops = [0.95, 0.6, 0.3, 0.12, 0.3, 0.6, 0.95]
    return _steps([(5 + i * 24 / 7, o) for i, o in enumerate(ops)], 24 / 7) + \
        '<rect x="5" y="6" width="24" height="20" fill="none" stroke="C" stroke-width="1.4"/>'


@icon("optionsbar_gradient_diamond", "Diamond Gradient")
def _():
    out = '<rect x="5" y="6" width="24" height="20" fill="none" stroke="C" stroke-width="1.4"/>'
    for r, o in ((10, .25), (7, .35), (4.4, .55), (2, .95)):
        out += f'<path fill="C" fill-opacity="{o}" d="M17 {16 - r}L{17 + r} 16 17 {16 + r} {17 - r} 16Z"/>'
    return out


@icon("optionsbar_crop_overlay", "Crop Overlay Options")
def _():
    return ('<rect x="4" y="6" width="24" height="20" fill="none" stroke="C" stroke-width="2"/>'
            '<path fill="none" stroke="C" stroke-width="1.4" d="M12 6v20M20 6v20M4 12.7h24M4 19.3h24"/>')


@icon("optionsbar_straighten", "Straighten")
def _():
    return ('<path fill="none" stroke="C" stroke-width="2" stroke-linecap="round" d="M4 24 28 10"/>'
            '<path fill="none" stroke="C" stroke-width="1.6" d="M4 24h24M13 24a9 9 0 0 0-1.3-4.6"/>'
            '<circle cx="4" cy="24" r="2.2" fill="C"/><circle cx="28" cy="10" r="2.2" fill="C"/>')


def _magnifier(sign):
    # Photoshop's Zoom In / Zoom Out button shape: a large lens at the upper
    # left with the sign inside it, and a short, thick handle that widens
    # towards the lower right corner (our own drawing). The same art is
    # written over krita/pics/Breeze-*/*_zoom-in.svg / *_zoom-out.svg (View >
    # Zoom In/Out, shortcut editor, Text tool toolbar) so all zoom icons match.
    glass = ('<path fill="C" fill-rule="evenodd" d="' + circle_path(12.5, 12.5, 10) + circle_path(12.5, 12.5, 7.6) + '"/>'
             '<g transform="rotate(45 12.5 12.5)">'
             '<rect x="21.9" y="11" width="3.4" height="3" fill="C"/>'
             '<rect x="24.6" y="10" width="9.4" height="5" rx="2.5" fill="C"/></g>')
    bar = '<rect x="8.3" y="11.3" width="8.4" height="2.4" fill="C"/>'
    if sign == "+":
        bar += '<rect x="11.3" y="8.3" width="2.4" height="8.4" fill="C"/>'
    return glass + bar


@icon("optionsbar_zoom_in", "Zoom In")
def _():
    return _magnifier("+")


@icon("optionsbar_zoom_out", "Zoom Out")
def _():
    return _magnifier("-")


@icon("optionsbar_path_operations", "Path Operations")
def _():
    return ('<path fill="C" d="M4 4h15v15H4Z"/>'
            '<path fill="none" stroke="C" stroke-width="1.8" d="M12.9 12.9h15.2v15.2H12.9Z"/>')


@icon("optionsbar_path_alignment", "Path Alignment")
def _():
    return ('<path fill="none" stroke="C" stroke-width="2" d="M5 4v24"/>'
            '<rect x="8" y="7" width="18" height="6" fill="C"/><rect x="8" y="18" width="11" height="6" fill="C"/>')


@icon("optionsbar_path_arrangement", "Path Arrangement")
def _():
    return ('<path fill="none" stroke="C" stroke-width="1.8" stroke-linejoin="round" d="M16 20.5 4 15l12-5.5 12 5.5Z"/>'
            '<path fill="C" d="M16 15.5 4 10l12-5.5L28 10Z"/>'
            '<path fill="none" stroke="C" stroke-width="1.8" stroke-linejoin="round" d="M4 20l12 5.5L28 20"/>')


@icon("optionsbar_clone_source", "Clone Source Panel")
def _():
    panel = '<rect x="3" y="4" width="26" height="24" rx="1.5" fill="none" stroke="C" stroke-width="2"/>'
    stamp = ('<path fill="C" d="M13.2 8.5h5.6l-1 6h3.7c1 0 1.8.8 1.8 1.8V19H8.7v-2.7c0-1 .8-1.8 1.8-1.8h3.7Z"/>'
             '<rect x="8.7" y="20.5" width="14.6" height="2.2" fill="C"/>')
    return panel + stamp


@icon("optionsbar_ignore_adjustments", "Ignore Adjustment Layers When Cloning")
def _():
    disc = ('<path fill="C" fill-rule="evenodd" d="' + circle_path(16, 16, 10) + circle_path(16, 16, 8) + '"/>'
            '<path fill="C" d="M16 8a8 8 0 0 1 0 16Z"/>')
    slash = '<path fill="none" stroke="C" stroke-width="2.4" stroke-linecap="round" d="M5 27 27 5"/>'
    return disc + slash


# ---- Paint symmetry menu (options bar butterfly) ---------------------------
# A rounded frame stands for the canvas; the bold line is the mirror.

SYM_FRAME = '<rect x="4" y="4" width="24" height="24" rx="4" fill="none" stroke="C" stroke-width="1.6"/>'
SYM_DOT = '<circle cx="{x:g}" cy="{y:g}" r="1.9" fill="C"/>'


def sym(axis, dots=()):
    return SYM_FRAME + axis + "".join(SYM_DOT.format(x=x, y=y) for x, y in dots)


def sym_line(d, w=2.6):
    return f'<path fill="none" stroke="C" stroke-width="{w}" stroke-linecap="round" d="{d}"/>'


@icon("symmetry_vertical", "Vertical")
def _():
    return sym(sym_line("M16 7v18"))


@icon("symmetry_horizontal", "Horizontal")
def _():
    return sym(sym_line("M7 16h18"))


@icon("symmetry_dual_axis", "Dual Axis")
def _():
    return sym(sym_line("M16 7v18M7 16h18"))


@icon("symmetry_diagonal", "Diagonal")
def _():
    return sym(sym_line("M8.5 23.5 23.5 8.5"))


@icon("symmetry_wavy", "Wavy")
def _():
    return sym(sym_line("M16 7c-4 3-4 6 0 9s4 6 0 9", 2.4))


@icon("symmetry_circle", "Circle")
def _():
    return sym(f'<path fill="none" stroke="C" stroke-width="2.4" d="{circle_path(16, 16, 6.5)}"/>',
               )


@icon("symmetry_spiral", "Spiral")
def _():
    pts = []
    for i in range(0, 181):
        th = 2.6 * 2 * math.pi * i / 180
        r = 0.55 + 9.6 * i / 180
        pts.append(f"{16 + r * math.cos(th):.2f} {16 + r * math.sin(th):.2f}")
    return SYM_FRAME + sym_line("M" + "L".join(pts), 2.0)


@icon("symmetry_parallel", "Parallel Lines")
def _():
    return sym(sym_line("M12 7v18M20 7v18"))


@icon("symmetry_radial", "Radial")
def _():
    spokes = "".join(
        f"M16 16L{16 + 10 * math.cos(a):.2f} {16 + 10 * math.sin(a):.2f}"
        for a in (-math.pi / 2 + 2 * math.pi * k / 5 for k in range(5)))
    dots = [(16 + 6.5 * math.cos(a), 16 + 6.5 * math.sin(a))
            for a in (-math.pi / 2 + math.pi / 5 + 2 * math.pi * k / 5 for k in range(5))]
    return SYM_FRAME + sym_line(spokes, 2.0) + "".join(SYM_DOT.format(x=x, y=y) for x, y in dots)


@icon("symmetry_mandala", "Mandala")
def _():
    spokes = "".join(
        f"M16 16L{16 + 10 * math.cos(a):.2f} {16 + 10 * math.sin(a):.2f}"
        for a in (-math.pi / 2 + 2 * math.pi * k / 6 for k in range(6)))
    petals = ""
    for k in range(6):
        a = -math.pi / 2 + math.pi / 6 + 2 * math.pi * k / 6
        for side in (-1, 1):
            b = a + side * 0.28
            petals += SYM_DOT.format(x=round(16 + 7 * math.cos(b), 2), y=round(16 + 7 * math.sin(b), 2)).replace('r="1.9"', 'r="1.3"')
    return SYM_FRAME + sym_line(spokes, 1.6) + petals


@icon("symmetry_path_badge", "Symmetry Path (Paths panel badge)")
def _():
    # a small solid butterfly for the corner of a Paths panel thumbnail
    return ('<path fill="C" d="M15 15C12.5 9 8 4.5 4 5.2 1.8 5.8 2.5 10.5 4.2 13.5c1.1 2 3.1 3 5.3 3.2-2.7.9-4.7 3-4.7 5.6 0 3.1 2.8 4.8 5.1 4.1 2.6-.7 4.1-4.3 5.1-8.2Z'
            'M17 15c2.5-6 7-10.5 11-9.8 2.2.6 1.5 5.3-.2 8.3-1.1 2-3.1 3-5.3 3.2 2.7.9 4.7 3 4.7 5.6 0 3.1-2.8 4.8-5.1 4.1-2.6-.7-4.1-4.3-5.1-8.2Z"/>')

@icon("optionsbar_link", "Link Width and Height")
def _():
    # two chain links on a diagonal
    return ('<path fill="none" stroke="C" stroke-width="2.4" stroke-linecap="round" '
            'd="M13.5 18.5 18.5 13.5M12 15l-3.5 3.5a4.2 4.2 0 0 0 6 6L18 21M20 17l3.5-3.5a4.2 4.2 0 0 0-6-6L14 11"/>')


@icon("shape_path_op_combine", "Combine Shapes")
def _():
    return '<path fill="C" d="M4 4h15v15H4Z"/><path fill="C" d="M13 13h15v15H13Z"/>'


@icon("shape_path_op_subtract", "Subtract Front Shape")
def _():
    return ('<path fill="C" fill-rule="evenodd" d="M4 4h15v9h-6v6H4Z"/>'
            '<path fill="none" stroke="C" stroke-width="1.6" d="M13.8 13.8h13.4v13.4H13.8Z"/>')


@icon("shape_path_op_intersect", "Intersect Shape Areas")
def _():
    return ('<path fill="none" stroke="C" stroke-width="1.6" d="M4.8 4.8h13.4v13.4H4.8ZM13.8 13.8h13.4v13.4H13.8Z"/>'
            '<path fill="C" d="M13 13h6v6h-6Z"/>')


@icon("shape_path_op_exclude", "Exclude Overlapping Shapes")
def _():
    return '<path fill="C" fill-rule="evenodd" d="M4 4h15v9h-6v6H4ZM19 13h9v15H13v-9h6Z"/>'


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
