"""Detector amplifier check: bandwidth, stability, noise and pulse height.

Calculated from datasheet values, nothing measured. Needs numpy only.
Run: python electronics/analysis/frontend.py
"""
import numpy as np

K, T, Q = 1.380649e-23, 298.0, 1.602e-19

# Input voltage noise read from the datasheet curves (Hz, V/rtHz), gain-bandwidth, input capacitance.
OPAMPS = {
    # SBOS291G p.5: 67 nV at 10 kHz, ~13.5 at 100 kHz, 5.8 above 1 MHz
    "OPA380": dict(gbw=90e6, cin=4.1e-12,
                   en=([1e3, 1e4, 1e5, 2e5, 1e6, 1e8], [140e-9, 67e-9, 13.5e-9, 10e-9, 5.8e-9, 5.4e-9])),
    # SBOS365: 4.5 nV at 100 kHz. The rise below that is an estimate (1/f corner near 5 kHz).
    "OPA365": dict(gbw=50e6, cin=8e-12,
                   en=([1e3, 1e4, 1e5, 1e8], [12e-9, 5.5e-9, 4.5e-9, 4.5e-9])),
}
# Photodiode capacitance. BPW34: Vishay datasheet, 70 pF at 0 V, 25 pF at 3 V. The 1 V value is
# interpolated.
# FDS100: 24 pF at 20 V in the datasheet; the 0 V value is an estimate.
DIODES = {"BPW34, 0.2 V bias": 70e-12, "BPW34, 1 V bias": 38e-12, "BPW34, 3 V bias": 25e-12, "FDS100, 0.2 V bias (est.)": 150e-12}
C_STRAY = 3e-12

f = np.logspace(2, 8, 6000)
s = 2j * np.pi * f


def loop(op, cd, rf, cf):
    cin = cd + op["cin"] + C_STRAY
    zf = rf / (1 + s * rf * cf)
    ng = 1 + s * cin * zf                 # noise gain
    a = op["gbw"] / (1j * f)              # open-loop gain
    closed = 1 / (1 + ng / a)
    lg = a / ng
    k = np.argmin(abs(abs(lg) - 1))
    pm = 180 + np.degrees(np.unwrap(np.angle(lg)))[k]
    return zf * closed, ng * closed, pm


def noise(op, cd, rf, cf, istray):
    zt, ng, _ = loop(op, cd, rf, cf)
    en = np.exp(np.interp(np.log(f), np.log(op["en"][0]), np.log(op["en"][1])))
    post = 1 / np.sqrt(1 + (f / 640e3) ** 2)   # RC in front of the converter
    rms = lambda d: np.sqrt(np.trapezoid((d * post) ** 2, f)) / rf
    return (rms(en * abs(ng)), rms(np.sqrt(4 * K * T / rf) * abs(zt)), rms(np.sqrt(2 * Q * istray) * abs(zt)))


def pulse_height(op, cd, rf, cf, width):
    """Fraction of the peak kept for a Gaussian pulse of 1/e2 full width `width`."""
    n, dt = 2 ** 16, 5e-9
    t = (np.arange(n) - n / 2) * dt
    x = np.exp(-2 * (2 * t / width) ** 2)
    fr = np.fft.rfftfreq(n, dt)
    zt, _, _ = loop(op, cd, rf, cf)
    h = np.interp(fr, f, zt.real, left=rf) + 1j * np.interp(fr, f, zt.imag, left=0)
    return np.fft.irfft(np.fft.rfft(x) * h, n).max() / rf


if __name__ == "__main__":
    print("Noise in nA rms with 0.17 uA of stray light (0.5 uW)")
    print(f"{'amplifier':9} {'photodiode':26} {'Rf':>6} {'Cf':>5} {'BW kHz':>7} {'PM deg':>6} "
          f"{'amp':>6} {'Rf':>6} {'shot':>6} {'total':>6}  height kept at 20 us")
    for rf, cf in ((499e3, 2e-12), (1e6, 1e-12), (1e6, 0.5e-12), (499e3, 1e-12), (100e3, 1e-12)):
        for on, op in OPAMPS.items():
            for dn, cd in DIODES.items():
                zt, _, pm = loop(op, cd, rf, cf)
                bw = f[np.argmax(abs(zt) < abs(zt[0]) / np.sqrt(2))]
                na = np.array(noise(op, cd, rf, cf, 0.17e-6)) * 1e9
                print(f"{on:9} {dn:26} {rf/1e3:5.0f}k {cf*1e12:4.1f}p {bw/1e3:7.0f} {pm:6.0f} "
                      f"{na[0]:6.3f} {na[1]:6.3f} {na[2]:6.3f} {np.hypot.reduce(na):6.3f}  "
                      f"{100*pulse_height(op, cd, rf, cf, 20e-6):5.1f}%")

    print("\nConverter channels, 12 bits over 3.3 V, amplifier 0.499 V/uA resting at 1.0 V")
    lsb = 3.3 / 4096
    for name, g, top in (("low gain", 0.499, 2.25), ("high gain", 0.499 * 16, 3.1)):
        print(f"  {name:9} {lsb/g*1e3:6.3f} nA per step, full scale {top/g*1e3:6.0f} nA")

    signal = 5.2                               # nA, 0.3 um particle at 130 mA, from light/analysis/instrument_model.py
    print("\nLaser flicker (rms, 2 to 200 kHz) on stray light: 0.3 um pulse of 5.2 nA over total noise")
    strays = (0.05, 0.17, 0.5, 1.7)           # uA. 0.17 uA is 0.5 uW, the design value
    print("  flicker  " + "".join(f"{x:7.2f} uA" for x in strays))
    for flicker in (1e-4, 3e-4, 1e-3, 3e-3, 1e-2):
        row = [signal / np.hypot(np.hypot.reduce(noise(OPAMPS["OPA365"], DIODES["BPW34, 1 V bias"], 499e3, 2e-12,
                                                       x * 1e-6)) * 1e9, x * 1e3 * flicker) for x in strays]
        print(f"  {100*flicker:5.2f} %  " + "".join(f"{r:10.1f}" for r in row))
