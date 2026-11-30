#!/usr/bin/env python3
#
#  SPDX-FileCopyrightText: 2026 ImageStudio contributors
#
#  SPDX-License-Identifier: GPL-2.0-or-later
#
# Writes abr_dynamics_test.abr: a small Photoshop CC style (version 10)
# brush file that exercises the brush tip formats and every dynamics panel
# the importer translates. All data is synthetic.
#
#   python3 make_abr_dynamics_test.py abr_dynamics_test.abr

import struct
import sys

TIP_8BIT = '11111111-2222-3333-4444-555555555555'
TIP_16BIT = '66666666-7777-8888-9999-000000000000'
PATTERN = 'aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee'


def u8(v): return struct.pack('>B', v)
def u16(v): return struct.pack('>H', v)
def u32(v): return struct.pack('>I', v)
def i32(v): return struct.pack('>i', v)
def f64(v): return struct.pack('>d', v)


def pad4(data):
    return data + b'\0' * (-len(data) % 4)


def key(k):
    k = k.encode('latin1')
    return u32(0) + k if len(k) == 4 else u32(len(k)) + k


def ustr(s):
    return u32(len(s) + 1) + s.encode('utf-16-be') + b'\0\0'


# descriptor values -------------------------------------------------------

class UntF:
    def __init__(self, unit, value): self.unit, self.value = unit, value

class Enum:
    def __init__(self, typ, value): self.typ, self.value = typ, value

class Obj:
    def __init__(self, cls, items): self.cls, self.items = cls, items


def pct(v): return UntF('#Prc', v)
def px(v): return UntF('#Pxl', v)
def ang(v): return UntF('#Ang', v)


def item(v):
    if isinstance(v, bool):
        return b'bool' + u8(1 if v else 0)
    if isinstance(v, int):
        return b'long' + i32(v)
    if isinstance(v, float):
        return b'doub' + f64(v)
    if isinstance(v, str):
        return b'TEXT' + ustr(v)
    if isinstance(v, UntF):
        return b'UntF' + v.unit.encode('latin1') + f64(v.value)
    if isinstance(v, Enum):
        return b'enum' + key(v.typ) + key(v.value)
    if isinstance(v, Obj):
        return b'Objc' + descriptor(v)
    if isinstance(v, list):
        return b'VlLs' + u32(len(v)) + b''.join(item(x) for x in v)
    raise TypeError(v)


def descriptor(obj):
    out = ustr('') + key(obj.cls) + u32(len(obj.items))
    for k, v in obj.items:
        out += key(k) + item(v)
    return out


def dyn(control=0, jitter=0.0, minimum=0.0, steps=25):
    return Obj('brVr', [('bVTy', control), ('fStp', steps), ('jitter', pct(jitter)), ('Mnm ', pct(minimum))])


def sampled(sample_id, diameter, spacing=25.0, angle=0.0, roundness=100.0, flip_y=False):
    return Obj('sampledBrush', [
        ('Dmtr', px(diameter)), ('Angl', ang(angle)), ('Rndn', pct(roundness)),
        ('Nm  ', 'tip'), ('Spcn', pct(spacing)), ('Intr', True),
        ('flipX', False), ('flipY', flip_y), ('sampledData', sample_id)])


def computed(diameter, hardness, spacing=25.0, angle=0.0, roundness=100.0):
    return Obj('computedBrush', [
        ('Dmtr', px(diameter)), ('Hrdn', pct(hardness)), ('Angl', ang(angle)),
        ('Rndn', pct(roundness)), ('Spcn', pct(spacing)), ('Intr', True),
        ('flipX', False), ('flipY', False)])


def preset(name, tip, **extra):
    items = [('Nm  ', name), ('Brsh', tip)]
    defaults = {
        'useTipDynamics': False, 'useScatter': False, 'useTexture': False,
        'usePaintDynamics': False, 'useColorDynamics': False,
        'Wtdg': False, 'Nose': False, 'Rpt ': False,
    }
    defaults.update(extra)
    items += [(k, v) for k, v in defaults.items()]
    if 'dualBrush' not in extra:
        items.append(('dualBrush', Obj('dualBrush', [('useDualBrush', False)])))
    return Obj('brushPreset', items)


PRESETS = [
    # 1: a plain computed round brush
    preset('Soft Round 40', computed(40.0, 0.0)),

    # 2: Shape Dynamics with pen pressure, angle direction + jitter, roundness jitter,
    #    flip X jitter on a tip that is flipped vertically
    preset('Shape Dynamics', sampled(TIP_8BIT, 60.0, spacing=10.0, angle=30.0, roundness=50.0, flip_y=True),
           useTipDynamics=True,
           szVr=dyn(control=2, jitter=20.0), minimumDiameter=pct(25.0), tiltScale=pct(200.0),
           angleDynamics=dyn(control=6, jitter=10.0),
           roundnessDynamics=dyn(jitter=50.0), minimumRoundness=pct(30.0),
           flipX=True, flipY=False, brushProjection=False),

    # 3: Scattering with Count + Transfer + Build-up + Wet Edges + Noise
    #    + Brush Pose + tool options
    preset('Scatter Transfer', sampled(TIP_16BIT, 30.0, spacing=50.0),
           useScatter=True, bothAxes=False, scatterDynamics=dyn(control=2, jitter=200.0),
           **{'Cnt ': 4.0}, countDynamics=dyn(jitter=50.0), Nose=True,
           useBrushPose=True, brushPoseTiltX=50, brushPoseTiltY=-25, brushPoseAngle=90,
           brushPosePressure=pct(40.0), overridePoseTiltX=True, overridePoseTiltY=False,
           overridePoseAngle=False, overridePosePressure=True,
           usePaintDynamics=True, opVr=dyn(control=2, minimum=10.0), prVr=dyn(jitter=40.0),
           Wtdg=True, **{'Rpt ': True},
           toolOptions=Obj('PbTl', [('brushPreset', True), ('flow', 60), ('Opct', 80),
                                    ('Md  ', Enum('BlnM', 'Mltp')), ('smoothing', False),
                                    ('usePressureOverridesSize', False),
                                    ('usePressureOverridesOpacity', False)])),

    # 4: Dual Brush + Color Dynamics + Texture + fade
    preset('Dual Color Texture', computed(50.0, 100.0),
           useTipDynamics=True, szVr=dyn(control=1, steps=40), minimumDiameter=pct(10.0),
           angleDynamics=dyn(), roundnessDynamics=dyn(), minimumRoundness=pct(25.0),
           flipX=False, flipY=False,
           dualBrush=Obj('dualBrush', [
               ('useDualBrush', True), ('Flip', True), ('Brsh', sampled(TIP_8BIT, 25.0, spacing=30.0)),
               ('BlnM', Enum('BlnM', 'CBrn')), ('useScatter', True), ('Spcn', pct(30.0)),
               ('Cnt ', 1.0), ('bothAxes', True), ('countDynamics', dyn()),
               ('scatterDynamics', dyn(jitter=100.0))]),
           useColorDynamics=True, clVr=dyn(jitter=50.0),
           **{'H   ': pct(20.0)}, Strt=pct(10.0), Brgh=pct(30.0), purity=pct(-20.0),
           colorDynamicsPerTip=False,
           useTexture=True, TxtC=True, textureBlendMode=Enum('BlnM', 'linearHeight'),
           textureDepth=pct(70.0), minimumDepth=pct(20.0), textureDepthDynamics=dyn(control=2),
           Txtr=Obj('Ptrn', [('Nm  ', 'Test Grain'), ('Idnt', PATTERN)]),
           textureScale=pct(50.0), InvT=True, protectTexture=False,
           textureBrightness=30, textureContrast=50),

    # 5: a tip that is not in the file
    preset('Missing Tip', sampled('ffffffff-0000-0000-0000-000000000000', 20.0)),
]


def packbits_row(row):
    # simple literal-only packing, valid PackBits
    out = b''
    for i in range(0, len(row), 128):
        chunk = row[i:i + 128]
        out += u8(len(chunk) - 1) + chunk
    return out


def sample(sample_id, width, height, depth, rle):
    rows = []
    for y in range(height):
        row = b''
        for x in range(width):
            v = (x * 255 // max(1, width - 1)) if y % 2 == 0 else 255 - (x * 255 // max(1, width - 1))
            row += u8(v) if depth == 8 else u16(v * 32768 // 255)
        rows.append(row)

    if rle:
        packed = [packbits_row(r) for r in rows]
        data = b''.join(u16(len(p)) for p in packed) + b''.join(packed)
    else:
        data = b''.join(rows)

    body = u8(len(sample_id)) + sample_id.encode('latin1')
    body += b'\0' * 264  # subversion 2: unknown bytes
    body += i32(0) + i32(0) + i32(height) + i32(width)
    body += u16(depth) + u8(1 if rle else 0) + data
    return u32(len(body)) + pad4(body)


def pattern(pattern_id, name, width, height):
    pixels = bytes(((x // 2 + y // 2) % 2) * 200 + 30 for y in range(height) for x in range(width))
    plane = u32(8) + i32(0) + i32(0) + i32(height) + i32(width) + u16(8) + u8(0) + pixels
    va = i32(0) + i32(0) + i32(height) + i32(width) + u32(24)
    va += u32(1) + u32(len(plane)) + plane
    va_list = u32(3) + u32(len(va)) + va

    body = u32(1) + u32(1)  # version, grayscale mode
    body += u16(height) + u16(width)
    body += ustr(name)
    body += u8(len(pattern_id)) + pattern_id.encode('latin1')
    body += va_list
    return u32(len(body)) + pad4(body)


def section(tag, data):
    return pad4(b'8BIM' + tag + u32(len(data)) + data)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else 'abr_dynamics_test.abr'

    samp = sample(TIP_8BIT, 16, 12, 8, rle=False) + sample(TIP_16BIT, 10, 10, 16, rle=True)
    patt = pattern(PATTERN, 'Test Grain', 8, 8)
    desc = u32(16) + descriptor(Obj('null', [('Brsh', PRESETS)]))

    data = u16(10) + u16(2)
    data += section(b'samp', samp) + section(b'patt', patt) + section(b'desc', desc)

    with open(out, 'wb') as f:
        f.write(data)


if __name__ == '__main__':
    main()
