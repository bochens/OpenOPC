"""How much light the laser of the OpenOPC Nano still gives when the air around it is warm, for two ways to set its current limit.

The current at which a laser diode starts to emit laser light rises with temperature. The numbers come from the curves in the
maker's data sheet (threshold and operating current, 25 to 70 C). The laser runs warmer than the air by the amount from heat.py.
Calculated, not measured.   python3 laser_warmth.py
"""
import math

ROOM, WARMER = 25.0, 13.0          # C: where the diode is measured, and how much the laser is above the air in usual running
CURVE = {25: 18.5, 30: 19.2, 40: 21.0, 50: 23.3, 60: 26.5, 70: 30.4}      # mA, threshold read from the maker's curves
RISE = 45 / math.log(CURVE[70] / CURVE[25])                               # C for a factor of 2.72, used for all diodes
DIODES = {"typical": (18.5, 0.95, 2.1), "weak": (22.0, 0.70, 2.5), "strong": (15.0, 1.20, 2.0)}   # threshold mA, mW per mA, volts
WANTED, BURNS = 5.0, 10.0          # mW: set point, and the most the diode may ever give
SERIES = 1 + 3.3 + 68 + 0.5        # ohm between the 5 V input and the laser (R27, R40, R43, switches)
AIR = (15, 20, 25, 30, 35, 40, 45)


def threshold(at_room, case):
    return at_room * math.exp((case - ROOM) / RISE)


def light(diode, limit, air, volts=4.75):
    """mW with the brightness held at WANTED, as far as the current limit and the 5 V supply allow."""
    start, slope, drop = DIODES[diode]
    most = min(limit, 1000 * (volts - drop) / SERIES)
    return min(WANTED, max(0.0, slope * (most - threshold(start, air + WARMER))))


def limits(diode):
    start, slope, _ = DIODES[diode]
    need = start + WANTED / slope
    return {"limit for 6 mW at 25 C": start + 6 / slope, "limit 6 mA above need": min(33.0, need + 6)}


def main():
    worst = max(abs(threshold(CURVE[25], t) - i) for t, i in CURVE.items())
    print("Threshold rises 2.72 times in %.0f C. This fits the maker's curve to within %.1f mA." % (RISE, worst))
    print("\nLight in mW with the brightness held at %.0f mW, 4.75 V supply. The laser is %.0f C warmer than the air." % (WANTED, WARMER))
    print("%-9s%-26s%7s  " % ("diode", "rule for the limit", "mA") + "".join("%6d C" % a for a in AIR) + "   most in a fault, 15 C")
    for d in DIODES:
        for rule, limit in limits(d).items():
            start, slope, _ = DIODES[d]
            fault = slope * (limit - threshold(start, 15))
            print("%-9s%-26s%7.1f  " % (d, rule, limit) + "".join("%8.1f" % light(d, limit, a) for a in AIR)
                  + "   %4.1f mW%s" % (fault, "  (above the %.0f mW that the diode survives)" % BURNS if fault > BURNS else ""))
    print("\nA fault here means that the processor asks for full current just after switching on in a cool room. The light stays inside")
    print("the closed housing. The firmware must switch off when the monitor photodiode reads 1.3 times its set value.")


if __name__ == "__main__":
    main()
