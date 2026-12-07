# SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds the large test document for the CI speed test: about the size of the
# documents Dk works on (7000 x 1700, 14 layers) with layer styles, a group
# and adjustment layers on top.

import os
import random

try:
    from PyQt6.QtCore import QByteArray
except ImportError:
    from PyQt5.QtCore import QByteArray

from krita import Krita, Selection

WIDTH = int(os.environ.get("IMAGESTUDIO_PERFTEST_WIDTH", "7000"))
HEIGHT = int(os.environ.get("IMAGESTUDIO_PERFTEST_HEIGHT", "1700"))


# --- layer styles, written in the PSD-style XML that Node.setLayerStyleFromAsl reads

def _bool(key, value):
    return '<node key="%s" type="Boolean" value="%d"/>' % (key, 1 if value else 0)


def _unit(key, unit, value):
    return '<node key="%s" type="UnitFloat" unit="%s" value="%g"/>' % (key, unit, value)


def _enum(key, type_id, value):
    return '<node key="%s" type="Enum" typeId="%s" value="%s"/>' % (key, type_id, value)


def _color(key, rgb):
    r, g, b = rgb
    return ('<node key="%s" type="Descriptor" name="" classId="RGBC">'
            '<node key="Rd  " type="Double" value="%g"/>'
            '<node key="Grn " type="Double" value="%g"/>'
            '<node key="Bl  " type="Double" value="%g"/>'
            '</node>') % (key, r, g, b)


def _effect(key, body):
    return '<node key="%s" type="Descriptor" name="" classId="%s">%s%s%s</node>' % (
        key, key, _bool("enab", True), _bool("present", True), "".join(body))


def drop_shadow(distance=20, size=30, opacity=75, spread=0):
    return _effect("DrSh", [
        _enum("Md  ", "BlnM", "Mltp"), _color("Clr ", (0, 0, 0)),
        _unit("Opct", "#Prc", opacity), _bool("uglg", False), _unit("lagl", "#Ang", 120),
        _unit("Dstn", "#Pxl", distance), _unit("Ckmt", "#Pxl", spread),
        _unit("blur", "#Pxl", size), _unit("Nose", "#Prc", 0), _bool("AntA", False),
        _bool("layerConceals", True)])


def inner_shadow(distance=10, size=20):
    return _effect("IrSh", [
        _enum("Md  ", "BlnM", "Mltp"), _color("Clr ", (0, 0, 0)),
        _unit("Opct", "#Prc", 60), _bool("uglg", False), _unit("lagl", "#Ang", 120),
        _unit("Dstn", "#Pxl", distance), _unit("Ckmt", "#Pxl", 0),
        _unit("blur", "#Pxl", size), _unit("Nose", "#Prc", 0)])


def outer_glow(size=40, spread=0):
    return _effect("OrGl", [
        _enum("Md  ", "BlnM", "Scrn"), _color("Clr ", (255, 255, 190)),
        _unit("Opct", "#Prc", 75), _enum("GlwT", "BETE", "SfBL"),
        _unit("Ckmt", "#Pxl", spread), _unit("blur", "#Pxl", size),
        _unit("Nose", "#Prc", 0), _unit("Inpr", "#Prc", 50)])


def stroke(size=6):
    return _effect("FrFX", [
        _enum("Md  ", "BlnM", "Nrml"), _unit("Opct", "#Prc", 100),
        _unit("Sz  ", "#Pxl", size), _enum("Styl", "FStl", "OutF"),
        _enum("PntT", "FrFl", "SClr"), _color("Clr ", (200, 30, 30))])


def bevel(size=15, soften=0):
    return _effect("ebbl", [
        _enum("hglM", "BlnM", "Scrn"), _color("hglC", (255, 255, 255)), _unit("hglO", "#Prc", 75),
        _enum("sdwM", "BlnM", "Mltp"), _color("sdwC", (0, 0, 0)), _unit("sdwO", "#Prc", 75),
        _enum("bvlT", "bvlT", "SfBL"), _enum("bvlS", "BESl", "InrB"),
        _bool("uglg", False), _unit("lagl", "#Ang", 120), _unit("Lald", "#Ang", 30),
        _unit("srgR", "#Prc", 100), _unit("blur", "#Pxl", size),
        _enum("bvlD", "BESs", "In  "), _unit("Sftn", "#Pxl", soften)])


def style_xml(name, effects, enabled=True):
    return ('<asl><node type="Descriptor" name="" classId="null">'
            '<node key="Nm  " type="Text" value="%s"/>'
            '<node key="Idnt" type="Text" value=""/>'
            '%s%s%s</node></asl>') % (
        name, _unit("Scl ", "#Prc", 100), _bool("masterFXSwitch", enabled), "".join(effects))


# --- pixels

def _noise_block(w, h, rgb, rnd):
    """Opaque block: a flat colour with noise, like a photo cut-out (BGRA)."""
    tile_w, tile_h = 256, 64
    r0, g0, b0 = rgb
    rows = []
    for _ in range(tile_h):
        row = bytearray()
        for _ in range(tile_w):
            n = rnd.randint(-40, 40)
            row += bytes((min(255, max(0, b0 + n)), min(255, max(0, g0 + n)),
                          min(255, max(0, r0 + n)), 255))
        rows.append(bytes(row * (w // tile_w + 1))[:w * 4])
    return QByteArray(b"".join(rows[y % tile_h] for y in range(h)))


def _gradient(w, h):
    row = bytearray()
    for x in range(w):
        v = int(255 * x / max(1, w - 1))
        row += bytes((v, 128, 255 - v, 255))
    return QByteArray(bytes(row) * h)


class Lcg:
    """Tiny random generator that photoshop/speed-test.jsx repeats exactly,
    so both apps get the same shapes in the same places."""
    def __init__(self, seed):
        self.state = seed

    def randint(self, lo, hi):
        self.state = (self.state * 1103515245 + 12345) % 2147483648
        return lo + self.state % (hi - lo + 1)


def _paint_shapes(node, rnd, noise, count, max_w, max_h):
    for _ in range(count):
        w = rnd.randint(max_w // 3, max_w)
        h = rnd.randint(max_h // 3, max_h)
        x = rnd.randint(0, max(0, WIDTH - w))
        y = rnd.randint(0, max(0, HEIGHT - h))
        rgb = (rnd.randint(0, 255), rnd.randint(0, 255), rnd.randint(0, 255))
        node.setPixelData(_noise_block(w, h, rgb, noise), x, y, w, h)


def build(path, log):
    """Create the test document, save it to path and close it.

    Returns a description of the layer stack for the results file."""
    app = Krita.instance()
    rnd = Lcg(1234)
    noise = random.Random(99)
    doc = app.createDocument(WIDTH, HEIGHT, "speed-test", "RGBA", "U8", "", 300.0)
    root = doc.rootNode()
    layers = []

    # Krita's new document already has one paint layer: reuse it as Background
    background = root.childNodes()[0] if root.childNodes() else doc.createNode("Background", "paintLayer")
    if not root.childNodes():
        root.addChildNode(background, None)
    background.setName("Background")
    background.setPixelData(_gradient(WIDTH, HEIGHT), 0, 0, WIDTH, HEIGHT)
    layers.append(("Background", "paint", ""))

    styles = {
        "Layer 1": [drop_shadow()],
        "Layer 2": [stroke(), outer_glow()],
        "Layer 3": [bevel(), inner_shadow()],
        "Layer 4": [drop_shadow(), stroke()],
        "Layer 5": [drop_shadow(), inner_shadow(), outer_glow(), stroke(), bevel()],
    }

    above = background
    for i in range(1, 8):
        name = "Layer %d" % i
        node = doc.createNode(name, "paintLayer")
        root.addChildNode(node, above)
        above = node
        if i == 7:
            # one large half-transparent layer over the whole canvas
            node.setPixelData(_gradient(WIDTH, HEIGHT), 0, 0, WIDTH, HEIGHT)
            node.setOpacity(128)
        else:
            _paint_shapes(node, rnd, noise, 3, 1600, 900)
        if name in styles:
            if not node.setLayerStyleFromAsl(style_xml(name, styles[name])):
                raise RuntimeError("could not set the layer style of " + name)
        layers.append((name, "paint", "%d effects" % len(styles.get(name, []))))

    group = doc.createGroupLayer("Group 1")
    root.addChildNode(group, above)
    above = group
    inner_above = None
    for name in ("Group Layer A", "Group Layer B"):
        node = doc.createNode(name, "paintLayer")
        group.addChildNode(node, inner_above)
        inner_above = node
        _paint_shapes(node, rnd, noise, 2, 1400, 800)
        layers.append((name, "paint", "in group"))
    if not group.setLayerStyleFromAsl(style_xml("Group 1", [drop_shadow(15, 25)])):
        raise RuntimeError("could not set the layer style of the group")
    layers.append(("Group 1", "group", "1 effect"))

    for name, filter_id in (("Curves 1", "perchannel"), ("Hue/Saturation 1", "hsvadjustment"),
                            ("Levels 1", "levels")):
        f = app.filter(filter_id)
        if f is None:
            raise RuntimeError("filter %s is missing" % filter_id)
        node = doc.createFilterLayer(name, f, Selection())
        root.addChildNode(node, above)
        above = node
        layers.append((name, "adjustment", filter_id))

    doc.waitForDone()
    log("test document built: %dx%d, %d layers" % (WIDTH, HEIGHT, len(layers)))
    doc.setBatchmode(True)
    ok = doc.saveAs(path)
    doc.waitForDone()
    doc.setBatchmode(False)
    if not ok:
        raise RuntimeError("could not save the test document to " + path)
    doc.close()
    return [{"name": n, "type": t, "note": note} for n, t, note in layers]
