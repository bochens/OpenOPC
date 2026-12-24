#!/usr/bin/env python3
"""Light, air and noise estimate for the OpenOPC Nano.

Follows one particle at many places across the air jet, as light/analysis/instrument_model.py does
for OpenOPC Light, and takes the noise and scattering functions from there. New here: a weak laser
focused by its own lens, a glass rod that spreads the light sideways, a photodiode that looks
at the jet directly with no mirror, and a fan in place of the pump.

Calculated, not measured. Inputs marked (assumed) have no datasheet value behind them.
Axes: laser +x, air +y, photodiode at -z. The laser is polarised along y.
Needs numpy, miepython and sizedistmerge (imported by the Light script).
"""
import math
import pathlib
import sys

import numpy as np

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "light" / "analysis"))
from instrument_model import DIRS, PSL, RESP, brightness, noise_na  # noqa: E402

LAM = 0.655e-3                     # mm. The scattering functions use 0.658 um, close enough
# ---- laser: ADL-65075TL, 7 mW diode run at 5 mW --------------------------------------------
POWER = 5.0                        # mW out of the diode
SLOW, FAST = 9.0, 28.0             # degrees, full width at half maximum
FOCAL, LENS_R = 4.0, 1.1           # mm, plastic lens of the holder (not on the listing; section 8 compares others), and half length of the slit
THROW = 18.0                       # mm, lens to jet
SLIT = 0.45                        # mm, half width of the slit in front of the lens, along y
ROD_X, ROD_R, ROD_N = -5.0, 1.5, 1.513   # glass rod: centre, radius, index (soda-lime glass)
HOLE_X, HOLE = -2.8, 0.40          # mm, light stop where the rod's fan is narrowest: position, half height
LOSS = 0.92 * 0.92 * 0.92          # plastic lens, two rod faces, dust (assumed)
# ---- photodiode: BPW 34 S, flat type, on the circuit board -----------------------------------
PD_Z, PD_HALF = 3.2, 1.325         # mm, jet to chip, half side of the 2.65 x 2.65 mm chip
PD_X = 2.2                         # mm, chip centre along the laser, + is away from the laser
PD_CAP = 40.0                      # pF, at 1 V reverse bias (between 70 at 0 V and 25 at 3 V)
AMP = dict(rf=4.02e6, cf=0.5e-12)  # 4.02 Mohm, 0.5 pF: 80 kHz
# ---- air ------------------------------------------------------------------------------------
JET_R = 0.30                       # mm, radius of the hole of a 0.6 mm 3D printer nozzle
SPEED = 1.1                        # m/s in the jet, what the fan gives at about 2.5 V
TIP_GAP = 1.5                      # mm, beam to the nozzle's tip


def slow_axis(x, y, throw=THROW, slit=SLIT):
    """Brightness along the flow, 1/mm, for one watt before the slit. Wave calculation."""
    s = 1 / (1 / FOCAL - 1 / throw)
    w = s * math.tan(math.radians(0.8493 * SLOW))
    a = np.linspace(-min(slit, LENS_R), min(slit, LENS_R), 1501)
    k = 2 * math.pi / LAM
    lens = np.exp(-(a / w)**2) * (2 / math.pi / w**2)**0.25
    d = throw + x
    phase = k * (-a[None, :]**2 / (2 * throw) + (np.asarray(y)[:, None] - a[None, :])**2 / (2 * d))
    e = np.trapezoid(lens * np.exp(1j * phase), a, axis=1) / math.sqrt(LAM * d)
    return abs(e)**2


def fast_rays(throw=THROW, n=200_001, rod_x=ROD_X, hole=HOLE, hole_x=HOLE_X, off=0.0):
    """Rays in the x-z plane after the rod: height at the rod's exit x, slope, weight, exit x. off: beam above the rod's centre."""
    s = 1 / (1 / FOCAL - 1 / throw)
    w = s * math.tan(math.radians(0.8493 * FAST))
    h = np.linspace(-LENS_R, LENS_R, n)
    p = np.exp(-2 * (h / w)**2) * math.sqrt(2 / math.pi) / w * (h[1] - h[0])
    d = np.stack([np.full(n, throw), -h]) / np.hypot(throw, h)
    pos = np.stack([np.full(n, -throw - rod_x), h + off])  # rod centre at 0
    ok = np.ones(n, bool)
    for eta, sign in ((1 / ROD_N, -1), (ROD_N, 1)):
        b = (pos * d).sum(0)
        disc = b * b - (pos**2).sum(0) + ROD_R**2
        ok &= disc > 0
        t = -b + sign * np.sqrt(np.maximum(disc, 0))
        pos = pos + t * d
        normal = -sign * pos / ROD_R * -1                  # along the light
        c = (normal * d).sum(0)
        root = np.sqrt(np.maximum(1 - eta**2 * (1 - c * c), 0))
        d = eta * d + (root - eta * c) * normal
    slope = d[1] / d[0]
    x0, z0 = pos[0] + rod_x, pos[1]
    ok &= abs(z0 + slope * (hole_x - x0)) < hole
    return x0[ok], z0[ok], slope[ok], p[ok]


def fast_axis(rays, x, z, step=0.05):
    """Brightness across the sheet, 1/mm, for one watt."""
    x0, z0, slope, p = rays
    at = z0 + slope * (x - x0)
    edges = np.arange(-8, 8 + step, step)
    hist = np.histogram(at, edges, weights=p)[0] / step
    return np.interp(z, (edges[1:] + edges[:-1]) / 2, hist)


def jet_points(radius):
    pts = []
    for k in range(4):
        r = radius * math.sqrt((k + 0.5) / 4)
        pts += [(r * math.cos(a), 0.0, r * math.sin(a)) for a in np.arange(6) * math.pi / 3 + k * 0.4]
    return np.array(pts)


def sees(src, side=-1, moved=(0, 0, 0)):
    """Directions from src that reach the photodiode past the nozzle."""
    t = (side * PD_Z + moved[2] - src[2]) / np.where(DIRS[:, 2] * side > 1e-6, DIRS[:, 2], np.nan)
    q = src + t[:, None] * DIRS
    ok = (abs(q[:, 0] - PD_X - moved[0]) < PD_HALF) & (abs(q[:, 1] - moved[1]) < PD_HALF)
    for k in np.linspace(0, 1, 80):
        w = src + k * (q - src)
        rad = np.hypot(w[:, 0], w[:, 2])
        # inlet: the nozzle's flat tip, then its cone up to the 6 mm hexagon. The outlet is flush
        ok &= ~((w[:, 1] < -TIP_GAP) & (rad < np.minimum(0.5 - 1.2 * (w[:, 1] + TIP_GAP), 3.4)))
    return ok


class Nano:
    def __init__(self, power=POWER, jet=JET_R, speed=SPEED, throw=THROW, slit=SLIT, diodes=1, rod_x=ROD_X,
                 shift=(0, 0, 0), defocus=0.0, off=0.0, chip=(0, 0, 0)):
        self.pts, self.speed, self.jet = jet_points(jet) + np.array(shift, float), speed, jet
        self.y = np.linspace(-0.12, 0.12, 961)
        rays = fast_rays(throw, rod_x=rod_x, off=off)
        self.rays = rays
        self.light, self.fwhm = [], []
        for x, _, z in self.pts:
            iy = slow_axis(x + defocus, self.y, throw, slit)
            above = self.y[iy > iy.max() / 2]
            self.fwhm.append((above[-1] - above[0]) * 1000)                     # um
            self.light.append(iy.max() * fast_axis(rays, x, z))
        self.light = np.array(self.light) * power * 1e-3 * LOSS * 1e-6          # W/um2
        self.fwhm = np.array(self.fwhm)
        self.mask = np.array([sees(p, moved=chip) for p in self.pts], float)
        if diodes == 2:
            self.mask += np.array([sees(p, 1) for p in self.pts], float)
        self.flow = math.pi * jet**2 * speed                                    # cm3/s (mm2 x m/s)
        self.width = 1.7 * self.fwhm.mean() / speed                             # us, 1/e2 full width

    def signal(self, d, index=PSL):
        c = 4 * math.pi * self.mask @ brightness(round(float(d), 6), index) / len(DIRS)
        return c * self.light * RESP * 1e9

    def noise(self, stray=0.2, diodes=1, **kw):
        return noise_na(self.width, PD_CAP * diodes, stray, matched=True, **{**AMP, **kw})


def counted(m, sizes, index, noise, sigma=6):
    phi = np.vectorize(lambda x: 0.5 * math.erfc(-x / math.sqrt(2)))
    return np.array([phi((m.signal(d, index) - sigma * noise) / noise).mean() for d in sizes])


def size_at(m, level, index, noise):
    sizes = np.linspace(0.2, 0.9, 36)
    return float(np.interp(level, np.maximum.accumulate(counted(m, sizes, index, noise)), sizes))


BINS = (0.35, 1.0, 2.5, 5.0, 10.0)      # um, wide on purpose, with edges where the signal climbs


def smooth_curve(m, grid, index=PSL):
    """Average signal, forced to rise with size so that each signal means one size."""
    raw = np.array([m.signal(d, index).mean() for d in grid])
    level, weight = [], []
    for v in np.log(raw):                       # pool neighbours that fall
        level.append(v), weight.append(1)
        while len(level) > 1 and level[-2] >= level[-1]:
            w = weight[-2] + weight[-1]
            level[-2:] = [(level[-2] * weight[-2] + level[-1] * weight[-1]) / w]
            weight[-2:] = [w]
    return np.exp(np.repeat(level, weight)) * (1 + 1e-6 * np.arange(len(grid)))


def tau(d):
    """Stopping time in s of a water-like particle."""
    kn = 2 * 0.066 / d
    return 1000 * (d * 1e-6)**2 * (1 + kn * (1.257 + 0.4 * math.exp(-1.1 / kn))) / (18 * 1.81e-5)


def cone_loss(d, m, channel=2.0, half_angle=59.0):
    """Lowest and highest share lost where the nozzle narrows, as in light/analysis/particle_loss.py."""
    small = 2 * m.jet
    x = tau(d) * m.speed / (small * 1e-3) * (1 - (small / channel)**2) / (3.14 * math.exp(-0.0185 * half_angle))
    return tuple(1 / (1 + (k * x)**-1.24) for k in (1, 2))


# ---- fan: BA1804L05X, 18 x 18 x 4 mm blower, with its openings as in the maker's drawing ---------
FAN_PA, FAN_FLOW, FAN_V = 58.8, 94.4, 5.0    # maker's curve: pressure with no flow (Pa), flow with no resistance (cm3/s), volts
ONE_FACE = 0.5                       # the fan draws through both faces, and one is taped over: share of the flow that is left (assumed)
SLOT = 5.7                           # mm2, slot that lets extra air in beside the inlet
# From a 3D flow run through the drawn passages, fan moving 16.5 cm3/s: 5.5 Pa of pull on the light chamber, 10.8 Pa in all,
# and a jet of 1.18 m/s. Most of the rest is lost in the 1 mm gap under the fan. The run is good to about 20%.
RUN_FLOW, RUN_PULL, RUN_REST = 16.5, 5.5, 5.3


def pull(speed, jet=JET_R):
    """Pressure in Pa that moves the sample at this speed: hole walls, speeding up, channels."""
    q = math.pi * jet**2 * speed * 1e-6
    pipe = lambda bore, length: 128 * 1.81e-5 * length * 1e-3 * q / (math.pi * (bore * 1e-3)**4)
    # 1.2 mm hole, 11 mm nozzle bore, 2.4 mm outlet channel, 8 mm passage under the light path (1 x 4.5 mm)
    return pipe(2 * jet, 1.2), 1.5 * 0.6 * speed**2, 3 * (pipe(2, 11) + pipe(1.8, 2.4) + pipe(1.55, 8))   # 3: bends, fits the 3D run


def fan_point(volts, slot=SLOT):
    """Fan flow (cm3/s), pull on the sample (Pa) and jet speed (m/s). Straight-line fan curve (assumed)."""
    r = volts / FAN_V
    most = FAN_FLOW * ONE_FACE * r
    lo, hi = 0.0, most
    for _ in range(60):
        q = (lo + hi) / 2
        k = (q / RUN_FLOW)**2
        lo, hi = (q, hi) if FAN_PA * r * r * (1 - q / most) > k * (RUN_PULL * (SLOT / slot)**2 + RUN_REST) else (lo, q)
    suck = k * RUN_PULL * (SLOT / slot)**2
    a, b = 0.0, 20.0
    for _ in range(60):
        v = (a + b) / 2
        a, b = (v, b) if sum(pull(v)) < suck else (a, v)
    return q, suck, v


def main():
    m = Nano()
    noise = m.noise()
    z = np.linspace(-3, 3, 241)
    sheet = fast_axis(m.rays, 0, z)
    half = z[sheet > sheet.max() * math.exp(-2)].max()
    x0, z0, slope, _ = m.rays
    lost = 1 - m.rays[3].sum() * np.trapezoid(slow_axis(0, m.y), m.y)
    print("1. Light: %.1f mW from the diode, %.1f mW in the sheet" % (POWER, POWER * LOSS * (1 - lost)))
    print("   sheet at the jet: %.0f um thick (half brightness), %.1f mm across (1/e2)" % (m.fwhm.mean(), 2 * half))
    print("   brightness at the jet's edge %.0f%% of the middle, peak %.1e W/um2" % (100 * m.light.min() / m.light.max(), m.light.max()))
    for x in (4.2, 8, 12):
        print("   lowest ray %.1f mm past the jet: %.1f mm below the axis" % (x, -(z0 + slope * (x - x0)).min()))
    print("\n2. Air: %.2f cm3/s (%.0f cm3/min) at %.1f m/s through a %.1f mm hole" % (m.flow, 60 * m.flow, m.speed, 2 * m.jet))
    print("   needs a pull of about %.0f Pa: %.1f in the hole's walls, %.1f to speed the air up, %.1f in the channel"
          % ((sum(pull(m.speed)),) + pull(m.speed)))
    for volts in (2.0, 2.4, 2.6, 2.8, 3.4, 4.4):
        print("   fan at %.1f V: moves %.0f cm3/s, pulls %.1f Pa, jet %.1f m/s" % ((volts,) + fan_point(volts)))
    print("   pulse %.0f us long (1/e2). Lost where the nozzle narrows: " % m.width
          + ", ".join("%g um %.0f to %.0f%%" % ((d,) + tuple(100 * v for v in cone_loss(d, m))) for d in (1, 2.5, 5, 10)))
    print("\n3. Pulse height (nA) and noise")
    for d in (0.3, 0.4, 0.5, 0.7, 1.0, 2.5, 5.0, 10.0):
        print("   %4.1f um  PSL %7.2f   n=1.45 %7.2f" % (d, m.signal(d).mean(), m.signal(d, 1.45 + 0j).mean()))
    print("\n4. Size where 50% / 95% are counted (threshold 6 times the noise, as in the firmware)")
    for label, stray, power in (("0.07 uW stray light (traced)", 0.07, POWER), ("0.2 uW stray light", 0.2, POWER),
                                ("1 uW stray light", 1.0, POWER), ("0.07 uW, laser at 3 mW", 0.07, 3.0)):
        k = Nano(power=power)
        n = k.noise(stray)
        print("   %-30s noise %.3f nA  PSL %.2f / %.2f um   n=1.45 %.2f / %.2f um"
              % (label, n, size_at(k, .5, PSL, n), size_at(k, .95, PSL, n), size_at(k, .5, 1.45 + 0j, n), size_at(k, .95, 1.45 + 0j, n)))
    print("\n5. Share put in the right size class, and share off by more than one class")
    grid = np.geomspace(0.2, 12, 160)
    curve = smooth_curve(m, grid)
    for name, index in (("PSL", PSL), ("n=1.45", 1.45 + 0j), ("dust, 1.55+0.002i", 1.55 + 0.002j)):
        row = []
        for i, (lo, hi) in enumerate(zip(BINS, BINS[1:])):
            s = np.concatenate([m.signal(d, index) for d in np.geomspace(lo, hi, 14)[1:-1]])
            got = np.searchsorted(BINS, np.exp(np.interp(np.log(s), np.log(curve), np.log(grid)))) - 1
            row.append("%g-%g: %.0f%% (%.0f%%)" % (lo, hi, 100 * np.mean(got == i), 100 * np.mean(abs(got - i) > 1)))
        print("   %-18s" % name + "  ".join(row))
    print("\n6. What a small shift does: signal at 1 um, pulse length")
    base, width = m.signal(1.0).mean(), m.width
    for label, kw in (("jet 0.2 mm nearer the photodiode", dict(shift=(0, 0, -0.2))), ("jet 0.2 mm further away", dict(shift=(0, 0, 0.2))),
                      ("jet 0.3 mm along the light", dict(shift=(0.3, 0, 0))), ("focus 0.5 mm off", dict(defocus=0.5)),
                      ("focus 1 mm off", dict(defocus=1.0)), ("focus 2 mm off", dict(defocus=2.0))):
        k = Nano(**kw)
        print("   %-34s %+.0f%%  %+.0f%%" % (label, 100 * (k.signal(1.0).mean() / base - 1), 100 * (k.width / width - 1)))
    print("\n7. Counting")
    for c in (10, 100, 1000, 3000):
        rate = c * m.flow
        print("   %5d /cm3: %6.0f particles a second, %.1f%% lost to overlap (can be corrected in firmware)"
              % (c, rate, 100 * (1 - math.exp(-rate * 1.5 * m.width * 1e-6))))
    print("   1 particle of 5 um per litre: one count every %.0f s" % (1000 / m.flow))
    print("\n8. Other focal lengths of the laser's lens, same distance to the jet")
    global FOCAL
    kept = FOCAL
    for FOCAL in (2.5, 3.0, 3.5, 4.0, 4.6, 5.0, 6.0):
        k = Nano()
        lost = 1 - k.rays[3].sum() * np.trapezoid(slow_axis(0, k.y), k.y)
        stray = 0.07 * (1 - lost) / 0.53                 # more light through the slit, more stray light
        n = k.noise(stray)
        print("   %.1f mm: %.1f mW in the sheet, %.0f um thick, %.1f nA at 1 um PSL, 50%% counted at %.2f um PSL, %.2f um n=1.45"
              % (FOCAL, POWER * LOSS * (1 - lost), k.fwhm.mean(), k.signal(1.0).mean(), size_at(k, .5, PSL, n), size_at(k, .5, 1.45 + 0j, n)))
    FOCAL = kept


if __name__ == "__main__":
    main()
