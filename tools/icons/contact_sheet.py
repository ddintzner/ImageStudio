#!/usr/bin/env python3
"""Write an HTML contact sheet of the icon set (light and dark themes).

Usage: python3 contact_sheet.py <out.html>
"""
import base64
import html
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import iconset  # noqa: E402


def uri(svg):
    return "data:image/svg+xml;base64," + base64.b64encode(svg.encode()).decode()


def panel(title, bg, fg, color):
    cells = []
    for name, (label, body) in iconset.ICONS.items():
        svg = uri(iconset.render(body, color))
        cells.append(
            f'<div class="cell"><div class="sizes">'
            f'<img src="{svg}" width="16" height="16">'
            f'<img src="{svg}" width="24" height="24">'
            f'<img src="{svg}" width="48" height="48"></div>'
            f'<div class="lbl">{html.escape(label)}</div></div>')
    return (f'<section style="background:{bg};color:{fg}"><h2>{title}</h2>'
            f'<div class="grid">{"".join(cells)}</div></section>')


def main(out):
    page = f"""<!doctype html><meta charset="utf-8"><style>
body{{margin:0;font:12px/1.3 Segoe UI,Arial,sans-serif}}
section{{padding:16px 20px 20px}} h2{{margin:0 0 12px;font-size:15px;font-weight:600}}
.grid{{display:grid;grid-template-columns:repeat(7,1fr);gap:10px 8px}}
.cell{{display:flex;flex-direction:column;align-items:center}}
.sizes{{display:flex;align-items:end;gap:10px;height:52px}}
.lbl{{margin-top:4px;text-align:center;opacity:.8}}
</style>
{panel("Dark theme", "#323232", "#ddd", iconset.LIGHT)}
{panel("Light theme", "#f0f0f0", "#222", iconset.DARK)}
"""
    with open(out, "w") as f:
        f.write(page)


if __name__ == "__main__":
    main(sys.argv[1])
