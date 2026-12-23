"""Draw the holes that a host needs for OpenOPC Micro: one in the wall above it, three in the plate below it.

Run in the folder above: python3 tools/host_cutout.py host_cutout.dxf      (needs ezdxf)
Millimetres, seen from above. The middle of the air funnel is at 0, 0. The numbers come from cad/source/.
"""
import sys

import ezdxf

FUNNEL = 16.0                                           # hole in the wall above; the funnel's mouth is 12.6
FOAM = (14.0, 22.0)                                     # foam ring between box and wall, inside and outside
SCREWS = [(-68.2, 3.0), (23.6, 8.6), (23.0, -19.0)]     # M3 inserts in the bottom
BOX = (-75.0, -28.1, 29.8, 14.9)
CORNER = 6.0

doc = ezdxf.new('R2010', setup=True)
doc.units = ezdxf.units.MM
for name, colour in (('WALL_ABOVE', 1), ('PLATE_BELOW', 5), ('OUTLINE_DO_NOT_CUT', 8)):
    doc.layers.add(name, color=colour)
m = doc.modelspace()
m.add_circle((0, 0), FUNNEL / 2, dxfattribs={'layer': 'WALL_ABOVE'})
for p in SCREWS:
    m.add_circle(p, 1.7, dxfattribs={'layer': 'PLATE_BELOW'})
x0, y0, x1, y1 = BOX
r, b = CORNER, 0.41421356
m.add_lwpolyline([(x0 + r, y0, 0), (x1 - r, y0, b), (x1, y0 + r, 0), (x1, y1 - r, b), (x1 - r, y1, 0), (x0 + r, y1, b),
                  (x0, y1 - r, 0), (x0, y0 + r, b)], format='xyb', close=True, dxfattribs={'layer': 'OUTLINE_DO_NOT_CUT'})
for d in FOAM:
    m.add_circle((0, 0), d / 2, dxfattribs={'layer': 'OUTLINE_DO_NOT_CUT'})
doc.saveas(sys.argv[1])
