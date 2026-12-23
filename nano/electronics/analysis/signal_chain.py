"""Nano's photodiode amplifier: does a small particle stand out of the noise with the real parts?

Calculated from data sheet values, nothing measured. Needs numpy only. The amplifier model and the
op-amp data come from OpenOPC Light's electronics/analysis/frontend.py.
Run: python nano/electronics/analysis/signal_chain.py
"""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "electronics" / "analysis"))
from frontend import DIODES, OPAMPS, f, loop, noise, pulse_height  # noqa: E402

RF, CF = 4.02e6, 0.5e-12               # R12, C22
VREF, SWING = 1.0, 3.3 - 0.15          # V. The amplifier rests at 1.0 V and stays 0.15 V below its supply
GAIN_HI = 1 + 15e3 / 1e3               # R16, R17
F_LO = 1 / (2 * np.pi * 750 * 470e-12)       # R15, C26
F_GBW = 10e6 / GAIN_HI                       # TLV9062, 10 MHz
F_HI = 1 / (2 * np.pi * 15e3 * 10e-12)       # R16, C28
EN_HI = 10e-9                                # V/rtHz, TLV9062 at 10 kHz and above
LSB = 3.3 / 4096
ADC_RMS = 1.5 * LSB                    # converter noise per sample, estimate including rounding
RATE = 1e6                             # samples a second in each channel, estimate
PULSE = 19e-6                          # s, 1/e2 width, from nano/analysis/nano_model.py
STRAY = 0.07e-6 * 0.42                 # A. 0.07 uW on the photodiode (stray_light.py) at 0.42 A/W
SIGNALS = {"0.3 um bead": 0.20, "0.3 um, n = 1.45": 0.11, "0.5 um bead": 1.02, "1 um bead": 3.30}  # nA, same script
K, T, Q = 1.380649e-23, 298.0, 1.602e-19


def matched_noise(op, cd, rf, cf, stray, flicker=0.0, width=PULSE):
    """Noise in A rms after fitting the known pulse shape, seen at the high-gain converter input."""
    zt, ng, _ = loop(op, cd, rf, cf)
    en = np.exp(np.interp(np.log(f), np.log(op["en"][0]), np.log(op["en"][1])))
    first = 1 / abs(1 + 1j * f / F_LO)
    second = 1 / abs((1 + 1j * f / F_GBW) * (1 + 1j * f / F_HI))
    chain = abs(zt) * first * second                                   # V/A, before the gain of 16
    density = ((en * abs(ng)) ** 2 + (4 * K * T / rf + 2 * Q * stray) * abs(zt) ** 2) * (first * second) ** 2
    density += (EN_HI * second) ** 2 + 4 * K * T * 1e3 * second ** 2   # second amplifier and R17
    density += (ADC_RMS / GAIN_HI) ** 2 / (RATE / 2)                   # converter, as white noise
    density += (stray * flicker) ** 2 / 200e3 * chain ** 2             # laser flicker spread over 200 kHz
    s0 = width / 4                                                     # sigma of a Gaussian with this 1/e2 width
    shape = s0 * np.sqrt(2 * np.pi) * np.exp(-2 * (np.pi * f * s0) ** 2)
    use = (f < RATE / 2) & (f > 2e3)                                   # slow drift is removed with the baseline
    return 1 / np.sqrt(np.trapezoid(4 * (shape * chain) ** 2 / density * use, f))


def main():
    op, cd = OPAMPS["OPA365"], DIODES["BPW34, 1 V bias"]
    print("1. First amplifier, OPA365 with a BPW34 at 1 V and 0.07 uW of stray light")
    print("   Rf      Cf      bandwidth  phase margin  %.0f us pulse keeps  noise, all bandwidth" % (PULSE * 1e6))
    for rf, cf in ((4.02e6, 0.5e-12), (4.02e6, 0.4e-12), (4.02e6, 0.6e-12), (4.02e6, 0.25e-12), (2e6, 0.5e-12)):
        zt, _, pm = loop(op, cd, rf, cf)
        bw = f[np.argmax(abs(zt) < abs(zt[0]) / np.sqrt(2))]
        total = np.hypot.reduce(np.array(noise(op, cd, rf, cf, STRAY))) * 1e9
        print("   %.2f Mohm  %.2f pF  %4.0f kHz   %3.0f deg       %.1f%%               %.3f nA%s" % (
            rf / 1e6, cf * 1e12, bw / 1e3, pm, 100 * pulse_height(op, cd, rf, cf, PULSE), total,
            "   <- used" if (rf, cf) == (RF, CF) else ""))
    print("\n2. Range")
    top = (SWING - VREF) / RF * 1e9
    print("   low gain:  %.2f nA a step, up to %.0f nA, of which %.0f nA is stray light" % (LSB / RF * 1e9, top, STRAY * 1e9))
    print("   high gain: %.3f nA a step, up to %.0f nA above the steady level" % (LSB / RF / GAIN_HI * 1e9, (SWING - VREF) / RF / GAIN_HI * 1e9))
    print("   largest particle in the model, 10 um: 147 nA")
    print("\n3. Particle signal over noise, after fitting the pulse shape. The firmware counts above 6")
    print("   %-34s %-9s" % ("case", "noise") + "".join("%18s" % k for k in SIGNALS))
    for name, stray, flicker in (("no flicker, 0.07 uW stray", 1, 0), ("0.05% laser flicker", 1, 5e-4), ("0.1% laser flicker", 1, 1e-3),
                                 ("0.3% laser flicker", 1, 3e-3), ("no flicker, 0.7 uW stray", 10, 0), ("0.1% flicker, 0.7 uW stray", 10, 1e-3)):
        n = matched_noise(op, cd, RF, CF, STRAY * stray, flicker) * 1e9
        print("   %-34s %.3f nA " % (name, n) + "".join("%18.1f" % (v / n) for v in SIGNALS.values()))


if __name__ == "__main__":
    main()
