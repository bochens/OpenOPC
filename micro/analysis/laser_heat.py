"""How warm does OpenOPC Micro's laser get? Cuts the drawn parts into 1 mm cubes and lets the heat flow, with the shared solver.

    python laser_heat.py [FILE.step]

Still air inside and outside. The laser's case may be 60 C, from its data sheet. The power of the boards is estimated.
"""
import sys

import paths
import heat

LASER, STRIP = "Laser module, 658 nm", "Laser cooling strip"        # names that the solver looks for
heat.PARTS = {"Optics block": 0.2, "Laser holder with diode and lens": 115.0, "Laser sleeve": 0.2, "Base": 0.2, "Focus wheel": 0.2,
              "Spring cap": 0.2, "Mirror lid": 0.2, LASER: 115.0, STRIP: 138.0}       # W/m K
heat.COVER_AREA = 2 * (0.1048 * 0.0446 + 0.043 * 0.0446) + 0.1048 * 0.043             # m2, sides and top
CASES = {"usual: 22 mA, 1.03 W in the box": (1.03, 0.022 * 2.25 - 0.0085),
         "worst: 35 mA, card writing all the time, 1.65 W": (1.65, 0.035 * 2.6 - 0.006)}

ids, names = heat.cubes(sys.argv[1] if len(sys.argv) > 1 else paths.STEP, 1.0)
names = [LASER if n.startswith("Laser holder") else n for n in names] + [STRIP]       # Micro has no strip, so it stays empty
for label, (box, laser) in CASES.items():
    air = box / heat.COVER_AREA * (1 / heat.H_IN + 1 / heat.H_OUT + 2.4e-3 / 0.2)
    warmer = heat.solve(ids, names, 1.0, laser, air)[0]
    print("%s: laser's own heat %.0f mW, air in the box +%.1f C, laser +%.1f C above the room, so the room may be %.0f C at most"
          % (label, laser * 1e3, air, warmer, 60 - warmer))
