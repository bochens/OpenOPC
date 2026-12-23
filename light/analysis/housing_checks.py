#!/usr/bin/env python3
"""Rough checks of the OpenOPC Light housing: pump pulses, air leaks, heat, drift and tolerances.

Hand-calculation models, meant to show which problems are big. Nothing here is a measurement.
SI units inside the functions. Only numpy is needed.
"""
import numpy as np

from nozzle_shadow import share

RHO, MU, GAMMA_P = 1.2, 1.81e-5, 1.4 * 101325


# --- Pump pulses ------------------------------------------------------------------------------
# Air behaves like an electrical circuit here: filters and valves resist flow, volumes store air,
# and air in a narrow tube has inertia.
FILTER = 10.3e3 / 141.6e-6     # Pa s/m3, DIF-MN50: maker gives 0.3 SCFM at 1.5 psi, taken as proportional
SAMPLE, CLEAN = 1e-6, 2e-6     # m3/s
# Thomas G 6/01-K-LCL: a straight line from 2.0 L/min at no load to nothing at 60 mbar.
PUMP_FREE, PUMP_STALL = 2.0e-3 / 60, 6000.0
PUMP_LEAK = PUMP_STALL / PUMP_FREE   # Pa s/m3, air slipping back past the vanes


def store(cm3):
    return cm3 * 1e-6 / GAMMA_P


def tube(length, bore):
    """Resistance and inertia of a round tube, laminar flow, sizes in mm."""
    length, bore = length * 1e-3, bore * 1e-3
    return 128 * MU * length / (np.pi * bore**4), RHO * length / (np.pi / 4 * bore**2)


def pump_point():
    """Pressure across the pump in Pa, air its vanes move in m3/s, and share of full speed."""
    q = SAMPLE + CLEAN
    pressure = 2 * FILTER * q + tube(600, 1.6)[0] * SAMPLE + chamber_suction()
    moved = q + pressure / PUMP_LEAK
    return pressure, moved, moved / PUMP_FREE


def ripple(freq, pump_ripple, room=3.0):
    """Ripple of the air through the laser and of the sample alone, as shares of their means.

    pump_ripple is the swing of the air the vanes move, m3/s. room is the air held on each side of the
    pump, in the tubes, fittings and filter shells, cm3. Nodes: chamber, pump inlet, pump outlet, manifold.
    """
    s = 2j * np.pi * freq
    inlet_r, inlet_l = tube(40, 2.16)
    jacket_r, jacket_l = tube(80, 3.0)
    flow_tube_r, flow_tube_l = tube(600, 1.6)
    y_in = 1 / (inlet_r + s * inlet_l)
    y_jacket = 1 / (jacket_r + 60 / CLEAN + s * jacket_l)                 # clean-air screw drops about 60 Pa
    links = [(0, 1, 1 / FILTER), (1, 2, 1 / PUMP_LEAK), (2, 3, 1 / FILTER), (3, 0, y_jacket)]
    a = np.diag(np.array([y_in + s * store(12), s * store(room), s * store(room),
                          1 / (flow_tube_r + s * flow_tube_l) + s * store(3)], complex))
    for m, n, y in links:
        a[m, m] += y
        a[n, n] += y
        a[m, n] -= y
        a[n, m] -= y
    p = np.linalg.solve(a, np.array([0, -pump_ripple, pump_ripple, 0], complex))
    jet = -p[0] * y_in + (p[3] - p[0]) * y_jacket
    return abs(jet) / (SAMPLE + CLEAN), abs(p[0] * y_in) / SAMPLE


# --- Air leaks --------------------------------------------------------------------------------
def slot_leak(width, gap, length):
    """cm3/s per Pa through a flat slot, sizes in mm."""
    return width * 1e-3 * (gap * 1e-3)**3 / (12 * MU * length * 1e-3) * 1e6


def chamber_suction():
    """Pa below room pressure in the light chamber: inlet tube, nozzle tip and speed."""
    r, _ = tube(40, 2.16)
    tip, _ = tube(12, 1.7)
    speed = (SAMPLE + CLEAN) / (np.pi * 0.85e-3**2)
    return r * SAMPLE + tip * (SAMPLE + CLEAN) + 0.5 * RHO * speed**2


# --- Heat -------------------------------------------------------------------------------------
def box_rise(watts, h_in=7.0, h_out=9.0):
    """Air temperature rise inside the closed cover, K. h counts convection and radiation, W/m2K."""
    w, d, tall, wall, k = 0.1765, 0.088, 0.083, 0.003, 0.2
    area = 2 * w * d + 2 * (w + d) * tall
    return watts * (1 / h_in + wall / k + 1 / h_out) / area


def laser_rise(watts, k=0.15, h=8.0):
    """Laser holder above the air in the box, K, for a holder clamped in the printed block.

    k: printed plastic, W/mK, lower than solid because of the infill.
    """
    length, r_in, r_out, side = 0.030, 0.006, 0.0147, 0.026
    gap = 0.075e-3 / 0.026 / (2 * np.pi * r_in * length)
    through = np.log(r_out / r_in) / (2 * np.pi * k * length)
    run = np.sqrt(k * (side**2 - np.pi * 0.0091**2) / (h * 4 * side))     # how far heat spreads along the block
    surface = 1 / (h * 4 * side * (length + 2 * run))
    return watts * (gap + through + surface)



def strip_path(width=7e-3, thick=2e-3, along=0.024, plate=61e-4, k=140, h=8.0):
    """K/W from the laser holder to the box air through the bent aluminium strip."""
    paste = 0.2e-3 / 0.8 / (3e-3 * 0.022)            # thermal epoxy, 0.2 mm thick over a 3 mm wide line
    return paste + along / (k * width * thick) + 1 / (h * plate)


if __name__ == "__main__":
    pressure, moved, speed = pump_point()
    print("1. Pump: %.0f mbar across it with one DIF-MN50 on each side (limit for long running 25), %.0f%% of full speed" % (pressure / 100, 100 * speed))
    print("   Pulses: swing of the air through the laser, percent of its mean (sample tube alone in brackets)")
    rates = (25, 50, 100, 200)
    print("   %-44s" % "swing of the air the vanes move" + "".join("%16s" % ("%d a second" % f) for f in rates))
    for swing in (0.05, 0.1, 0.2):
        for room in (3, 30):
            row = "   %-44s" % ("%.0f%%, %s" % (100 * swing, "as designed" if room == 3 else "with a 30 cm3 bottle on each side"))
            print(row + "".join("%9.1f (%4.1f)" % tuple(100 * x for x in ripple(f, swing * moved, room)) for f in rates))
    print("   The maker calls the pump pulsation free and gives no pulse rate, so both must be measured.")

    dp = chamber_suction()
    print("\n2. Leaks into the light chamber, which sits about %.0f Pa below room pressure" % dp)
    rows = [("round the lens tube, 0.1 mm gap", slot_leak(np.pi * 18, 0.1, 31)),
            ("same, tube pushed to one side", 2.5 * slot_leak(np.pi * 18, 0.1, 31)),
            ("round the lens, three glue dots, 0.1 mm gap", slot_leak(np.pi * 12.5, 0.1, 1.13)),
            ("one 0.3 mm pinhole through 3 mm of plastic", 1e6 / tube(3, 0.3)[0])]
    for name, c in rows:
        print("   %-46s %.4f cm3/s per Pa, %5.1f%% of the 1 cm3/s sample" % (name, c, 100 * c * dp))

    print("\n3. Heat")
    for name, w in (("usual, about 2 W", 2.0), ("pump at full load, 4 W", 4.0)):
        print("   box air above the room, %-24s %.0f K" % (name, box_rise(w)))
    for name, w in (("130 mA", 0.13 * 2.5 - 0.06), ("150 mA, high-voltage diode", 0.15 * 3.0 - 0.06)):
        print("   laser holder above the box air, %-27s %.0f K in plastic, %.0f K with the cooling strip"
              % (name, laser_rise(w), w / (w / laser_rise(w) + 1 / strip_path())))

    print("\n4. Drift of the optical line")
    cte = 60e-6
    print("   20 K warmer: mirror distance grows %.0f um, lens to jet %.0f um" % (14.3e3 * cte * 20, 49.2e3 * cte * 20))
    bend = cte * 5 / 26
    print("   top 5 K warmer than bottom: line moves %.0f um up or down at the jet" % (1e3 * (bend * 25 * 50 + 0.5 * bend * 49**2)))

    print("\n5. Print tolerances: share of mirror light on the photodiode, 200 random layouts")
    rng = np.random.default_rng(2)
    base = share(n=20000)
    for name, side, vert in (("printed as is, 0.25 mm spread", 0.25, 0.25), ("after setting the cell with its screws, 0.1 mm", 0.1, 0.1)):
        got = [share(vertex=14.3 + rng.normal(0, vert * 0.6), side=rng.normal(0, side), detector=17 + rng.normal(0, 0.2), n=4000)
               for _ in range(200)]
        print("   %-47s perfect %.0f%%, typical %.0f%%, worst 1 in 20 %.0f%%" % (name, base, np.median(got), np.percentile(got, 5)))

    # The mirror is part of a ball, so only the place of the ball's centre matters. The cell tilts about its fixed corner.
    pitch, span, arm = 0.5, 31.0, 14.3                                    # screw pitch, screw spacing, pivot to the ball's centre, mm
    print("   one turn of the left-right or up-down screw moves the ball's centre %.2f mm; the gap allows about +-%.2f mm"
          % (pitch / span * arm, 0.5 / span * arm))
    print("   ball's centre off to one side:  " + ", ".join("%.1f mm %.0f%%" % (x, share(side=x)) for x in (0, 0.1, 0.2, 0.3, 0.5)))
    print("   mirror too near or too far:     " + ", ".join("%+.2f mm %.0f%%" % (x, share(vertex=14.3 + x)) for x in (-0.5, -0.25, 0, 0.25, 0.5)))

    print("\n6. Throat in front of the photodiode")
    throat = [(7.5, 5.4), (9.0, 4.8), (12.0, 3.8), (12.6, 3.8)]            # distance from jet, radius, mm
    for name, kw in (("aligned", {}), ("mirror 0.3 mm to the side", {"side": 0.3}), ("mirror 0.5 mm near", {"vertex": 13.8})):
        print("   %-28s light kept %.1f%% without, %.1f%% with the throat" % (name, share(**kw), share(throat=throat, **kw)))
    view = min((1.325 + r) / (17 - d) for d, r in throat)
    print("   the photodiode's widest view meets the chamber wall %.1f mm past the beam line; the beam holes end at 3.0 mm"
          % ((13.5 + 1.325) / view - 17))

    print("\n7. Light sheet sideways from the air jet, one standard deviation, mm")
    parts = {"laser pointing in its holder, 5 mrad (assumed)": 0.005 * 61, "sleeve sitting askew in its bore": 0.1 / 28 * 61 / 1.7,
             "bore and nozzle hole positions": 0.1, "nozzle clearance in its hole": 0.06}
    for k, v in parts.items():
        print("   %-48s %.2f" % (k, v))
    print("   together, as assembled %.2f. The slanted screws are there to bring it within 0.1." % np.sqrt(sum(v**2 for v in parts.values())))
    clear = 0.3
    print("   screws can move the light about +-%.1f mm at the jet; 1/16 turn moves it %.2f mm" % (clear / 19.5 * 66.5, 0.5 / 16 * 66.5 / 19.5))
