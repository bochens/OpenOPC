"""Springs, seals and thin parts of OpenOPC Micro, by hand formulas. Units: mm, N, MPa, g. Run: python3 parts_loads.py"""
import math
G = 9.81; ERR = 0.3                                              # print and mounting error on a gap, mm (assumed)
RES = {}
def show(group, name, value, unit, limit, ok):
    RES.setdefault(group, []).append((name, round(value, 2) if isinstance(value, float) else value, unit, limit, bool(ok)))
    print("  %-66s %8s %-4s limit %-26s %s" % (name, round(value, 2) if isinstance(value, float) else value, unit, limit, "ok" if ok else "FAIL")); return ok

print("1. Spring under the laser: Lee Spring LC 020B 01 S, 6.35 mm long, solid at 2.72 mm, 3.065 N/mm")
K, FREE, SOLID = 3.065, 6.35, 2.72
short, rest, long_ = 3.17, 3.90, 4.63                            # from moving_parts.py: laser tilted 2 degrees, every direction
for l in (short, rest, long_): print("  length %.2f mm: %.1f N" % (l, K * (FREE - l)))
show("springs", "Travel left before the spring is solid, laser tilted 2 degrees", short - SOLID, "mm", "at least 0.2", short - SOLID >= .2)
show("springs", "Travel left before it stops pushing", FREE - 0.5 - long_, "mm", "at least 0.2, spring 0.5 short", FREE - .5 - long_ >= .2)
m = 0.0255                                                       # kg, laser holder, sleeve and wheel, from the drawn volumes
hold = K * (FREE - long_) * 0.5 / (m * G)                        # the side screw gets half of the push, the top one 0.87
show("springs", "Knock that would lift the laser off its side screw", hold, "g", "at least 10", hold >= 10)
show("springs", "Largest push, laser tilted 2 degrees", K * (FREE - short), "N", "at most 11.1, maker's load", K * (FREE - short) <= 11.1)

GAP = 1.1                                                        # switch to the bottom of the pad's seat, mm
ARM = 5 / .38                                                    # N per mm at the pad, from the stress calculation of the drawn trap
COVER = 50 / .43                                                 # N per mm, from the thumb test of the cover
PUSH = 0.74                                                      # N, most the switch needs to close, maker's data
print("2. Seals: sponge and rubber, squeeze at the drawn gap, and with the gap 0.3 mm wider or tighter")
for name, thick, gap, err, lo, hi in (("Photodiode gasket, 1.5 mm sponge", 1.5, .7, .15, 25, 70), ("Fan gasket, 1 mm sponge", 1.0, .6, .2, 10, 70), ("Fan outlet seal, 2 mm sponge", 2.0, 1.2, ERR, 15, 65),  ("Foam ring behind the mirror, 2 mm sponge, inner edge", 2.0, .75, ERR, 30, 80), ("Pad under the board, 3 mm sponge, fan 0.5 mm taller or shorter", 3.0, 1.6, .7, 5, 75),
                                  ("Switch pads, 1.5 mm rubber", 1.5, GAP, ERR, 5, 50)):
    a, b, c = (100 * (1 - g / thick) for g in (gap + err, gap, gap - err))
    show("seals", name + ": least, drawn, most", "%.0f, %.0f, %.0f" % (a, b, c), "%", f"{lo} to {hi}", a >= lo - .01 and c <= hi + .01)
lift = 0.8 + 0.12 + (1.5 - GAP) + ERR
show("seals", "Cover lift at which a cover switch has surely opened", lift, "mm", "at most 1.7, laser safety", lift <= 1.7)
pin = 0.2 - (GAP + ERR - 1.5) - 0.19                             # lowest working point is 0.2 mm above the case; 0.19 mm: the pin sinks into the rubber
show("seals", "Spare pin travel of the cover switches, loosest build", pin - PUSH / COVER, "mm", "at least 0.05", pin - PUSH / COVER >= .05)
show("seals", "Spare pin travel of the trap switch, loosest build, arm bends", pin - PUSH / ARM, "mm", "at least 0.05", pin - PUSH / ARM >= .05)

print("3. Thin parts under load")
def bend(f, arm, w, t): return f * arm / (w * t * t / 6)
E_, S = 1.1, 18 / (2 * 9 * 1.5)                                  # 30 Shore A silicone, 6 x 3 mm pad
pad = lambda squeeze: E_ * squeeze * (1 + 2 * S * S) * 18
for lab, sq in (("drawn", 1 - GAP / 1.5), ("tightest build", 1 - (GAP - ERR) / 1.5)): print("  rubber pad, %s: %.1f N" % (lab, pad(sq)))
f = (1.5 - GAP + ERR) / (1 / ARM + 1 / (pad(.4) / .6)); print("  the trap's arm gives way too, so its switch pad pushes with %.1f N at most" % f)
g = (1.5 - GAP + ERR) / (1 / ARM + 1 / (2 * pad(.4) / .6)); show("walls", "The same with rubber twice as stiff", 8.2 * g / 5, "MPa", "at most 12.5, PETG", 8.2 * g / 5 <= 12.5)
show("walls", "Trap arm under its switch pad, tightest build", 8.2 * f / 5, "MPa", "at most 12.5, PETG", 8.2 * f / 5 <= 12.5)
pin_ = f / 3 * 2.9 / (0.9 * 0.4**2 / 6); print("  the three bent pins of the trap switch alone would carry that at %.0f MPa, too close to the yield of brass" % pin_)
s = f / (2 * math.pi * 1.0**2); show("walls", "Epoxy in the two 2 mm holes of the trap switch, same push", s, "MPa", "at most 5, epoxy on a board", s <= 5)
s = 20 * 8.6 / (math.pi / 32 * (5.6**4 - 2.1**4) / 5.6); show("walls", "One board post taking a whole 20 N push on the USB plug", s, "MPa", "at most 12.5, PETG", s <= 12.5)
s = bend(10, 28, 40, 1.6); show("walls", "Main board, 10 N sideways on the USB plug", s, "MPa", "at most 60, chip capacitors", s <= 60)
tau = 4.4 * math.pi * 2.5 * 6.0; show("walls", "Pull that strips a 2.5 mm screw from the plastic", tau, "N", "at least 100", tau >= 100)
s = K * (FREE - short) / (1.5 * 4.6); show("walls", "Laser sleeve under the spring cap, press", s, "MPa", "at most 12.5, PETG", s <= 12.5)
F = 12.5 * 17 * 1.1 * 2; show("walls", "Push on the trap's cap the 1.1 mm front wall can take", F, "N", "at least 50", F >= 50)
if __name__ == "__main__":
    print("\n" + ", ".join(k + ": " + ("passed" if all(r[4] for r in v) else "FAILED") for k, v in RES.items()))
