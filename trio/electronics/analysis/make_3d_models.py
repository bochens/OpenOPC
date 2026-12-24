"""Simple 3D bodies for parts that KiCad has no model for. Outer sizes from the makers' drawings where noted, details left out.
Run: python3 make_3d_models.py ../trio.3dshapes     (needs cadquery)"""
import sys
import cadquery as cq
out = sys.argv[1] + '/'
box = lambda x0, y0, x1, y1, h, z=0.: cq.Workplane('XY', origin=((x0 + x1) / 2, (y0 + y1) / 2, z)).box(abs(x1 - x0), abs(y1 - y0), h, centered=(True, True, False))
save = lambda s, n: cq.exporters.export(s, out + n + '.step')
def header(w, d, h, y=0.):
    s = box(-w / 2, y - d / 2, w / 2, y + d / 2, h)
    return s.cut(box(-w / 2 + .6, y - d / 2 + .6, w / 2 - .6, y + d / 2 - .6, h, 1.5))
# plugs: outer size to about 0.3 mm
for n in (3, 4): save(header(2 * (n - 1) + 3.95, 5.0, 6.5), f'JST_PH_B{n}B_SMT')
s = header(7.86, 8.5, 9.4).translate((1.98, 0, 0)); save(s, 'JST_VH_B2P')
# pressure sensor: 13.3 x 10 mm body, two hose ports on one side. Height 7.5 mm is an estimate
s = box(-6.65, -5, 6.65, 5, 7.5, .3)
for x in (-2.54, 2.54): s = s.union(cq.Workplane('XZ', origin=(x, 5, 4.5)).circle(1.25).extrude(-5.8))
save(s, 'Honeywell_HSC_RR')
save(box(-1.5, -1.5, 1.5, 1.5, .8), 'WSON_3x3')
save(box(-1, -1, 1, 1, .75), 'WSON_2x2')
save(box(-3.7, -2.55, 3.7, 2.55, 1.5), 'Fuse_2920')
# TO-18 cans, standing 0.5 mm above the board
can = lambda h: cq.Workplane('XY', origin=(0, 0, .5)).circle(2.7).extrude(.4).union(cq.Workplane('XY', origin=(0, 0, .5)).circle(2.35).extrude(h))
save(can(3.7), 'TO-18_sensor')
# Molex 503480-0440: film enters at footprint +y (model -y), 1.0 mm high
b=bx(-1.85,1.85,-1.9,.4,0,1.0).cut(bx(-1.25,1.25,-1.91,-.3,.3,.65))
a=bx(-1.6,1.6,.4,2.1,.25,1.0)
p=None
for x in(-.75,-.25,.25,.75):
    t=bx(x-.1,x+.1,.4,1.7,0,.2); p=t if p is None else p.union(t)
for x in(-1.54,1.54): p=p.union(bx(x-.12,x+.12,-1.7,-.9,0,.1))
save('Molex_503480_0440',(b,W),(a,K),(p,M))
