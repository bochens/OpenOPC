"""OpenOPC Micro detector board: do small and large particles both fit the amplifiers?

Calculated from data sheet values and micro/analysis/pulse_height_table.csv. Nothing is measured.
Needs numpy only. Run: python micro/electronics/analysis/ranges.py
"""
import csv
import pathlib
import sys

import numpy as np

HERE = pathlib.Path(__file__).resolve()
sys.path.insert(0, str(HERE.parents[3] / "electronics" / "analysis"))
import frontend as light  # noqa: E402  the same amplifier formulas as OpenOPC Light

K, T, Q = light.K, light.T, light.Q
f = light.f
AMP = light.OPAMPS["OPA365"]
RF, CF = 1e6, 1.6e-12               # 1 pF fitted plus about 0.6 pF in the limiting diodes (BAV199, two in series) and the board
C_PD = 25e-12                       # BPW34 at 3 V
GAIN = 16                           # second stage of HIGH
R_SENSE, C_SENSE, G_T = 1e3, 1e-9, 40.0      # LARGE: photodiode current through 1 kohm with 1 nF across it, then 40 times
EN_T, GBW_T = 10e-9, 10e6           # TLV9062
ADC_LSB = 3.3 / 4096
ADC_NOISE = 1.0 * ADC_LSB           # assumed: one step rms for the converter and its pin
STRAY = 3.2e-9                      # A, 7.8 nW of stray light: the ray trace with dusty parts gives 2.1 nW

post = 1 / np.sqrt(1 + (f / 418e3) ** 2)


def rms(density):
    return np.sqrt(np.trapezoid((density * post) ** 2, f))


own = np.hypot.reduce(light.noise(AMP, C_PD, RF, CF, STRAY))
roll = 1 / np.sqrt(1 + (2 * np.pi * f * R_SENSE * C_SENSE) ** 2)
zt = abs(light.loop(AMP, C_PD, RF, CF)[0]) / RF
# the noise voltage of the sense resistor pushes current through the photodiode's own capacitance
back = rms(np.sqrt(4 * K * T * R_SENSE) * roll * 2 * np.pi * f * C_PD * zt)
small = np.hypot(own, back)
_, _, margin = light.loop(AMP, C_PD, RF, CF)
bw_t = 1 / np.sqrt(1 + (f / (GBW_T / G_T)) ** 2)
large = np.hypot.reduce([rms(np.sqrt(4 * K * T * R_SENSE) * roll * bw_t), rms(EN_T * bw_t), rms(np.sqrt(2 * Q * STRAY) * R_SENSE * roll * bw_t)]) / R_SENSE

per_a = {"HIGH": RF * GAIN, "LOW": RF, "LARGE": R_SENSE * G_T}
swing = {"HIGH": 2.8, "LOW": 0.9, "LARGE": 2.7}          # LOW: straight up to about 0.9 V, then the diodes take over
noise = {"HIGH": np.hypot(small, ADC_NOISE / per_a["HIGH"]), "LOW": np.hypot(small, ADC_NOISE / per_a["LOW"]), "LARGE": np.hypot(large, ADC_NOISE / per_a["LARGE"])}
full = {k: swing[k] / per_a[k] for k in per_a}

table = list(csv.DictReader(open(HERE.parents[2] / "analysis" / "pulse_height_table.csv")))
size = np.array([float(r["diameter_um"]) for r in table])
signal = np.maximum.accumulate(np.array([float(r["psl_nA"]) for r in table])) * 1e-9


def size_at(current):
    return np.interp(np.log(current), np.log(signal), size)


if __name__ == "__main__":
    print(f"First amplifier: phase margin {margin:.0f} degrees, height kept for a 10 us scatter signal {100 * light.pulse_height(AMP, C_PD, RF, CF, 10e-6):.0f}%")
    print(f"Noise: amplifier, its resistor and stray light {own * 1e9:.2f} nA, sense resistor through the photodiode {back * 1e9:.2f} nA")
    print("\nsignal   noise nA   full scale uA   5-sigma size um   largest size um (PSL)")
    for name in noise:
        print(f"{name:7} {noise[name] * 1e9:8.2f} {full[name] * 1e6:13.2f} {size_at(5 * noise[name]):15.2f} {size_at(full[name]):17.1f}")
    print("\nWhere one signal hands over to the next, at 70% of the first one's full scale")
    for a, b in (("HIGH", "LOW"), ("LOW", "LARGE")):
        i = 0.7 * full[a]
        print(f"  {a} to {b}: {i * 1e6:.2f} uA, {size_at(i):.1f} um, {i / noise[b]:.0f} times the noise")
