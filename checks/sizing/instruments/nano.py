"""OpenOPC Nano, 42.6 x 33 x 12 mm version, with the numbers of its drawing, schematic and light estimate.

Axes of this file (the shared ones): laser +x, air +z, circuit board and photodiode at +y.
Environment variables CHIP_X and CHIP_Y (mm) move the photodiode, for comparing positions.
FACING says where the openings face: side (the standard case), up or down.
"""
import os

import numpy as np

from common import Instrument

ins = Instrument("OpenOPC Nano", claimed=(float(os.environ.get("LOW", 0.35)), 10))
put = ins.put
CHIP_X = put("photodiode centre downstream along the laser", float(os.environ.get("CHIP_X", 2.2)), "drawn", "board layout", "mm")
CHIP_Y = put("air to photodiode chip", float(os.environ.get("CHIP_Y", 3.2)), "drawn", "package front at 2.6 mm; 0.6 mm to the chip is assumed, the data sheet does not give it", "mm")
WX = CHIP_X

ins.speed = put("air speed, mean", 1.1, "calculated", "airflow simulation, at the speed that the firmware holds", "m/s")
ins.speed_range = put("air speed, slowest and fastest place", (0.68, 1.46), "calculated", "airflow simulation, at the speed that the firmware holds", "m/s")
ins.flow = put("sampled air", 0.33, "calculated", "airflow simulation, at the speed that the firmware holds", "cm3/s")
ins.stream_mm = put("air stream", 0.6, "data sheet", "3D printer nozzle", "mm")
ins.lasers = [dict(name="red", nm=655,
                   power_w=put("laser power at the air", 0.0021, "calculated", "5 mW diode, slit and rod by wave and ray calculation, 0.92 each for lens, rod and dust (assumed)", "W"),
                   across_mm=put("light sheet, half across", 0.99, "calculated", "gives the calculated brightness at the middle; the real sheet is flatter and ends at 0.7 mm", "mm"),
                   thick_um=put("light sheet, half thickness", 10.4, "calculated", "wave calculation, 12.2 um at half brightness, for a lens of 4 mm focal length; 2.5 to 4.6 mm pass as well", "um"))]


def sees(d, at):
    """The 2.65 mm chip through the window of the light path cover, past the nozzle's tip and cone."""
    t = (CHIP_Y - at[1]) / np.where(d[:, 1] > 1e-6, d[:, 1], np.nan)
    q = at + t[:, None] * d
    ok = (abs(q[:, 0] - CHIP_X) < 1.325) & (abs(q[:, 2]) < 1.325)
    w = at + (2.0 - at[1]) / (CHIP_Y - at[1]) * (q - at)                 # window: 4.2 x 4.7 mm, 2 mm from the air
    ok &= (abs(w[:, 0] - WX) < 2.1) & (w[:, 2] > -1.875) & (w[:, 2] < 2.825)
    for k in np.linspace(0, 1, 60):
        p = at + k * (q - at)
        ok &= ~((p[:, 2] < -1.5) & (np.hypot(p[:, 0], p[:, 1]) < np.minimum(0.5 - 1.2 * (p[:, 2] + 1.5), 3.4)))
    return ok.astype(float)


ins.detectors = [dict(name="photodiode", sees=sees, stray_traced_w=put("stray light, traced", 50e-9, "calculated", "ray trace of the drawn parts, nano/analysis/stray_light.py", "W"),
                      amps={"red": put("photodiode", 0.40, "data sheet", "BPW 34 S curve at 655 nm", "A/W")},
                      rf=put("feedback resistor", 4.02e6, "drawn", "schematic R12", "ohm"), cf=put("feedback capacitor", 0.5e-12, "drawn", "schematic C22", "F"),
                      cin=put("input capacitance", 48e-12, "data sheet", "photodiode 40 pF at 1 V, amplifier 8 pF", "F"),
                      en=put("amplifier voltage noise", 5e-9, "data sheet", "OPA365", "V/rtHz"),
                      gbw=put("amplifier speed", 50e6, "data sheet", "OPA365", "Hz"),
                      poles=[put("filter 1", 451e3, "drawn", "schematic R15, C26", "Hz"), put("filter 2", 625e3, "data sheet", "TLV9062 at a gain of 16", "Hz"),
                             put("filter 3", 1.06e6, "drawn", "schematic R16, C28", "Hz")],
                      adc_a=put("converter noise per sample", 1.9e-11, "assumed", "1.5 steps of 12 bits, behind a gain of 16", "A"),
                      full_a=put("largest photocurrent", 0.45e-6, "calculated", "low gain path, 2.15 V over 4.02 Mohm, less 0.08 uA of steady light", "A"))]
put("collection", "bare chip seen through the window in the light path cover, past the air nozzle", "drawn", "3D model")
ins.find = put("finding filter, samples added up", (8, 8), "drawn", "firmware/core/detector.c")
ins.measure = put("height filter, samples added up", (4,), "drawn", "firmware/core/detector.c")
ins.floor_a = put("lowest threshold", 0.05e-9, "assumed", "a setting; low enough that the noise decides", "A")
ins.sample_hz = put("samples per second", 1e6, "drawn", "processor's converter", "1/s")
ins.size_rule, ins.size_channel = "table", 0
ins.classes = put("size classes", (0.35, 1.0, 2.5, 5.0, 10.0), "drawn", "wide on purpose: made for PM10, not for fine sizing", "um")
ins.claims_pm = 10
# The air flow results are for particles as dense as water (their air-equivalent size). An outdoor particle, 1.65 g/cm3, falls and drifts like
# one that is 1.285 times larger. The two tables below use air-equivalent sizes. gets_in and faster use real sizes, as this test does.
WATER = 1.65**0.5
NOZZLE = ((0.5, 1, 2.5, 5, 10, 20, 40), (0.925, 0.927, 0.927, 0.927, 0.888, 0.669, 0.288))
# What reaches the nozzle depends on where the openings face, because large particles fall while they drift in.
# side: average over still air and draughts of 0.1 and 0.3 m/s, with the lid or the plug on top. down: still air, its worst case.
INLET = {"up": ((1, 20), (1, 1)),
         "side": ((1, 2.5, 5, 7, 10, 15, 20, 21), (0.99, 0.97, 0.89, 0.795, 0.595, 0.2, 0.005, 0)),
         "down": ((1, 2.5, 5, 7), (0.986, 0.952, 0.49, 0))}
FACING = os.environ.get("FACING", "side")


def shares(facing):
    """Real sizes, and the share of them that gets through the inlet and the nozzle."""
    d = np.array([0.5, 1, 2.5, 4, 5, 6, 7, 8.5, 10, 12, 15, 20, 30])
    share = np.interp(np.log(d), np.log(NOZZLE[0]), NOZZLE[1]) * np.interp(np.log(d), np.log(INLET[facing][0]), INLET[facing][1])
    return tuple(float(x) for x in d / WATER), tuple(float(x) for x in share)


ins.gets_in = put(f"share that gets through inlet and nozzle, by real size, openings facing {FACING}", shares(FACING), "calculated", "airflow simulation")
ins.faster = put("speed of large particles against small ones, by real size", (tuple(d / WATER for d in (1, 2.5, 5, 10)), (1.0, 1.04, 1.17, 1.54)), "calculated", "airflow simulation")
