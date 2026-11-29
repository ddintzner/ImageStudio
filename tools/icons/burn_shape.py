# Design helper for the Burn icon outline (needs shapely, svgpathtools): writes A.txt/B.txt path data; A is pasted into BURN_D in iconset.py
import math
from shapely.geometry import LineString, Point, Polygon
from shapely.ops import unary_union
from svgpathtools import parse_path
Q=24
def path(g):
    polys = g.geoms if hasattr(g,'geoms') else [g]
    d=''
    for p in polys:
        for ring in [p.exterior]+list(p.interiors):
            c=list(ring.coords)[:-1]
            d+='M'+'L'.join(f'{x:.2f} {y:.2f}' for x,y in c)+'Z'
    return d
def poly(dstr):
    p=parse_path(dstr); return Polygon([(p.point(t/400).real,p.point(t/400).imag) for t in range(400)]).buffer(0)
# A: the v6 silhouette (soft profile, knuckles) with only a thin slit at the fingertip
v6=("M3 16c0-4.5 3-7.8 7-8.4 1.6-1.4 4-1.6 5.8-.6 1.8-1 4.4-.8 6 .8"
    "3.2.8 5.7 3.7 6.8 6.8l1.4 7.9c-3-1.9-6.5-2.7-9.5-2.1-2.5 2.6-5.5 4-9 4-5 0-8.5-3.4-8.5-8.4Z")
A=poly(v6).difference(unary_union([Point(10.5,15.8).buffer(3.3,quad_segs=Q),
    LineString([(10.5,16.4),(1,17.8)]).buffer(.85)]))
# round the fingertip and thumb tip where they come together (and every other corner)
A=A.buffer(-1.1,quad_segs=Q).buffer(1.1,quad_segs=Q).simplify(.02)
# B: same idea, rounder front and a visible thumb lobe under the hole
front=Point(11,15).buffer(8.2,quad_segs=Q)
back=Polygon([(11,6.8),(19,6.4),(25,8.6),(29,12),(30.6,24.6),(26,22.6),(20,22.4),(15,24.6),(11,23)])
thumb=LineString([(19,22.6),(13,23.4),(8,21.4)]).buffer(2.6,quad_segs=Q)
knk=unary_union([Point(x,y).buffer(2.6,quad_segs=Q) for x,y in [(15,8.2),(19.4,7.6),(23.6,9)]])
B=unary_union([front,back,thumb,knk]).buffer(1,quad_segs=Q).buffer(-1,quad_segs=Q)
B=B.difference(unary_union([Point(10.6,15.6).buffer(3.1,quad_segs=Q),
    LineString([(10.6,16.4),(1.5,18.4)]).buffer(.7)])).simplify(.02)
open('A.txt','w').write(path(A)); open('B.txt','w').write(path(B))
# C: line drawing
C=('<g fill="none" stroke="C" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">'
   '<path d="M29.5 12C27 8 23.5 6.2 19.5 6.6 17 5.4 13.5 5.4 11 6.8 6.6 7.2 3.4 10.8 3.6 15.2c.1 2 1.2 3.4 3 3.6 1.4.2 2.4-.6 2.6-1.8"/>'
   '<path d="M9.4 17c-1.8-.2-3-1.6-2.8-3.4.2-2.4 2.4-4 5-3.6 2.8.4 4.2 3 3.4 5.6"/>'
   '<path d="M15.2 9.8c1.6.6 2.8 2 3.2 3.8"/>'
   '<path d="M6.6 20.6c1.4 2.8 4.4 4.6 8 4.4 2.6-.2 4.6-1.4 6.4-2.6 2.6-.6 5.4-.4 8.6 1"/>'
   '<path d="M6.6 20.6c.6-.8 2-1 3.6-.6 2.4.6 4.6.8 6.6 0"/>'
   '<path d="M29.5 12l.6 12"/></g>')
open('C.txt','w').write(C)
