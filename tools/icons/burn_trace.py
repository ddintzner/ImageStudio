# Fits smooth curves to the burn_shape.py outline (needs potracer, Pillow, numpy)
import re, numpy as np, potrace
from PIL import Image, ImageDraw
d=open('A.txt').read()
S=32  # px per unit
im=Image.new('L',(32*S,32*S),0); dr=ImageDraw.Draw(im)
rings=[[(float(x)*S,float(y)*S) for x,y in re.findall(r'([\d.]+) ([\d.]+)',r)] for r in d.split('Z') if r.strip()]
# exterior first then holes (shapely order); fill outer, punch holes
dr.polygon(rings[0],fill=255)
for r in rings[1:]: dr.polygon(r,fill=0)
bm=potrace.Bitmap(np.array(im)>127)
pl=bm.trace(turdsize=50,alphamax=1.2,opticurve=True,opttolerance=1.0)
f=lambda p:f'{p.x/S:.2f} {p.y/S:.2f}'
out='';n=0
for c in list(pl)[1:]:
    out+='M'+f(c.start_point)
    for seg in c.segments:
        n+=1
        if seg.is_corner: out+='L'+f(seg.c)+'L'+f(seg.end_point)
        else: out+='C'+f(seg.c1)+' '+f(seg.c2)+' '+f(seg.end_point)
    out+='Z'
print(n); open('A_curves.txt','w').write(out)
