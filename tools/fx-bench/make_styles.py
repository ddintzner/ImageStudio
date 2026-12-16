# SPDX-License-Identifier: GPL-3.0-or-later
# Writes the speed test's photo layer styles as ASL XML files for fx_bench:
# base.xml (PHOTO_STYLE) and one file per edit step (same values as
# tools/perf-test/imagestudio_perftest/perftest.py).
import os
import sys
import types

HERE = os.path.dirname(os.path.abspath(__file__))
# testdoc.py imports krita/PyQt only for building documents; stub them
for name in ("krita", "PyQt6", "PyQt6.QtCore", "PyQt5", "PyQt5.QtCore"):
    mod = types.ModuleType(name)
    mod.Krita = mod.Selection = mod.QByteArray = object
    sys.modules[name] = mod
sys.path.insert(0, os.path.join(HERE, "..", "perf-test", "imagestudio_perftest"))
import testdoc  # noqa: E402

PHOTO_STYLE = {"distance": 60, "size": 120, "opacity": 75, "spread": 15, "stroke": 24,
               "inner_distance": 30, "inner_size": 60, "glow_size": 120, "glow_spread": 10,
               "bevel_size": 60, "bevel_soften": 4}
EDITS = {"ds_opacity": ("opacity", 35), "ds_distance": ("distance", 200), "ds_size": ("size", 300),
         "ds_spread": ("spread", 40), "stroke_size": ("stroke", 60)}


def style(**changes):
    v = dict(PHOTO_STYLE)
    v.update(changes)
    return testdoc.style_xml("fx", [
        testdoc.drop_shadow(v["distance"], v["size"], v["opacity"], v["spread"]),
        testdoc.inner_shadow(v["inner_distance"], v["inner_size"]),
        testdoc.outer_glow(v["glow_size"], v["glow_spread"]),
        testdoc.stroke(v["stroke"]),
        testdoc.bevel(v["bevel_size"], v["bevel_soften"])])


out = sys.argv[1] if len(sys.argv) > 1 else "."
os.makedirs(out, exist_ok=True)
with open(os.path.join(out, "base.xml"), "w") as f:
    f.write(style())
for name, (key, value) in EDITS.items():
    with open(os.path.join(out, name + ".xml"), "w") as f:
        f.write(style(**{key: value}))
print("styles written to", out)
