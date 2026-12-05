#!/usr/bin/env python3
"""Builds ImageStudio's default brush set (General / Dry Media / Wet Media /
Special Effects) as .kpp presets plus one .tag file per group.

Each preset starts from a preset of the Krita 4 default bundle shipped in
krita/data/bundles (its tips and textures come from that bundle) and gets an
ImageStudio name and the tweaks listed below.

usage: make_default_brushes.py <repo root>
"""
import io, os, re, struct, sys, zipfile, zlib

ROOT = sys.argv[1] if len(sys.argv) > 1 else '.'
BUNDLE = os.path.join(ROOT, 'krita/data/bundles/Krita_4_Default_Resources.bundle')
OUT = os.path.join(ROOT, 'krita/data/paintoppresets')

ROUND = 'b)_Basic-5_Size_default.kpp'

def round_tip(diameter, hard):
    fade = '1' if hard else '0'
    return ('<Brush useAutoSpacing="0" angle="0" spacing="0.25" density="1" BrushVersion="2" '
            'type="auto_brush" randomness="0" autoSpacingCoeff="1"> <MaskGenerator spikes="2" '
            'hfade="%s" ratio="1" diameter="%d" id="default" type="circle" antialiasEdges="1" vfade="%s"/> </Brush> '
            % (fade, diameter, fade))

def general(hard, size_pressure, opacity_pressure, diameter=30):
    return {
        'brush_definition': round_tip(diameter, hard),
        'PressureSize': 'true' if size_pressure else 'false',
        'SizeUseCurve': 'true' if size_pressure else 'false',
        'SizeSensor': '<!DOCTYPE params> <params id="pressure"> <curve>0,0;1,1;</curve> </params> ',
        'OpacityUseCurve': 'true' if opacity_pressure else 'false',
        'OpacitySensor': '<!DOCTYPE params> <params id="pressure"> <curve>0,0;1,1;</curve> </params> ',
        'FlowUseCurve': 'false',
        'KisPrecisionOption/AutoPrecisionEnabled': 'false',
    }

# (group, ImageStudio name, Krita source preset, tweaks)
SET = [
    ('General Brushes', 'Soft Round', ROUND, general(False, False, False)),
    ('General Brushes', 'Hard Round', ROUND, general(True, False, False)),
    ('General Brushes', 'Soft Round Pressure Size', ROUND, general(False, True, False)),
    ('General Brushes', 'Soft Round Pressure Opacity', ROUND, general(False, False, True)),
    ('General Brushes', 'Hard Round Pressure Size', ROUND, general(True, True, False)),
    ('General Brushes', 'Hard Round Pressure Opacity', ROUND, general(True, False, True)),

    ('Dry Media Brushes', 'Hard Pencil', 'c)_Pencil-1_Hard.kpp', {}),
    ('Dry Media Brushes', 'Soft Pencil', 'c)_Pencil-4_Soft.kpp', {}),
    ('Dry Media Brushes', 'Shading Pencil', 'c)_Pencil-6_Quick_Shade.kpp', {}),
    ('Dry Media Brushes', 'Charcoal Pencil', 'h)_Charcoal_Pencil_Medium.kpp', {}),
    ('Dry Media Brushes', 'Soft Charcoal', 'f)_Charcoal_Rock_Soft.kpp', {}),
    ('Dry Media Brushes', 'Grainy Chalk', 'h)_Chalk_Grainy.kpp', {}),
    ('Dry Media Brushes', 'Soft Pastel', 'h)_Chalk_Soft.kpp', {}),
    ('Dry Media Brushes', 'Dry Marker', 'e)_Marker_Dry.kpp', {}),

    ('Wet Media Brushes', 'Fine Ink Pen', 'd)_Ink-2_Fineliner.kpp', {}),
    ('Wet Media Brushes', 'Nib Pen', 'd)_Ink-3_Gpen.kpp', {}),
    ('Wet Media Brushes', 'Rough Brush Pen', 'd)_Ink-7_Brush_Rough.kpp', {}),
    ('Wet Media Brushes', 'Watercolor Wash', 'j)_Watercolor_Texture.kpp', {}),
    ('Wet Media Brushes', 'Soft Watercolor', 'j)_Waterpaint_Soft_Edges.kpp', {}),
    ('Wet Media Brushes', 'Flat Bristle', 'f)_Bristles-5_Flat.kpp', {}),
    ('Wet Media Brushes', 'Wet Paint', 'i)_Wet_Paint.kpp', {}),
    ('Wet Media Brushes', 'Palette Knife', 'i)_Wet_Knife.kpp', {}),

    ('Special Effects Brushes', 'Spray', 'y)_Texture_Spray.kpp', {}),
    ('Special Effects Brushes', 'Spatter', 'y)_Texture_Splat.kpp', {}),
    ('Special Effects Brushes', 'Large Spatter', 'y)_Texture_Large_Splat.kpp', {}),
    ('Special Effects Brushes', 'Grass', 'z)_Stamp_Grass.kpp', {}),
    ('Special Effects Brushes', 'Scattered Leaves', 'z)_Stamp_Leaves.kpp', {}),
    ('Special Effects Brushes', 'Sparkles', 'z)_Stamp_Sparkles.kpp', {}),
    ('Special Effects Brushes', 'Bokeh Dots', 'z)_Stamp_Bokeh.kpp', {}),
    ('Special Effects Brushes', 'Snow', 'y)_Texture_Snow_Pile.kpp', {}),
]

ENGINES = {'paintbrush', 'colorsmudge'}

def chunks(data):
    i = 8
    while i < len(data):
        n, = struct.unpack('>I', data[i:i + 4])
        yield data[i + 4:i + 8], data[i + 8:i + 8 + n]
        i += 12 + n

def chunk(kind, body):
    return struct.pack('>I', len(body)) + kind + body + struct.pack('>I', zlib.crc32(kind + body) & 0xffffffff)

def set_param(xml, key, value):
    pat = re.compile(r'(<param name="%s" type="string"><!\[CDATA\[).*?(\]\]></param>)' % re.escape(key), re.S)
    if pat.search(xml):
        return pat.sub(lambda m: m.group(1) + value + m.group(2), xml, count=1)
    return xml.replace('</Preset>', '<param name="%s" type="string"><![CDATA[%s]]></param> </Preset>' % (key, value), 1)

def build(src_bytes, name, tweaks):
    out = src_bytes[:8]
    engine = None
    for kind, body in chunks(src_bytes):
        if kind in (b'zTXt', b'tEXt') and body.split(b'\0', 1)[0] == b'preset':
            key, rest = body.split(b'\0', 1)
            xml = (zlib.decompress(rest[1:]) if kind == b'zTXt' else rest).decode('utf-8')
            engine = re.search(r'paintopid="(\w+)"', xml).group(1)
            xml = re.sub(r'(<Preset[^>]*\bname=")[^"]*(")', lambda m: m.group(1) + name + m.group(2), xml, count=1)
            # attributes may come in either order
            for k, v in tweaks.items():
                xml = set_param(xml, k, v)
            body = b'preset\0\0' + zlib.compress(xml.encode('utf-8'), 9)
            kind = b'zTXt'
        out += chunk(kind, body)
    return out, engine

def tag_file(group, files):
    return ('[Desktop Entry]\nType=Tag\nResourceType=paintoppreset\nName=%s\nComment=%s\nURL=%s\n'
            'Default Resources=%s\n' % (group, group, group, ','.join(files)))

def main():
    z = zipfile.ZipFile(BUNDLE)
    groups = {}
    for group, name, src, tweaks in SET:
        data, engine = build(z.read('paintoppresets/' + src), name.replace(' ', '_'), tweaks)
        assert engine in ENGINES, (name, engine)
        fname = 'is_' + name.replace(' ', '_') + '.kpp'
        open(os.path.join(OUT, fname), 'wb').write(data)
        groups.setdefault(group, []).append(fname)
    for group, files in groups.items():
        open(os.path.join(OUT, group.replace(' ', '_') + '.tag'), 'w').write(tag_file(group, files))
    print('\n'.join('%s: %d' % (g, len(f)) for g, f in groups.items()))

main()
