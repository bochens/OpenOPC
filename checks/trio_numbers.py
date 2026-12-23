"""Check three numbers that the three-laser design rests on, with separate physics code.

    python trio_numbers.py

  1  Aerodynamic size from two and from three crossings. A particle's equation of motion is solved
     in air that speeds up through a cone; then thousands of flights get errors in air speed, sheet
     spacing, sheet tilt and timing, and the size is worked back from the times alone.
  2  Violet scatter signal of a 0.08 to 0.15 um particle: Mie scattering (miepython) into the lens, then
     single photons, avalanche gain, amplifier noise and a matched filter, sampled in time.
  3  How often two particles share the time window of one.
Nothing is taken from the design's own scripts except the drawn sizes and the settings below.
"""
import math

import miepython
import numpy as np
from scipy.integrate import solve_ivp
from scipy.interpolate import RegularGridInterpolator

SPEED, HOLE, CONE = 80.0, 0.20e-3, math.radians(30)       # m/s, m, half angle of the nozzle
SHEETS = np.array([0.15, 0.35, 0.55]) * 1e-3              # m below the exit: green, red, violet
SAMPLE = 0.46 / 2.4                                       # share of the air that carries particles
STAMP = {0.5: (0.54, 0.54, 0.6), 0.7: (0.22, 0.22, 0.3), 1.0: (0.26, 0.26, 0.2), 2.0: (0.2, 0.2, 0.2), 5.0: (0.2, 0.2, 0.2)}   # ns, the design's
MU, RHO, MFP = 1.81e-5, 1.2, 0.066e-6
Q, KB = 1.602e-19, 1.381e-23
RNG = np.random.default_rng(7)


# 1 ------------------------------------------------------------------------------------------
def crossing(d_um, speed):
    """Times between the sheets for a unit density particle on the middle line, s."""
    d = d_um * 1e-6
    slip = 1 + MFP / d * (2.34 + 1.05 * math.exp(-0.39 * d / MFP))
    tau = 1000 * d * d * slip / 18 / MU
    r0, k = HOLE / 2, math.tan(CONE)

    def air(z):                                            # z = 0 at the exit; cone above, straight jet below
        soft = 0.02e-3 * math.log1p(math.exp(min(-z / 0.02e-3, 50)))       # rounds the corner over 0.02 mm
        return speed * (r0 / (r0 + k * soft)) ** 2

    def f(t, y):
        slipping = air(y[0]) - y[1]
        re = RHO * abs(slipping) * d / MU
        return [y[1], slipping / tau * (1 + 0.15 * re ** 0.687)]

    marks = [lambda t, y, g=g: y[0] - g for g in SHEETS]
    marks[-1].terminal = True
    z0 = -1.5e-3
    s = solve_ivp(f, (0, 1), [z0, air(z0)], method="LSODA", rtol=1e-9, atol=[1e-12, 1e-7], events=marks)
    t = [e[0] for e in s.t_events]
    return np.diff(t)


SIZES = np.geomspace(0.3, 8, 45)
RATES = np.linspace(0.95, 1.05, 11)
TABLE = np.array([[crossing(d, SPEED * r) for r in RATES] for d in SIZES])
LOOK = RegularGridInterpolator((np.log(SIZES), RATES), np.log(TABLE), method="cubic")


def size_error(d, air, gap_um, tilt_deg, sheets=3, n=1500):
    """Half the width that holds 68% of the sizes found, %.  gap_um: how well each sheet's height is known."""
    rate = np.clip(1 + air * RNG.standard_normal(n), 0.955, 1.045)
    t = np.exp(LOOK(np.column_stack([np.full(n, np.log(d)), rate])))
    height = RNG.normal(0, gap_um * 1e-6, (n, 3))
    # particles spread evenly over the sample stream; each sheet leans its own way
    r, a = HOLE / 2 * math.sqrt(SAMPLE) * np.sqrt(RNG.random(n)), 2 * np.pi * RNG.random(n)
    lean = RNG.normal(0, math.radians(tilt_deg), (n, 3, 2))
    height += lean[:, :, 0] * (r * np.cos(a))[:, None] + lean[:, :, 1] * (r * np.sin(a))[:, None]
    t = t * (1 + np.diff(height, axis=1) / np.diff(SHEETS))
    t += np.diff(RNG.normal(0, np.array(STAMP[d]) * 1e-9, (n, 3)), axis=1)
    grid = np.geomspace(0.35, 7.9, 1500)
    m = np.exp(LOOK(np.array(np.meshgrid(np.log(grid), [0.99, 1.0, 1.01], indexing="ij")).reshape(2, -1).T)).reshape(1500, 3, 2)
    base, slope = m[:, 1], (m[:, 2] - m[:, 0]) / 0.02
    err = np.hypot(np.array(STAMP[d][:2]).max() * 1.4e-9, gap_um * 1e-6 * 1.4 / 0.2e-3 * base.mean(0))
    use = sheets - 1
    w = 1 / err[:use] ** 2
    # best air speed for every size on the grid, then the size that fits best
    miss = t[:, None, :use] - base[None, :, :use]
    s = (w * slope[None, :, :use] * miss).sum(2) / ((w * slope[:, :use] ** 2).sum(1) + 1 / air ** 2)
    cost = (w * (miss - s[:, :, None] * slope[None, :, :use]) ** 2).sum(2) + (s / air) ** 2
    found = grid[cost.argmin(1)]
    lo, hi = np.percentile(np.log(found / d), [16, 84])
    return 100 * (hi - lo) / 2


# 2 ------------------------------------------------------------------------------------------
WAVE, WATT, WIDTH, THICK, HALF = 405e-9, 0.120, 0.25e-3, 30e-6, math.radians(46)
PHOTON = 6.626e-34 * 2.998e8 / WAVE


def into_lens(d_um, m=1.45, n=400):
    """Cross-section that goes into a 46 degree cone at 90 degrees to the beam, across the polarisation, m2."""
    c = 1 - (np.arange(n) + 0.5) / n * (1 - math.cos(HALF))
    p = (np.arange(n) + 0.5) / n * 2 * np.pi
    c, p = np.meshgrid(c, p)
    s = np.sqrt(1 - c * c)
    x, y, z = s * np.cos(p), c, s * np.sin(p)              # beam along z, polarised along x, lens along y
    # sizes and angles as plain numbers: |S1|2 acts across the scattering plane, |S2|2 in it
    mu = np.linspace(-1, 1, 2001)
    s1, s2 = miepython.S1_S2(complex(m), math.pi * d_um * 1e-6 / WAVE, mu, norm="wiscombe")
    i1, i2 = np.interp(z, mu, abs(s1) ** 2), np.interp(z, mu, abs(s2) ** 2)
    cos2 = x * x / np.maximum(x * x + y * y, 1e-12)
    k = 2 * math.pi / WAVE
    return ((i2 * cos2 + i1 * (1 - cos2)) / k ** 2).mean() * 2 * np.pi * (1 - math.cos(HALF))


def violet(d_um, stray, gain=10, ohm=40e3, eff=0.45, en=2.5e-9, cap=8e-12, flicker=-133, through=0.8, n=3000):
    """(scatter over noise, share found at 5 times the noise) by adding up sampled electrons."""
    dt, sig = 25e-9, THICK / 4 / SPEED
    t = np.arange(-24, 25) * dt
    shape = np.exp(-t ** 2 / 2 / sig ** 2)
    peak = 2 * WATT / (math.pi * WIDTH / 2 * THICK / 2)
    air = 1.47e-5 * (520 / 405) ** 4 * 1e-3 * WATT * (1 - math.cos(HALF)) / 2          # air in view, 1 mm of beam
    back = (stray + air) * through / PHOTON * eff
    r = HOLE / 2 * math.sqrt(SAMPLE) * np.sqrt(RNG.random(n))
    off = r * np.cos(2 * np.pi * RNG.random(n))
    flash = peak * into_lens(d_um) * through / PHOTON * eff * np.exp(-2 * (off / (WIDTH / 2)) ** 2)
    extra = gain ** 0.3                                    # added gain noise of the avalanche diode
    f = np.fft.rfftfreq(len(t), dt)
    # amplifier noise, electrons per bin at the diode: resistor, and voltage noise over the capacitance
    amp = np.sqrt(4 * KB * 300 / ohm + (en * 2 * np.pi * f * cap) ** 2 + (en / ohm) ** 2) / gain / Q

    def record(k):
        light = back + k[:, None] * shape
        e = RNG.normal(light * dt, np.sqrt(light * dt * extra))
        white = np.fft.rfft(RNG.standard_normal(e.shape), axis=1)
        e += np.fft.irfft(white * amp, len(t), axis=1) * math.sqrt(dt / 2)
        e += back * dt * RNG.standard_normal(e.shape) * math.sqrt(10 ** (flicker / 10) / 2 / dt)
        return e
    quiet, seen = record(np.zeros(n)), record(flash)
    want = shape - shape.mean()                            # the steady level is taken off
    q, s = quiet @ want, seen @ want
    return (s.mean() - q.mean()) / q.std(), np.mean(s - q.mean() > 5 * q.std())


# 3 ------------------------------------------------------------------------------------------
def shared(per_cm3, window):
    return 100 * (1 - math.exp(-2 * window * per_cm3 * 0.46))


if __name__ == "__main__":
    print("Flight times, us:", ", ".join(f"{d} um {1e6 * a:.3f} + {1e6 * b:.3f}" for d in (0.3, 0.5, 1, 2, 5) for a, b in [crossing(d, SPEED)]))
    print("\n1. Error of the aerodynamic size, %, at", ", ".join(map(str, STAMP)), "um")
    print("   air speed differs   sheet known to   sheets lean    two sheets | three sheets")
    for air, gap, tilt in ((0.003, 0, 0), (0.01, 0, 0), (0.003, 0.2, 0), (0.01, 0.2, 0), (0.01, 0.6, 0), (0.01, 0.2, 0.1), (0.01, 0.2, 0.25), (0.01, 0.2, 0.5), (0.01, 0.2, 1.0)):
        two, three = ([size_error(d, air, gap, tilt, s) for d in STAMP] for s in (2, 3))
        print(f"   {100 * air:.1f} %               {gap:.1f} um           {tilt:.2f} deg       " + " ".join(f"{v:4.1f}" for v in two) + "  |  " + " ".join(f"{v:4.1f}" for v in three))
    print("\n2. Violet scatter over noise (share found at 5 times the noise)")
    for name, kw in (("as designed: gain 10, 40 kohm", {}), ("gain 30", dict(gain=30)), ("noisier laser, -120 dB/Hz", dict(flicker=-120)), ("efficiency 30%", dict(eff=0.3))):
        for stray in (10e-9, 100e-9):
            print(f"   {name:30s} stray {1e9 * stray:3.0f} nW: " + ", ".join(f"{d} um {a:.1f} ({100 * b:.0f}%)" for d in (0.08, 0.1, 0.12, 0.15) for a, b in [violet(d, stray, **kw)]))
    print("\n3. Particles that share the 6 us window with another one, %")
    print("   " + ", ".join(f"{c} per cm3: {shared(c, 6e-6):.1f}" for c in (300, 3000, 20000)))
