# Design helper for the Burn icon outline (needs shapely):
#   python3 burn_shape.py   -> path data; paste it into BURN_D in iconset.py
from shapely.geometry import LineString, Point, Polygon
from shapely.ops import unary_union

Q = 24


def path(g):
    polys = g.geoms if hasattr(g, "geoms") else [g]
    d = ""
    for p in polys:
        for ring in [p.exterior] + list(p.interiors):
            c = list(ring.coords)[:-1]
            d += "M" + "L".join(f"{x:.2f} {y:.2f}" for x, y in c) + "Z"
    return d


fingers = Point(11, 15).buffer(8.4, quad_segs=Q)            # curled fingers, front
body = Polygon([(12, 7), (20, 8.4), (26, 10.8), (30.8, 12.6), (28.4, 17.6),
                (30.8, 23.4), (24, 22.2), (17, 23.6), (12, 23)])  # back of hand, wrist
thumb = Point(12.4, 20.4).buffer(4, quad_segs=Q)             # thumb lobe underneath
hand = unary_union([fingers, body, thumb])
hand = hand.buffer(1.2, quad_segs=Q).buffer(-1.2, quad_segs=Q)
hole = Point(10, 15.4).buffer(2.8, quad_segs=Q)
gap = LineString([(10, 15.4), (4.6, 20.6)]).buffer(.8, quad_segs=Q)  # fingertip and thumb don't meet
print(path(hand.difference(unary_union([hole, gap])).simplify(.02)))
