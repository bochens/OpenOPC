"""PM10 of OpenOPC Nano in made-up air, for each direction the openings can face, with several sets of random numbers.

Uses the shared size test (checks/sizing) in its expected case. That test takes one set of random numbers. PM10 comes from few large
particles, so its result moves by a few percent from set to set. This shows the average and the spread.

    python pm10_facing.py [SETS]        about 5 minutes for 6 sets
"""
import multiprocessing
import pathlib
import sys

import numpy as np

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "checks" / "sizing"))
import common as C
import sizing
from instruments import nano

AIRS = ("clean room", "city air", "city air, moist", "city air, sulfate-like", "smoke", "dust")
SETS = int(sys.argv[1]) if len(sys.argv) > 1 else 6


def direction(facing):
    nano.ins.gets_in = nano.shares(facing)
    op = sizing.Optics(nano.ins)
    tables = {k: op.table(f, C.GRID)[0] for k, f in C.PARTICLES.items()}
    got = {a: [] for a in AIRS}
    for seed in range(1, SETS + 1):
        run = sizing.Run(op, tables, C.CASES["expected"], np.random.default_rng(seed))
        for a in AIRS:
            got[a].append(100 * run.mass(a)["10"]["error"])
    return got


if __name__ == "__main__":
    print(f"PM10 reported against true, expected case, {SETS} sets of random numbers: average (lowest to highest). Limit: within 50%.")
    facings = ("up", "side", "down")
    with multiprocessing.Pool(len(facings)) as pool:
        for facing, got in zip(facings, pool.imap(direction, facings)):
            print(f"openings facing {facing}" + (", in still air" if facing == "down" else ""))
            for a, e in got.items():
                print(f"  {a:24}{np.mean(e):+4.0f}%  ({min(e):+.0f} to {max(e):+.0f})", flush=True)
