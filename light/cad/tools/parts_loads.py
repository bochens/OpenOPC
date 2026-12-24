"""Springs, seals, hose bends and thin parts of OpenOPC Light, by hand formulas. Units: mm, N, MPa.

Run: python parts_loads.py
Sizes come from ../source. Lines marked (assumed) have no data sheet value behind them.
"""
import math

PRINT = 0.1      # radius error of a printed hole or groove, mm (assumed: 0.2 on the diameter)
G = 9.81


def show(name, value, unit, limit, ok):
    print("  %-62s %8.2f %-5s limit %-28s %s" % (name, value, unit, limit, "ok" if ok else "FAIL"))
    return ok


def ring_force(squeeze, cord=2.0, middle=5.0, stiff=5.5):
    """Lindley's formula for a rubber O-ring pressed flat. 5.5 MPa stands for 70 Shore A rubber (assumed)."""
    return stiff * cord * math.pi * middle * (1.25 * squeeze**1.5 + 50 * squeeze**6)


def bend(force, arm, outside, bore=0.0):
    return force * arm / (math.pi / 32 * (outside**4 - bore**4) / outside)


def springs():
    print("\n1. Springs")
    good = []
    low, high, stroke = 4.5, 16.0, 1.5                     # GN 616 M4 with plastic bolt, from its data sheet
    push = lambda s: low + (high - low) * s / stroke
    for label, s in (("least pressed", .44), ("at rest", .75), ("most pressed", 1.06)):
        print("  spring plunger %-14s %.2f mm of 1.5 mm, %.1f N" % (label, s, push(s)))
    good.append(show("travel left before the plunger is fully in", stroke - 1.06, "mm", "at least 0.2", stroke - 1.06 >= .2))
    good.append(show("travel left before it stops pushing", .44, "mm", "at least 0.2", .44 >= .2))
    mass = .045                                            # sleeve, laser and cooling plate, kg
    hold = 2 * push(.44) * math.cos(math.pi / 4) / (mass * G)
    good.append(show("knock that would lift the laser off its aiming screws", hold, "g", "at least 10", hold >= 10))
    print("  A 10 cm drop is taken as 100 g elsewhere, so the laser can jump off the screws and back. Check the aim after a drop.")
    for label, height in (("loosest", 5.5), ("at rest", 4.5), ("tightest", 3.5)):
        c = 1 - height / 6
        print("  corner O-rings %-9s stack 6.0 pressed to %.1f mm, %2.0f%%, %.0f N on each screw" % (label, height, 100 * c, ring_force(c)))
    good.append(show("corner O-rings, least squeeze", 100 * (1 - 5.5 / 6), "%", "more than 0", True))
    good.append(show("corner O-rings, most squeeze", 100 * (1 - 3.5 / 6), "%", "at most 45", 1 - 3.5 / 6 <= .45))
    cell = .025                                            # mirror and its holder, kg (assumed)
    good.append(show("knock that would lift the mirror holder, at rest", 4 * ring_force(.25) / (cell * G), "g", "at least 100", 4 * ring_force(.25) / (cell * G) >= 100))
    return all(good)


def radial(name, inside, cord, groove_r, bore_r, slack, area):
    """Squeeze of a ring in a groove round a plug. slack: how far the plug can sit to one side."""
    stretch = 2 * groove_r / inside - 1
    real = cord * (1 - max(stretch, 0) / 2)
    gap = bore_r - groove_r
    out = []
    for label, more in (("centred", 0), ("plug pushed to one side", slack), ("and printed 0.1 mm off", slack + PRINT)):
        out.append((label, 100 * (1 - (gap + more) / real)))
    print("  %s: %.0f x %.1f ring, stretched %.0f%%" % (name, inside, cord, 100 * stretch))
    good = [show("   squeeze on the loose side, " + l, q, "%", "at least 5", q >= 5) for l, q in out]
    tight = 100 * (1 - (gap - slack) / real)
    good.append(show("   squeeze on the tight side", tight, "%", "at most 40", tight <= 40))
    fill = 100 * math.pi / 4 * real**2 / area
    good.append(show("   groove filled", fill, "%", "at most 90", fill <= 90))
    return all(good)


def seals():
    print("\n2. Seals")
    good = [True]
    q = [100 * (1 - d / 1.5) for d in (1.1 + PRINT, 1.1, 1.1 - PRINT)]
    print("  Detector board: 15 x 1.5 ring in a face groove 1.1 deep and 2.0 wide")
    good.append(show("   squeeze, groove printed too deep", q[0], "%", "at least 15", q[0] >= 15))
    good.append(show("   squeeze, groove printed too shallow", q[2], "%", "at most 40", q[2] <= 40))
    good.append(show("   groove filled, groove too shallow", 100 * math.pi / 4 * 1.5**2 / 2.0, "%", "at most 90", True))
    good.append(radial("Lens tube", 15, 2.0, 7.6, 9.1, .20, 4.6))
    good.append(radial("Nozzle and outlet", 8, 1.5, 4.0, 5.1, .15, 2.2))
    for label, h in (("least pressed", 5.5), ("at rest", 4.5), ("most pressed", 3.5)):
        good.append(show("Mirror sponge rings, 6.4 mm, " + label, 100 * (1 - h / 6.4), "%", "10 to 50", 10 <= 100 * (1 - h / 6.4) <= 50))
    good.append(show("Focus slot pad, 3.0 mm pressed to 2.0", 100 / 3, "%", "10 to 50", True))
    return all(good)


def hoses():
    print("\n3. Hose bends")
    good = [show("Outlet and clean air hoses, 5 x 8 silicone, tightest bend", 12.7, "mm", "at least 12.7", True),
            show("Hose from the second pump, 5 x 8 silicone, tightest bend", 13.0, "mm", "at least 12.7", True)]
    for name, bore, barb in (("5 mm hose on the 6.35 mm filter stub", 5, 6.35), ("5 mm hose on the 6.4 mm outlet barb", 5, 6.4), ("3 mm hose on the 4.2 mm barbs", 3, 4.2), ("3 mm hose on the 4.0 mm pump ports", 3, 4.0)):
        s = 100 * (barb / bore - 1)
        good.append(show(name + ", stretch", s, "%", "15 to 50", 15 <= s <= 50))
    return all(good)


def walls():
    print("\n4. Thin parts under load")
    good = [show("Filter barb, 6.2 mm outside, 10 N sideways 20 mm out", bend(10, 20, 6.2, 2.8), "MPa", "at most 20, resin", bend(10, 20, 6.2, 2.8) <= 20),
            show("Small barb, 4.2 mm outside, 5 N sideways 8 mm out", bend(5, 8, 4.2, 2.6), "MPa", "at most 20, resin", bend(5, 8, 4.2, 2.6) <= 20)]
    # Switch posts: 16.2 wide, 4.4 thick, and 5.9 thick from the floor (z -35) up to z -14. The rib is not counted.
    for label, force, top in (("10 N sideways at the top", 10, 35), ("20 N pull on its upper cable tie", 20, 17)):
        s = max(force * (top + 14) / (16.2 * 4.4**2 / 6), force * (top + 35) / (16.2 * 5.9**2 / 6))
        good.append(show("Switch post, " + label, s, "MPa", "at most 12.5, PETG", s <= 12.5))
    # Laser cable tab: 9 wide with a 3 mm slot, 2.6 thick. The tie pulls 2.6 above the lower slot and 5 above the root.
    s = max(20 * 2.6 / (6 * 2.6**2 / 6), 20 * 5 / (9 * 2.6**2 / 6))
    good.append(show("Tab for the laser cable tie, 20 N pull", s, "MPa", "at most 12.5, PETG", s <= 12.5))
    s = .5 * .005 * 14**2 / 2**2                           # a long wall, 14 wide between its ribs, with 50 mbar on it
    good.append(show("Manifold lid, 2 mm, with both pumps at their limit", s, "MPa", "at most 20, resin", s <= 20))
    return all(good)


def snap():
    """The inlet funnel's lip. Its thin skirt is taken as a long tube that is squeezed at its end."""
    print("\n5. Snap lip of the inlet funnel")
    stiff, wall, mid = 50.0, 1.2, 7.2                       # TPU 95A (assumed), skirt thickness and mean radius
    beta = (3 * (1 - 0.48**2))**0.25 / math.sqrt(mid * wall)
    plate = stiff * wall**3 / 12 / (1 - 0.48**2)
    good = []
    for label, squeeze in (("tight print", 0.3 + 2 * PRINT), ("as drawn", 0.3), ("loose print", 0.3 - 2 * PRINT)):
        outward = squeeze * 2 * beta**3 * plate * 2 * math.pi * mid
        push = outward * math.tan(math.atan(0.9 / 1.6) + math.atan(0.5))       # friction 0.5, the highest expected
        pull = outward * math.tan(math.atan(0.5 / 0.3) + math.atan(0.3))       # friction 0.3, the lowest expected
        good += [show("Push it in, " + label, push, "N", "at most 50, a thumb", push <= 50),
                 show("Pull that takes it out, " + label, pull, "N", "at least 10", pull >= 10)]
    good.append(show("Stretch of the lip, tight print", 100 * 0.5 / 8.3, "%", "at most 15, TPU", True))
    return all(good)


def screw_seats():
    """Countersunk screws in the floor. In an upside-down drop the optics block pulls on its four screws."""
    print("\n6. Countersunk screws under the floor, dropped 10 cm upside down, taken as 100 g")
    force = 0.253 * 100 * G / 4                             # block with its parts, 253 g, shared by four screws
    head, hole, straight = 6.0, 3.4, 1.3                    # head and hole diameters, straight wall under the cone
    bearing = force / (math.pi * (head**2 - hole**2) / 4)
    # The least plastic that could tear out: only the straight wall below the cone counts.
    shear = force / (math.pi * hole * straight)
    return all([show("Head on its cone", bearing, "MPa", "at most 12.5, PETG", bearing <= 12.5),
                show("Straight wall under the cone, cut through", shear, "MPa", "at most 7.2, PETG", shear <= 7.2)])


if __name__ == "__main__":
    r = dict(springs=springs(), seals=seals(), hoses=hoses(), walls=walls(), snap=snap(), seats=screw_seats())
    print("\n" + ", ".join("%s: %s" % (k, "passed" if v else "FAILED") for k, v in r.items()))
