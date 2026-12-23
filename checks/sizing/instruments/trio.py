"""OpenOPC Trio: green, red and violet sheets, five plain photodiodes and one avalanche photodiode for violet."""
import math

from common import Instrument, cone

ins = Instrument("OpenOPC Trio", claimed=(0.15, 10))
put = ins.put
ins.speed = put("air speed", 80.0, "calculated", "nozzle at 3.85 kPa, airflow simulation", "m/s")
ins.flow = put("sampled air", 0.41, "calculated", "airflow simulation", "cm3/s")
ins.stream_mm = put("particle stream", 0.072, "calculated", "airflow simulation", "mm")
wide = put("light sheets, half across", 0.125, "calculated", "50 mm lenses", "mm")
ins.lasers = [dict(name=n, nm=nm, power_w=put(f"{n} power at the air", p, "calculated", "diode, lenses 0.97 and 0.92 twice, two mirrors 0.88 (green, violet)", "W"),
                   across_mm=wide, thick_um=put(f"{n} sheet, half thickness", t, "calculated", "50 mm lenses", "um"), down_mm=put(f"{n} sheet position", z, "drawn", "along the air", "mm"))
              for n, nm, p, t, z in (("green", 520, 0.025, 18.0, 0.0), ("red", 658, 0.045, 20.0, 0.2), ("violet", 405, 0.120, 15.0, 0.4))]
PLAIN = put("plain photodiode, A/W", {"green": 0.33, "red": 0.44, "violet": 0.20}, "data sheet", "S5971 graph; violet read off roughly")
LENS = put("side lenses pass", 0.92, "data sheet", "coated lens pair")
GAIN = put("violet detector gain", 10, "drawn", "set by its supply")
QE = put("violet electrons per photon", 0.60, "assumed", "avalanche photodiode graph")
AMP = dict(rf=put("feedback resistor", 200e3, "drawn", "amplifier design", "ohm"), cf=put("feedback capacitor", 0.4e-12, "drawn", "amplifier design", "F"),
           en=3.3e-9, gbw=900e6, poles=[1.4e6, 1.4e6], full_a=put("largest photocurrent", 1.45 / 200e3, "calculated", "1.45 V of room", "A"), adc_a=put("converter noise", 58e-6 / 2.7 / 200e3, "calculated", "94 dB converter", "A"))


VIOLET = put("stray light on the violet detector, traced", 0.8e-9, "calculated", "ray trace of the drawn parts, worst of eight cases", "W")
OTHERS = put("stray light on each other detector, traced", 41e-9, "calculated", "ray trace of the drawn parts, largest of the five with poorly polished lenses", "W")


def at(deg):
    return math.cos(math.radians(deg)), math.sin(math.radians(deg)), 0


RING = put("ring's share past the trap tube and chip", {"green": 0.42, "red": 0.40, "violet": 0.37}, "calculated", "ray trace of the drawn lenses and parts, trio/analysis/ray_trace.py")
SIDE = put("side sensors' share past the spacer tube", 0.89, "calculated", "ray trace of the drawn lenses and parts, trio/analysis/ray_trace.py")


def plain(name, sees, amps=PLAIN):
    return dict(name=name, sees=sees, stray_traced_w=OTHERS, amps=amps, cin=8e-12, **AMP)


ins.detectors = [
    dict(name="violet lens", sees=cone((0, -1, 0), 50, LENS), gain=GAIN, excess=GAIN**0.3, stray_traced_w=VIOLET, amps={"violet": put("violet filter passes", 0.79, "data sheet", "filter") * QE * 405 / 1239.8}, cin=16e-12, **AMP),
    plain("ring", cone((1, 0, 0), 18, LENS * RING["green"], 12), {c: PLAIN[c] * RING[c] / RING["green"] for c in PLAIN}),
    plain("45 degrees", cone(at(45), 13.3, LENS * SIDE)),
    plain("90 degrees", cone(at(90), 13.3, LENS * SIDE)),
    plain("135 degrees", cone(at(135), 13.3, LENS * SIDE)),
    plain("tilted", cone((0, math.cos(math.radians(35)), -math.sin(math.radians(35))), 13.3, LENS * SIDE))]
put("extra noise from gain", "gain to the power 0.3", "assumed", "maker's figure for red, used for violet")
ins.find = put("finding filter", "matched", "assumed", "digital filter shaped like the flash, not written yet")
ins.sample_hz = put("samples per second", 3e6, "drawn", "converter", "1/s")
ins.size_rule, ins.size_channel = "fit", 0
