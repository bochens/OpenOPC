"""Steady temperature of the power board on its aluminium plate.

Usage: power_board_heat.py copper.json power_board_heat.json    (copper.json comes from board_copper.py)
The board's whole back lies on the plate through a 0.4 mm heat pad. The plate sits at the temperature that its cooling path needs
to carry all the heat: air + K_per_W x watts. 10 K/W with the fan (fins in the incoming air), 20 K/W in still air, both estimates.
The losses are estimates from the data sheets' efficiency curves.
"""
import json
import sys

import numpy as np

import board_heat as b

PAD = 2.8 / 0.4e-3                                    # W/m2/K, heat pad with its contact faces
c, cases = json.load(open(sys.argv[1])), json.load(open(sys.argv[2]))
for i, (name, v) in enumerate(cases.items()):
    src = [(3 if c['pads'][r][0][5] else 0, b.pad_cells(c, c['pads'][r]), x[0]) for r, x in v['parts'].items()]
    watts = sum(x[0] for x in v['parts'].values()); plate = v['air'] + v['K_per_W'] * watts
    T = b.solve(c, src, plate, 0.5, (0, 0, c['nx'] * c['cell'], c['ny'] * c['cell'], PAD))
    print(f"\n{name}: {watts:.2f} W, air {v['air']} C, plate {plate:.0f} C, hottest spot of the board {T.max():.0f} C")
    for (l, cells, w), (r, x) in zip(src, v['parts'].items()):
        tb = np.mean([T[l][j, k] for j, k in cells]); tj = tb + w * x[1]
        print(f"  {r:4s} {w:.2f} W  board {tb:5.1f}  chip {tj:5.1f}  limit {x[2]}  {'ok' if tj < x[2] else 'TOO HOT'}")
    if len(sys.argv) > 3 and i == 0: np.save(sys.argv[3], T[0])
