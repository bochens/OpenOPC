"""OpenOPC Micro with one curved mirror: a 10 mW laser, one lens in the beam, one ordinary photodiode.

Lengths in mm from the crossing. The laser runs along +x, the air along z, the mirror sits at -y, the photodiode at +y.
"""
import math

import numpy as np

from common import Instrument

ins = Instrument("OpenOPC Micro", claimed=(0.3, 40))
put = ins.put
SLOT = 1.6, 0.8                                        # along the laser, across it

ins.speed = put("air speed at the light, mean", 3.3, "calculated", "airflow simulation, scaled to 2.7 m/s in the slot", "m/s")
ins.speed_range = put("air speed, slowest and fastest place", (1.2, 4.8), "calculated", "airflow simulation, scaled to 2.7 m/s in the slot", "m/s")
ins.stream_along_mm = put("air stream along the laser", 1.4, "calculated", "airflow simulation", "mm")
ins.stream_mm = put("air stream across the light", 0.93, "calculated", "airflow simulation", "mm")
ins.flow = put("sampled air", SLOT[0] * SLOT[1] * 2.7, "calculated", "slot area times 2.7 m/s, which the fan can hold", "cm3/s")

ins.lasers = [dict(name="red", nm=660,
                   power_w=put("laser power at the air", 0.0074, "calculated", "8.5 mW from the diode, lenses 0.97 and 0.92, edges 0.98 (edges assumed)", "W"),
                   across_mm=put("light sheet, half across", 1.02, "calculated", "4.02 mm lens, 25 degree diode, focused 110 mm ahead", "mm"),
                   thick_um=put("light sheet, half thickness", 13.7, "calculated", "9 degree diode, 50 mm cylinder lens", "um"))]

MIRROR = put("air to mirror", 18.2, "drawn", "housing", "mm")
CHIP = put("air to photodiode chip", 4.0, "drawn", "housing", "mm")
RADIUS = put("mirror radius", 20.0, "data sheet", "25 mm mirror", "mm")
OPEN = put("mirror's open radius", 11.0, "drawn", "cone in the block, 22 mm wide", "mm")
REFLECT = put("mirror reflects", 0.85, "assumed", "bare or protected aluminium")
WINDOW = put("photodiode case lets through", 0.94, "assumed", "clear epoxy, one surface")
TIP = put("slot tip above the beam", 3.0, "drawn", "housing", "mm")
CUP = put("cup mouth below the beam", 3.0, "drawn", "housing", "mm")


def blocked(p, q):
    """True where the straight way from p to q goes through the slot's tip or the catch cup."""
    bad = np.zeros(len(p), bool)
    for t in np.linspace(0, 1, 121):
        x, y, z = abs(p + t * (q - p)).T
        up = (p + t * (q - p))[:, 2]
        bad |= (up > TIP) & (y < np.minimum(1.2 + 0.31 * (z - TIP), 2.5)) & (x < np.minimum(1.6 + 0.69 * (z - TIP), 4.5))
        bad |= (up < -CUP) & (y < np.minimum(2.2 + 0.27 * (z - CUP), 3.2)) & (x < np.minimum(4.6 + 0.16 * (z - CUP), 5.2))
    return bad


def sees(d, at):
    """Share of the light along each direction that ends on the chip, by the mirror or straight."""
    n = len(d)
    p = np.tile(at, (n, 1)).astype(float)
    c = np.array([0, RADIUS - MIRROR, 0.0])            # middle of the mirror's ball
    b = (p - c) @ np.eye(3) * d
    b = b.sum(1)
    t = -b + np.sqrt(b * b - ((p - c)**2).sum(1) + RADIUS**2)
    h = p + t[:, None] * d
    normal = (c - h) / RADIUS
    r = d - 2 * (d * normal).sum(1)[:, None] * normal
    land = h + ((CHIP - h[:, 1]) / np.maximum(r[:, 1], 1e-6))[:, None] * r
    half = 1.325                                       # the chip is 2.65 mm square
    ok = (np.hypot(h[:, 0], h[:, 2]) < OPEN) & (h[:, 1] < c[1]) & (r[:, 1] > 0) & (abs(land[:, 0]) < half) & (abs(land[:, 2]) < half)
    i = np.where(ok)[0]
    ok[i] &= ~blocked(p[i], h[i]) & ~blocked(h[i], land[i])
    straight = p + ((CHIP - at[1]) / np.maximum(d[:, 1], 1e-6))[:, None] * d
    direct = (d[:, 1] > 0) & (abs(straight[:, 0]) < half) & (abs(straight[:, 2]) < half)
    return WINDOW * (REFLECT * ok + direct)


RF = 1e6
ins.detectors = [dict(name="photodiode", sees=sees, stray_traced_w=put("stray light, traced", 1.7e-9, "calculated", "ray trace of the drawn parts, dusty lens, glass and mirror", "W"),
                      amps={"red": put("photodiode", 0.41, "data sheet", "BPW34 curve at 660 nm", "A/W")},
                      rf=put("feedback resistor", RF, "drawn", "schematic", "ohm"),
                      cf=put("feedback capacitor", 1.5e-12, "drawn", "1 pF and 0.5 pF of board", "F"),
                      cin=put("input capacitance", 37e-12, "data sheet", "BPW34 at 5 V, 25 pF, plus amplifier and board 12 pF", "F"),
                      en=put("amplifier voltage noise", 5e-9, "data sheet", "OPA365", "V/rtHz"),
                      gbw=put("amplifier speed", 50e6, "data sheet", "OPA365 gain bandwidth", "Hz"),
                      poles=[put("filter", 400e3, "drawn", "schematic", "Hz")],
                      full_a=put("largest photocurrent", 30e-6, "calculated", "low gain path, detector board", "A"))]
put("collection", "ray trace of the mirror, the bare chip, the slot's tip and the cup", "drawn", "sees() in this file")
ins.find = put("finding filter, samples added up", (4, 4), "drawn", "to be set in Micro's firmware")
ins.measure = put("height filter, samples added up", (2,), "drawn", "to be set in Micro's firmware")
ins.floor_a = put("lowest threshold", 0.0, "drawn", "none: the threshold follows the measured noise", "A")
ins.sample_hz = put("samples per second", 1e6, "drawn", "processor's converter", "1/s")
ins.size_rule, ins.size_channel = "table", 0
