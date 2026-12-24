"""Is OpenOPC Micro's air path closed off from the rest of the housing?

    python leaks.py [FILE.step] [cube in mm]

Cuts the drawing into small cubes, stops the fan's outlet, its two vent holes, the glued edge of the lens and the soldered legs of the photodiode, and lets the free space fill from
several places. The light chamber, the catch cup and the fan's space must be one space. The room around the boards must be
another. Gaps narrower than one cube count as closed, and so do seals that a builder leaves out. Needs numba and scipy.
"""
import sys

import numpy as np
from numba import njit
from scipy import ndimage

import paths
from solid import manifolds

CUBE = float(sys.argv[2]) if len(sys.argv) > 2 else 0.25
STOPS = [((-75.6, -25.5, -14.2), (-73.4, -14.2, 8.4)),  # the fan's outlet, stopped up
         ((-60.0, -14.6, 9.8), (-53.2, -13.0, 12.4)),  # the two holes through which the fan pulls room air through the box
         ((-34.4, -5.2, -5.2), (-32.0, 5.2, 5.2)),     # the lens, glued in all round
         ((-3.6, 6.1, -0.9), (-1.8, 7.5, 0.9)), ((1.8, 6.1, -0.9), (3.6, 7.5, 0.9))]        # the photodiode's two legs, soldered into the board
PLACES = {"where the laser meets the air": (0, 0, 1.5), "beside the mirror's cone": (0, -10, 0), "catch cup": (-1, -1, -10), "fan's space": (-45, -12, 0),
          "around the boards": (-10, 0, 23), "laser's bore, behind the lens": (-35.6, 6.8, 0)}
AIR_PATH = list(PLACES)[:4]


@njit(cache=True)
def crossings(tri, lo, h, nx, ny, nz, odd):
    """Flips every cube above each crossing of an upright line with a face. An odd count means inside the part."""
    for a, b, c in tri:
        area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        if abs(area) < 1e-12:
            continue
        i0, i1 = int(np.ceil((min(a[0], b[0], c[0]) - lo[0]) / h)), int(np.floor((max(a[0], b[0], c[0]) - lo[0]) / h))
        j0, j1 = int(np.ceil((min(a[1], b[1], c[1]) - lo[1]) / h)), int(np.floor((max(a[1], b[1], c[1]) - lo[1]) / h))
        for i in range(max(0, i0), min(nx - 1, i1) + 1):
            for j in range(max(0, j0), min(ny - 1, j1) + 1):
                x, y = lo[0] + i * h, lo[1] + j * h
                u = ((x - a[0]) * (c[1] - a[1]) - (y - a[1]) * (c[0] - a[0])) / area
                v = ((b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0])) / area
                if u < 0 or v < 0 or u + v > 1:
                    continue
                k = int(np.ceil((a[2] + u * (b[2] - a[2]) + v * (c[2] - a[2]) - lo[2]) / h))
                if k < nz:
                    odd[i, j, max(k, 0)] ^= 1


parts, _ = manifolds(sys.argv[1] if len(sys.argv) > 1 else paths.STEP, 0.03)
box = np.array(parts["Cover"].bounding_box())
low, high = np.array([box[0], box[1], -17.6]), box[3:]
shape = np.ceil((high - low) / CUBE).astype(int) + 1
low = low + [0.00137, 0.00211, 0.00173]                # keeps the grid off flat faces
solid = np.zeros(shape, bool)
for part in parts.values():
    mesh = part.to_mesh()
    corners = np.array(mesh.vert_properties)[:, :3].astype(float)[np.array(mesh.tri_verts)]
    odd = np.zeros(shape, np.uint8)
    crossings(corners, low, CUBE, *shape, odd)
    solid |= np.bitwise_xor.accumulate(odd, axis=2).astype(bool)


def cube(p):
    return tuple(np.round((np.array(p) - low) / CUBE).astype(int))


for a, b in STOPS:
    a, b = np.maximum(cube(a), 0), cube(b)
    solid[a[0]:b[0] + 1, a[1]:b[1] + 1, a[2]:b[2] + 1] = True
for axis in range(3):                                  # the outside counts as closed
    for side in (0, -1):
        solid[(slice(None),) * axis + (side,)] = True
space, _ = ndimage.label(~solid)
found = {name: space[cube(p)] for name, p in PLACES.items()}
for name, n in found.items():
    print("%-32s space %d, %.1f cm3" % (name, n, (space == n).sum() * CUBE**3 / 1000 if n else 0))
path = {found[n] for n in AIR_PATH}
closed = len(path) == 1 and 0 not in path and found["around the boards"] not in path
print("the air path is one space, closed off from the boards" if closed else "LEAK, or a place inside a part")
sys.exit(not closed)
