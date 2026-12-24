"""OpenOPC Trio: green, red and violet sheets, five plain photodiodes and one avalanche photodiode for violet.

VIOLET=plain in the environment puts a plain photodiode in place of the avalanche one: cheaper, and no high voltage.
"""
import math
import os

import numpy as np

from common import Instrument

ins = Instrument("OpenOPC Trio", claimed=(0.15, 20))
put = ins.put
ins.speed = put("air speed", 80.0, "calculated", "round 0.45 mm nozzle, airflow simulation", "m/s")
ins.flow = put("sampled air", 2.1, "calculated", "airflow simulation", "cm3/s")
ins.stream_mm = put("particle stream", 0.19, "calculated", "airflow simulation", "mm")
wide = put("light sheets, half across", 0.25, "calculated", "50 mm lenses", "mm")
ins.lasers = [dict(name=n, nm=nm, power_w=put(f"{n} power at the air", p, "calculated", "diode, lenses 0.97 and 0.92 twice, two mirrors 0.88 (green, violet)", "W"),
                   across_mm=wide, thick_um=put(f"{n} sheet, half thickness", t, "calculated", "50 mm lenses", "um"), down_mm=put(f"{n} sheet position", z, "drawn", "along the air", "mm"))
              for n, nm, p, t, z in (("green", 520, 0.025, 18.0, 0.0), ("red", 658, 0.045, 20.0, 0.2), ("violet", 405, 0.120, 15.0, 0.4))]
PLAIN = put("plain photodiode, A/W", {"green": 0.33, "red": 0.44, "violet": 0.20}, "data sheet", "S5971 graph; violet read off roughly")
LENS = put("side lenses pass", 0.92, "data sheet", "coated lens pair")
WIDE = put("violet lens pair passes, traced", 0.79, "calculated", "ray trace of the two violet lenses with their curves, one of them estimated")
CHEAP = os.environ.get("VIOLET") == "plain"
GAIN = 1 if CHEAP else put("violet detector gain", 10, "drawn", "set by its supply")
QE = 0.17 * 1239.8 / 405 if CHEAP else put("violet electrons per photon", 0.51, "data sheet", "S12053-10 graph at 405 nm")
if CHEAP:
    put("violet photodiode, A/W", 0.17, "data sheet", "S5821-02 graph at 405 nm")


def amp(name, ohm, farad):
    """First amplifier. Largest current and converter noise follow from 1.45 V of room and a 94 dB converter."""
    return dict(rf=put(f"{name}, feedback resistor", ohm, "drawn", "trio/electronics", "ohm"), cf=put(f"{name}, feedback capacitor", farad, "drawn", "trio/electronics", "F"),
                en=3.3e-9, gbw=900e6, poles=[1.4e6, 1.4e6], full_a=1.45 / ohm, adc_a=58e-6 / 2.7 / ohm)


STRAY = put("stray light on each detector, traced", {"violet lens": 3.54e-9, "ring": 2.63e-9, "45 degrees": 7.65e-9, "90 degrees": 54e-9, "135 degrees": 163e-9, "tilted": 128e-9},
            "calculated", "ray trace of the drawn parts, worst case of each, beams aimed", "W")
OFF = (0, 0.1, 0.2, 0.3, 0.4, 0.5, 0.6)                # mm off the middle, along the beams
KEEP = {"ring": (0.40, 0.40, 0.395, 0.375, 0.35, 0.33, 0.30), "side": (0.889, 0.888, 0.882, 0.872, 0.857, 0.83, 0.77), "violet": (0.81, 0.81, 0.807, 0.793, 0.208, 0.014, 0)}
put("share of the light kept for a particle off the middle", KEEP, "calculated", "ray trace of the drawn lenses")


def lens(axis, half, far, keep, passes, hole=0.0):
    """A lens that stays where it is, so a particle off the middle is seen under slightly other angles. Angles in degrees, far in mm."""
    n = np.asarray(axis, float) / np.linalg.norm(axis)
    outer, inner = far * math.tan(math.radians(half)), far * math.tan(math.radians(hole))

    def f(d, at):
        k = d @ n
        q = at + (((n * far - at) @ n) / np.where(k > 1e-3, k, 1e-3))[:, None] * d - n * far
        h = np.linalg.norm(q, axis=1)
        return passes * np.interp(abs(at[0]), OFF, KEEP[keep]) / KEEP[keep][0] * ((k > 1e-3) & (h < outer) & (h >= inner))
    return f


def at(deg):
    return math.cos(math.radians(deg)), math.sin(math.radians(deg)), 0


RING = put("ring's share past the trap tube and chip", {"green": 0.42, "red": 0.40, "violet": 0.37}, "calculated", "ray trace of the drawn lenses and parts, trio/analysis/ray_trace.py")
SIDE = put("side sensors' share past the spacer tube", 0.89, "calculated", "ray trace of the drawn lenses and parts, trio/analysis/ray_trace.py")


FAR = 11 * math.tan(math.radians(18)) / math.tan(math.radians(13.3))          # mm to the 9 mm side lenses


def plain(name, sees, ohm, farad=0.3e-12, amps=PLAIN):
    return dict(name=name, sees=sees, stray_traced_w=STRAY[name], amps=amps, cin=8e-12, **amp(name, ohm, farad))


ins.detectors = [
    dict(name="violet lens", sees=lens((0, -1, 0), 50, 4.2, "violet", WIDE), gain=GAIN, excess=GAIN**0.12, stray_traced_w=STRAY["violet lens"], amps={"violet": put("violet filter passes", 0.79, "data sheet", "filter") * QE * 405 / 1239.8}, cin=8e-12 if CHEAP else 16e-12, **amp("violet lens", 1e6 if CHEAP else 200e3, 0.3e-12)),
    plain("ring", lens((1, 0, 0), 21.6, 8.5, "ring", LENS * RING["green"], 12), 75e3, 0.8e-12, {c: PLAIN[c] * RING[c] / RING["green"] for c in PLAIN}),
    plain("45 degrees", lens(at(45), 18, FAR, "side", LENS * SIDE), 200e3),
    plain("90 degrees", lens(at(90), 18, FAR, "side", LENS * SIDE), 499e3),
    plain("135 degrees", lens(at(135), 18, FAR, "side", LENS * SIDE), 499e3),
    plain("tilted", lens((0, math.sin(math.radians(35)), -math.cos(math.radians(35))), 18, FAR, "side", LENS * SIDE), 499e3)]
if not CHEAP:
    put("extra noise from gain", "gain to the power 0.12", "data sheet", "maker's figure at 450 nm, used for 405 nm")
ins.find = put("finding filter", "matched", "assumed", "digital filter shaped like the scatter signal")
ins.sample_hz = put("samples per second", 3e6, "drawn", "converter", "1/s")
ins.size_rule, ins.size_channel = "fit", 0
ins.fit_from = put("size from all signals starts at, by the violet lens alone", 0.18, "drawn", "trio/firmware/scatter.c", "um")
