# Design helper for the Burn icon outline: python3 burn_shape.py > path data, paste into BURN_D in iconset.py
from shapely.geometry import LineString, Point, Polygon
from shapely.ops import unary_union
from shapely import affinity
def path(g):
    polys = g.geoms if hasattr(g,'geoms') else [g]
    d=''
    for p in polys:
        for ring in [p.exterior]+list(p.interiors):
            c=list(ring.coords)[:-1]
            d+='M'+'L'.join(f'{x:.2f} {y:.2f}' for x,y in c)+'Z'
    return d
Q=24
index=LineString([(18,8.6),(11.5,7.6),(6.8,9.8),(4.4,13.6),(4.8,16.8)]).buffer(3.3,quad_segs=Q)
back=affinity.scale(Point(20.5,14.6).buffer(1,quad_segs=Q),9.2,8.6)
knuckles=unary_union([Point(x,y).buffer(3,quad_segs=Q) for x,y in [(15.5,8.4),(19.8,7.4),(24.2,8.8)]])
wrist=Polygon([(23,18),(28.6,12.5),(30.6,24.6),(25,22.6)])
thumb=LineString([(21,21.4),(15.6,23.2),(11.4,22.4)]).buffer(2.5,quad_segs=Q)
fill=Polygon([(7,11),(15,9),(16,21),(9,21)])
hand=unary_union([index,back,knuckles,wrist,thumb,fill]).buffer(1.4,quad_segs=Q).buffer(-1.4,quad_segs=Q).buffer(-.4,quad_segs=Q).buffer(.4,quad_segs=Q)
hole=Point(11.4,15.6).buffer(3.1,quad_segs=Q)
gap=LineString([(10.4,17.6),(6.6,22.6)]).buffer(1.0,quad_segs=Q)
g=hand.difference(unary_union([hole,gap])).simplify(0.02)
print(path(g))
