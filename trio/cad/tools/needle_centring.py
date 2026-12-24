"""How well does a pin gauge centre the sample needle on the nozzle axis while the needle holder is glued in?

    python needle_centring.py

The needle holder has 0.05 mm of radial play in the nozzle and the needle 0.036 mm in the holder, so the fits do not centre the needle tip. A hardened
pin gauge is lowered through the needle until the edge of its flat end rests in the funnel of the nozzle. A cylinder in a cone centres itself, and the
needle follows the pin within the clearance of its bore. Pin gauges come in steps of 0.001 in; the largest one that slides through the needle is used.

The script checks that every pin of the set seats in the funnel and nowhere else, and adds up the errors, as a worst case and for 200,000 random
assemblies. It then places the pin in the solids read from `openopc_trio.step`. Writes results/needle_centring.csv.
"""
import csv
import math
import pathlib
import random

LIMIT = 0.050                      # allowed offset of the needle bore from the nozzle axis, mm (flow simulation of the jet)

# nozzle and needle as drawn, heights z in mm above the chamber datum
EXIT_D, EXIT_TOP = 0.45, 0.35      # exit hole and the height where the funnel starts
FUNNEL_D, FUNNEL_TOP = 3.00, 2.842  # straight bore above the funnel and the height where the funnel ends
NEEDLE_TIP, NEEDLE_TOP = 5.0, 60.0
BORE, BORE_TOL = 1.600, 0.050      # needle bore and the spread taken for it: tube makers state the outside diameter closely, the bore loosely
PIN_LENGTH = 50.8                  # 2 in
PINS_INCH = [0.060, 0.061, 0.062, 0.063, 0.064, 0.065]
PIN_TOL = 0.0002 * 25.4            # class ZZ minus: +0 / -0.0002 in

# errors of the method, mm
FUNNEL_TO_EXIT = 0.010             # funnel and exit hole ground in one setting: concentric within this
END_SQUARE_DEG = 1.0               # the end face of a pin gauge is square to its axis within this
TIP_BURR = 0.005                   # roundness of the deburred needle tip

SLOPE = (FUNNEL_D - EXIT_D) / 2 / (FUNNEL_TOP - EXIT_TOP)   # radius gained per mm of height in the funnel


def seat(pin):
    """height at which the end edge of a pin of this diameter rests in the funnel"""
    return EXIT_TOP + (pin / 2 - EXIT_D / 2) / SLOPE


def pin_for(bore):
    """the largest pin that enters a needle of this bore, at its own smallest size, or None"""
    fits = [p * 25.4 for p in PINS_INCH if p * 25.4 <= bore]
    return max(fits) if fits else None


def offset(bore, pin, funnel, square_deg, burr, angles):
    """offset of the needle bore at its tip from the axis of the exit hole: vector sum of the four errors"""
    parts = [
        funnel,                                                  # funnel off the exit hole
        pin / 2 * math.tan(math.radians(square_deg)) * SLOPE,    # an end face that is not square shifts the seat sideways
        (bore - pin) / 2,                                        # needle leaning on one side of the pin
        burr,
    ]
    x = sum(p * math.cos(a) for p, a in zip(parts, angles))
    y = sum(p * math.sin(a) for p, a in zip(parts, angles))
    return math.hypot(x, y)


rows = []

# 1. every pin of the set rests in the funnel, below the needle tip and above the exit hole
for p in PINS_INCH:
    d = p * 25.4
    z = seat(d)
    ok = EXIT_TOP < z < FUNNEL_TOP and d < FUNNEL_D and z < NEEDLE_TIP
    rows.append((f"pin {p:.3f} in ({d:.3f} mm) rests at height", round(z, 3), "mm", f"{EXIT_TOP} to {FUNNEL_TOP}", "passed" if ok else "FAILED"))
z_mid = seat(0.062 * 25.4)
rows.append(("top of the seated 0.062 in pin below the top of the needle, read with a depth gauge", round(NEEDLE_TOP - z_mid - PIN_LENGTH, 2), "mm", "", ""))
rows.append(("length of pin inside the needle", round(z_mid + PIN_LENGTH - NEEDLE_TIP, 1), "mm", "", ""))

# 2. the set covers the spread of the bore
lo, hi = BORE - BORE_TOL, BORE + BORE_TOL
covered = pin_for(lo) is not None
worst_clear = max(b - (pin_for(b) - PIN_TOL) for b in [lo + i * (hi - lo) / 2000 for i in range(2001)])
rows.append((f"needle bores {lo:.2f} to {hi:.2f} mm take a pin of the set", "yes" if covered else "no", "", "yes", "passed" if covered else "FAILED"))
rows.append(("largest clearance between bore and chosen pin, on the diameter", round(worst_clear, 4), "mm", "", ""))

# 3. worst case: every error at its limit and in the same direction
worst = FUNNEL_TO_EXIT + hi / 2 * math.tan(math.radians(END_SQUARE_DEG)) * SLOPE + worst_clear / 2 + TIP_BURR
rows.append(("offset of the needle bore, every error at its limit and in one direction", round(worst, 4), "mm", f"under {LIMIT}", "passed" if worst < LIMIT else "FAILED"))

# 4. random assemblies: each error uniform within its limit, directions random
random.seed(1)
n, out = 200_000, []
for _ in range(n):
    bore = random.uniform(lo, hi)
    pin = pin_for(bore) - random.uniform(0, PIN_TOL)
    out.append(offset(bore, pin, random.uniform(0, FUNNEL_TO_EXIT), random.uniform(0, END_SQUARE_DEG), random.uniform(0, TIP_BURR),
                      [random.uniform(0, 2 * math.pi) for _ in range(4)]))
out.sort()
rows.append(("offset in 200,000 random assemblies, median", round(out[n // 2], 4), "mm", "", ""))
rows.append(("offset in 200,000 random assemblies, 99.9th percentile", round(out[int(n * .999)], 4), "mm", f"under {LIMIT}", "passed" if out[int(n * .999)] < LIMIT else "FAILED"))
rows.append(("offset in 200,000 random assemblies, largest", round(out[-1], 4), "mm", f"under {LIMIT}", "passed" if out[-1] < LIMIT else "FAILED"))

# 5. without the pin: play of the holder in the nozzle and of the needle in the holder, needle leaning in its 14.5 mm long bore
play = 0.05 + 0.036 + 2 * 0.036 / 14.5 * 17.5
rows.append(("for comparison, largest offset from the fits alone, no pin", round(play, 3), "mm", "", ""))

# 6. the same on the solids of the drawing: the 0.062 in pin just above its seat touches nothing, 0.1 mm lower it would cut into the funnel
import manifold3d as m3   # noqa: E402
import model              # noqa: E402

solids = model.parts()
d = 0.062 * 25.4
for lift, want in ((0.03, "0"), (-0.10, "over 0")):
    pin = m3.Manifold.cylinder(PIN_LENGTH, d / 2, d / 2, 256).translate((0, 0, seat(d) + lift))
    cut = {n: (solids[n] ^ pin).volume() for n in ("nozzle", "needle", "needle_holder")}
    ok = all(v < 1e-4 for v in cut.values()) if want == "0" else cut["nozzle"] > 1e-4 and cut["needle"] < 1e-4
    rows.append((f"drawing: pin {abs(lift)} mm {'above' if lift > 0 else 'below'} its seat cuts nozzle / needle / holder",
                 " / ".join(f"{cut[n]:.4f}" for n in ("nozzle", "needle", "needle_holder")), "mm3", want + " for the nozzle", "passed" if ok else "FAILED"))

here = pathlib.Path(__file__).parent
with open(here / "results" / "needle_centring.csv", "w", newline="") as f:
    w = csv.writer(f)
    w.writerow(["what", "value", "unit", "limit", "result"])
    w.writerows(rows)
for r in rows:
    print(*r, sep=" | ")
bad = [r for r in rows if r[4] == "FAILED"]
print("all within their limits" if not bad else f"{len(bad)} FAILED")
raise SystemExit(1 if bad else 0)
