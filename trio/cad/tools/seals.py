"""How far is every O-ring and foam seal squeezed and stretched, and how full is its groove, at the drawn size and at the worst sizes?

    python seals.py

O-ring thickness varies by 0.08 mm up to 1.8 mm thick and by 0.09 mm up to 2.65 mm (ISO 3601-1). Foam cord and sheet are taken to vary by
0.3 mm. Writes results/seals.csv.
"""
import csv
import math
import pathlib

# joint, ring inside diameter, ring thickness, room it is squeezed into, groove width, tolerance of the room, seat it is stretched over, allowed squeeze %
RINGS = [
    ("nozzle in the block", 13.4, 1.3, 1.05, 1.60, 0.03, 13.90, (8, 40)),
    ("laser arm on the block", 15.0, 1.5, 1.10, 2.00, 0.03, 15.20, (8, 40)),
    ("inlet tube in the collar, printed groove", 6.3, 1.8, 1.455, 3.02, 0.10, 6.35, (8, 40)),
    ("end ring of the violet lens tube", 9.5, 1.5, 1.10, None, 0.05, 9.50, (8, 40)),
]
# joint, foam thickness, room, tolerance of the room, allowed squeeze %
FOAM = [
    ("cover on the base", 2.0, 0.96, 0.05, (25, 65)),
    ("battery door", 2.0, 1.05, 0.2, (25, 65)),
    ("memory card door", 2.0, 1.06, 0.2, (25, 65)),
    ("ring under the probe socket", 3.0, 1.46, 0.2, (25, 65)),
    ("connector panel, the cover slides along it", 2.0, 0.97, 0.15, (25, 65)),
    ("screen panel, the cover slides along it", 2.0, 0.97, 0.15, (25, 65)),
    ("card hood against the back wall, light only", 2.0, 1.26, 0.2, (10, 65)),
]


def check(name, inside, thick, room, groove, tolerance, seat, allowed):
    spread = 0.08 if thick <= 1.8 else 0.09
    squeeze = [100 * (1 - r / t) for t, r in ((thick, room), (thick - spread, room + tolerance), (thick + spread, room - tolerance))]
    stretch = 100 * (seat / inside - 1)
    full = 100 * math.pi * (thick + spread)**2 / 4 / ((room - tolerance) * groove) if groove else None
    good = allowed[0] <= squeeze[1] and squeeze[2] <= allowed[1] and -4 <= stretch <= 5 and (full is None or full <= 95)
    return [name, "O-ring", thick, *(round(s) for s in squeeze), round(stretch, 1), "" if full is None else round(full), "passed" if good else "FAILED"]


def check_foam(name, thick, room, tolerance, allowed):
    squeeze = [100 * (1 - r / t) for t, r in ((thick, room), (thick - 0.3, room + tolerance), (thick + 0.3, room - tolerance))]
    good = allowed[0] <= squeeze[1] and squeeze[2] <= allowed[1]
    return [name, "silicone foam", thick, *(round(s) for s in squeeze), "", "", "passed" if good else "FAILED"]


if __name__ == "__main__":
    out = pathlib.Path(__file__).resolve().parent / "results/seals.csv"
    out.parent.mkdir(exist_ok=True)
    head = ["joint", "seal", "thickness mm", "squeeze drawn %", "squeeze least %", "squeeze most %", "stretch %", "groove filled at most %", "result"]
    rows = [check(*r) for r in RINGS] + [check_foam(*f) for f in FOAM]
    with open(out, "w", newline="") as f:
        csv.writer(f).writerows([head, *rows])
    print(*head, sep=" | ")
    for r in rows:
        print(*r, sep=" | ")
