"""The rules that are the same for every instrument. Change them here or not at all."""
import math
import pathlib
import re

import numpy as np
from scipy.special import ndtr

# ---- particles: refractive index for each laser colour -------------------------------------------
def spheres(nm):
    """Polystyrene calibration spheres, Ma et al. 2003, fitted from 390 to 1310 nm."""
    um = nm * 1e-3
    return 1.5725 + 0.0031080 / um**2 + 0.00034779 / um**4


PARTICLES = {
    "calibration spheres": spheres,
    "outdoor": lambda nm: 1.50 + 0j,                   # ordinary dry outdoor particles; also the index of every size table
    "sulfate-like": lambda nm: 1.53 + 0j,
    "moist": lambda nm: 1.45 + 0j,
    "mineral dust": lambda nm: 1.53 + 0.003j,
    "soot-like": lambda nm: 1.95 + 0.79j,              # the darkest carbon in Bond and Bergstrom 2006, as a solid ball. Real
                                                       # soot is a loose cluster, so this is only a hard test
}
TABLE = "outdoor"
GRID = np.geomspace(0.04, 45, 420)                     # um, sizes that are calculated
SIZES = (0.1, 0.15, 0.2, 0.3, 0.5, 1.0, 2.5, 5.0, 10.0)
CLASSES = (0.2, 0.3, 0.5, 1.0, 2.5, 5.0, 10.0)         # um, edges for the mixture test. The first class starts at the claimed smallest size


def sweep_grid(ins):
    """Diameters for both the optical test and the firmware comparison, in um."""
    low, high = ins.claimed
    grid = np.unique(np.r_[np.geomspace(low, high, 481), SIZES, 0.6, 2.0, 2.16])
    return grid[(grid >= low) & (grid <= high)]


def firmware_edges(name):
    """Read the bin edges used by both the response plots and sizing comparisons."""
    prefix = "" if name == "light" else name
    table = pathlib.Path(__file__).resolve().parents[2] / prefix / "firmware/core/response_table.c"
    text = re.search(r"bin_edges_um\[BINS \+ 1\] = \{(.*?)\}", table.read_text(), re.S)[1]
    return [float(x) for x in re.findall(r"[\d.]+(?=f)", text)]


# ---- noise -----------------------------------------------------------------------------------------
# stray: share of each laser's power that something near the beam scatters evenly in all directions.
#        A detector then gets it in proportion to how much of the sphere it sees, as it does for particle light.
# traced: a detector may also bring "stray_traced_w", the stray light from a ray trace of its drawn parts. The test uses
#        this many times that value if it is more than the share above. So a trace can make a result worse, never better.
# flicker: laser power noise, dB/Hz, the same at every frequency the scatter signal uses.
CASES = {
    "good": dict(stray=1e-6, traced=1, flicker=-140.0),
    "expected": dict(stray=1e-5, traced=1, flicker=-130.0),
    "bad": dict(stray=1e-4, traced=3, flicker=-117.0),           # 0.1% rms over 500 kHz
}
FALSE_SECONDS = 300.0                                  # one false count in this time
KELVIN = 310.0
Q, KB = 1.602e-19, 1.381e-23

# ---- limits ----------------------------------------------------------------------------------------
LIMITS = dict(size_error=0.20, count_error=0.20, dense_loss=0.10, apart=1.6, pm=0.50)

# ---- made-up air: (number per cm3, middle size in um, spread) of log-normal groups, and the particle ----
AIR = {
    "clean room": ([(2, 0.2, 1.7)], "outdoor"),
    "city air": ([(1500, 0.15, 1.6), (1.5, 1.8, 2.0)], "outdoor"),
    "city air, moist": ([(1500, 0.15, 1.6), (1.5, 1.8, 2.0)], "moist"),
    "city air, sulfate-like": ([(1500, 0.15, 1.6), (1.5, 1.8, 2.0)], "sulfate-like"),
    "smoke": ([(8000, 0.18, 1.6)], "outdoor"),
    "dust": ([(300, 0.15, 1.6), (20, 2.0, 2.0)], "mineral dust"),
}


def draw(groups, volume, rng, low, high=40.0):
    """Sizes of the particles in one volume of air, cm3."""
    d = np.concatenate([np.exp(rng.normal(math.log(m), math.log(s), rng.poisson(n * volume))) for n, m, s in groups])
    return d[(d > low) & (d < high)]


# ---- particle mass ------------------------------------------------------------------------------------
PM = (1, 2.5, 10)                                      # um, air-equivalent size where half of the mass counts
DENSITY = 1.65                                         # g/cm3, every particle


def pm(d, cut):
    """Mass of each particle in pg that counts towards PM1, PM2.5 or PM10. The edge is soft, as in a real PM inlet."""
    d = np.asarray(d, float)
    share = 1 - ndtr(np.log(d * math.sqrt(DENSITY) / cut) / math.log(1.5 if cut == 10 else 1.25))
    return DENSITY * math.pi / 6 * d**3 * share


# ---- how an instrument is described ------------------------------------------------------------------
KINDS = ("drawn", "calculated", "data sheet", "assumed", "measured")


class Instrument:
    """Numbers of one design. put() records where each number comes from."""

    fit_from = 0                                       # um, see FitSizer in sizing.py
    classes = None                                     # um, edges of its own size classes, if they are wider than usual
    claims_pm = None                                   # 10 if it is meant to report PM10
    gets_in = None                                     # (sizes in um, share that reaches the light)
    faster = None                                      # (sizes in um, speed against a small particle's)

    def __init__(self, name, claimed):
        self.name, self.claimed, self.inputs, self.lasers, self.detectors = name, claimed, [], [], []

    def put(self, what, value, kind, why, unit=""):
        if kind not in KINDS:
            raise ValueError(f"{what}: kind must be one of {KINDS}")
        self.inputs.append((what, value, unit, kind, why))
        return value


# ---- what a detector sees: function(directions, place) -> share of the light along each direction ----
def cone(axis, half_deg, passes=1.0, hole_deg=0.0):
    """A lens that collects a cone. hole_deg blocks the middle (a ring round the beam)."""
    a = np.asarray(axis, float) / np.linalg.norm(axis)
    lo, hi = math.cos(math.radians(half_deg)), math.cos(math.radians(hole_deg))
    return lambda d, at: passes * ((d @ a > lo) & ((hole_deg == 0) | (d @ a < hi)))


def flat_chip(centre, normal, up, size, passes=1.0):
    """A bare photodiode looking at the air. Millimetres from the crossing. size: (along up, across)."""
    c, n, u = (np.asarray(v, float) for v in (centre, normal, up))
    w = np.cross(n, u)

    def f(d, at):
        t = np.dot(c - at, n) / np.where(abs(d @ n) < 1e-9, 1e-9, d @ n)
        q = at + t[:, None] * d - c
        return passes * ((t > 0) & (d @ n < 0) & (abs(q @ u) < size[0] / 2) & (abs(q @ w) < size[1] / 2))
    return f


def places(across_mm, along_mm=None):
    """Points spread evenly over the air stream where it crosses the light: round, or a slot."""
    if along_mm is None:                               # round, across_mm is the diameter
        return np.array([(r * math.cos(a), r * math.sin(a), 0.0) for k in range(4)
                         for r in [across_mm / 2 * math.sqrt((k + 0.5) / 4)] for a in np.arange(6) * math.pi / 3 + 0.5 * k])
    x, y = (np.arange(6) + 0.5) / 6 - 0.5, (np.arange(5) + 0.5) / 5 - 0.5
    return np.array([(along_mm * i, across_mm * j, 0.0) for i in x for j in y])
