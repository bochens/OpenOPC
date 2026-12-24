"""Does Trio measure outdoor air better than a counter with one laser?

    python test_outdoor.py [expected | bad]

Five made-up days are mixed from five kinds of particles. Every particle goes through the simulated optics, sensors and
converter, and then through scatter.c, which is not told what the particles are made of. Its sizes and flight times are
added up to the mass and the number in the air, and compared with the truth. The same particles go through OpenOPC Light's
optics (checks/sizing/instruments/light.py), which has one laser and one sensor and has to assume a density. Users often compare
such a counter with a trusted instrument once and multiply by one factor, so the errors after that are given too.

Simplified: soot with its coat is one ball of mixed material. A grain of dust is a ball whose signals are changed as much as those of a
calculated grain (grains.csv: 36 irregular grains of 0.4, 0.7 and 1 um, cut into small cubes; larger grains are scaled up from them).
No particles are lost in the inlet, and none overlap. "bad" adds noise and doubles the errors of calibration.
Writes results/outdoor_<case>.csv.
"""
import csv, pathlib, sys
from concurrent.futures import ProcessPoolExecutor
import numpy as np
import design as D, simulate as S
import light as one, sizing as Z          # noqa: E401  found through design.py

CASE = sys.argv[1] if len(sys.argv) > 1 else "expected"; WORSE = 2 if CASE == "bad" else 1
BUILDS, COUNT, LOW, HIGH = 6, 1000, .09, 6.5
GAIN, COLOUR, SPEED = .05*WORSE, .05*WORSE, .001*WORSE         # chosen: what calibration leaves, each sensor, each laser, air speed
EACH, LARGE = .03, .25                                         # each signal of a particle, and of a grain above 1.2 um on top of grains.csv
LIGHT_FROM, TRIO_FROM = .2, .12                                # um: smallest size each instrument reports here

# index at red, index at violet minus red, absorption at red and violet, density (g/cm3), shape factor
KINDS = {
    "fine, dry": [(1.46, .012, 5e-4, 1e-3, 1.30, 1.), (1.495, .014, 1e-3, 3e-3, 1.52, 1.), (1.53, .016, 2e-3, 6e-3, 1.75, 1.)],
    "fine, damp": [(1.36, .010, 0, 0, 1.10, 1.), (1.395, .010, 0, 0, 1.22, 1.), (1.43, .012, 0, 0, 1.35, 1.)],
    "soot with a coat": [(1.51, .015, .04, .04, 1.42, 1.), (1.56, .015, .12, .12, 1.46, 1.), (1.65, .015, .28, .28, 1.54, 1.)],
    "dust": [(1.52, .02, 1e-3, 5e-3, 2.40, 1.15), (1.54, .02, 2e-3, 8e-3, 2.58, 1.27), (1.56, .02, 3e-3, 1.2e-2, 2.75, 1.40)],
    "sea salt, damp": [(1.35, .008, 0, 0, 1.08, 1.), (1.375, .008, 0, 0, 1.16, 1.), (1.40, .009, 0, 0, 1.25, 1.)]}
# ug/m3, middle size by volume (um) and spread
FINE, WET, SOOT, DUST, SALT = (.33, 1.75), (.50, 1.75), (.30, 1.6), (3.5, 2.0), (4.0, 2.0)
DAYS = {"clean and dry": {"fine, dry": (8, FINE), "soot with a coat": (.5, SOOT), "dust": (4, DUST)},
        "damp haze": {"fine, damp": (45, WET), "soot with a coat": (3, SOOT), "dust": (5, DUST)},
        "city in winter": {"fine, dry": (18, FINE), "soot with a coat": (6, SOOT), "dust": (10, DUST)},
        "dust storm": {"fine, dry": (6, FINE), "soot with a coat": (.5, SOOT), "dust": (80, (3.0, 2.0))},
        "damp sea air": {"fine, damp": (6, WET), "soot with a coat": (.3, SOOT), "sea salt, damp": (20, SALT)}}


def limit(um): return np.where(um < 1, 40, 90)                 # a misfit above this counts as not round. Large balls fit worse, because the table has gaps


def grains(rng, d):
    """how much brighter or dimmer than balls: [grain][green, red, violet][sensor], and for one wide sensor at red"""
    a = np.array([[float(v) for v in r[1:]] for r in csv.reader(open(pathlib.Path(__file__).parent/"grains.csv")) if r[0] == "dust"]); size = np.unique(a[:, 0])
    pick = np.array([rng.choice(np.flatnonzero(a[:, 0] == size[abs(np.log(size/q)).argmin()])) for q in d]); v, r = a[pick, 1:7], a[pick, 7:]
    more = rng.normal(0, LARGE, (len(d), 6))*(d > 1.2)[:, None]; return np.exp(np.stack([(v + r)/2 + more, r + more, v + more], 1)), r[:, 5] + more[:, 5]


def index(m): return lambda nm: m[0] + m[1]*(658 - nm)/253 + 1j*(m[2] + (m[3] - m[2])*(658 - nm)/253)


def measure(a):
    """one material on one instrument: what is true and what both instruments say, one row per particle"""
    kind, sub, build = a; m = KINDS[kind][sub]; S.build(); rng = np.random.default_rng([build, sub, list(KINDS).index(kind)]); off = np.random.default_rng([99, build])
    gain = np.exp(off.normal(0, GAIN, (1, 1, 6)) + off.normal(0, COLOUR, (1, 3, 1))); speed = 1 + off.normal(0, SPEED); air = S.Air(CASE, index(m), m[4]/m[5])
    d = np.exp(rng.uniform(np.log(LOW), np.log(HIGH), COUNT)); shape, wide = grains(rng, d) if kind == "dust" else (1., 0.); air.vary = lambda r, n: gain*shape*np.exp(r.normal(0, EACH, (n, 3, 6)))
    t = 60000 + np.arange(COUNT)*420. + rng.random(COUNT)
    x, cross = air.samples(rng, d, t, 62000 + 420*COUNT); p, _ = S.count(x, speed); k = S.pair_up(cross[:, 2], d, p); got = k >= 0
    um, flight, optical = (np.where(got, p[n][k], 0.) for n in ("um", "flight_um", "optical")); misfit = np.where(got, p["misfit"][k], -1.); flight[got & (p["kind"][k] != 1)] = 0
    op = Z.Optics(one.ins); s = np.geomspace(LOW*.9, HIGH*1.6, 260); curve = lambda i: np.log(op.table(i, s)[0, :, 0].mean(-1))
    usual = np.maximum.accumulate(np.convolve(np.pad(curve(lambda nm: 1.5 + 0j), 7, "edge"), np.hanning(17)[1:-1]/np.hanning(17).sum(), "valid")) + 1e-9*np.arange(len(s))
    single = np.exp(np.interp(np.interp(np.log(d), np.log(s), curve(index(m))) + off.normal(0, GAIN) + wide + rng.normal(0, EACH, COUNT), usual, np.log(s)))
    return dict(kind=kind, d=d, density=np.full(COUNT, m[4]), aero=d*np.sqrt(m[4]/m[5]), um=um, flight=flight, optical=optical, single=single, misfit=misfit, dust=np.full(COUNT, kind == "dust"))


def mass_of(um, density): return density*np.pi/6*um**3          # pg


def day(parts, mix):
    """weights that turn the particles into this day's air, then the sums"""
    X = {}; w = []
    for r in parts:
        if r["kind"] not in mix: continue
        mass, (middle, sg) = mix[r["kind"]]; ls = np.log(sg); share = np.exp(-.5*(np.log(r["d"]/middle)/ls)**2)/ls/np.sqrt(2*np.pi)*np.log(HIGH/LOW)/COUNT/len(KINDS[r["kind"]])
        w.append(mass*share/mass_of(r["d"], r["density"])); [X.setdefault(k, []).append(v) for k, v in r.items() if k != "kind"]
    X = {k: np.concatenate(v) for k, v in X.items()}; w = np.concatenate(w); true = mass_of(X["d"], X["density"])
    timed = X["flight"] > .7; rho = (X["flight"]/np.maximum(X["optical"], .01))**2; use = timed & (X["flight"] < 1.6); o = np.argsort(rho[use]); c = np.cumsum(w[use][o])
    usual = float(rho[use][o][np.searchsorted(c, c[-1]/2)])      # this day's density: the middle of all particles with a good flight time
    trio = np.where(timed, np.pi/6*X["flight"]**2*X["um"], mass_of(X["um"], usual)), np.where(timed, X["flight"], X["um"]*np.sqrt(usual)), X["um"]
    single = mass_of(X["single"], 1.5), X["single"]*np.sqrt(1.5), X["single"]; out = []
    for (m, aero, um), least in ((trio, TRIO_FROM), (single, LIGHT_FROM)):
        ok = um > least; r = [100*((w*m)[ok & (aero >= a) & (aero < b)].sum()/(w*true)[(X["aero"] >= a) & (X["aero"] < b)].sum() - 1) for a, b in ((0, 1), (0, 2.5), (2.5, 99))]
        out.append(r + [100*(w[ok & (um >= .3)].sum()/w[X["d"] >= .3].sum() - 1)])
    near = (X["aero"] > .7) & (X["aero"] < 1.6); odd, some = X["misfit"] > limit(X["um"]), (X["aero"] < 2.5) & (X["um"] > .3); share = lambda q, m: float(100*(w*m)[some & q].sum()/(w*m)[some].sum())
    return out, usual, float((w*X["density"])[near].sum()/w[near].sum()), share(X["dust"], true), share(odd, trio[0])


if __name__ == "__main__":
    todo = [(k, s, b) for b in range(BUILDS) for k in KINDS for s in range(len(KINDS[k]))]
    with ProcessPoolExecutor(4) as pool: got = list(pool.map(measure, todo))
    for k in KINDS: e = [g for g in got if g["kind"] == k]; q = [np.concatenate([(g["misfit"] > limit(g["um"]))[(g["misfit"] >= 0) & (g["d"] > a) & (g["d"] < b)] for g in e]) for a, b in ((.3, .5), (.5, 1), (1, 2.5), (2.5, 6))]; print(k, "called not round, 0.3 to 0.5, to 1, to 2.5, to 6 um:", *[f"{100*x.mean():.0f}%" if len(x) else "none" for x in q])
    head = ["day", "instrument", "PM1_mass_error_pct", "PM2.5_mass_error_pct", "coarse_mass_error_pct", "number_above_0.3um_error_pct", "PM2.5_mean_error_pct", "PM2.5_worst_build_pct", "PM2.5_error_after_one_correction_pct", "density_found", "density_true", "dust_share_of_mass_pct", "not_round_share_found_pct"]; rows = []
    r = [[day([g for g, (_, _, b) in zip(got, todo) if b == i], mix) for i in range(BUILDS)] for mix in DAYS.values()]
    e = np.array([[q[0] for q in d] for d in r])                # [day][build][instrument][mass or number]
    fixed = 1 + e[..., 1]/100; fixed = 100*(fixed/fixed.mean(0) - 1)     # each instrument gets the one factor that suits it best over all five days
    for n, name in enumerate(DAYS):
        for j, who in enumerate(("Trio", "one laser")):
            q = e[n, :, j]; more = (round(np.mean([b[1] for b in r[n]]), 2), round(r[n][0][2], 2), *(round(np.mean([b[i] for b in r[n]])) for i in (3, 4))) if j == 0 else (1.5, "", "", "")
            rows.append([name, who, *np.sqrt((q**2).mean(0)).round(1), q[:, 1].mean().round(1), q[np.abs(q[:, 1]).argmax(), 1].round(1), np.sqrt((fixed[n, :, j]**2).mean()).round(1), *more])
    with open(pathlib.Path(__file__).parent/f"results/outdoor_{CASE}.csv", "w", newline="") as f: csv.writer(f).writerows([head, *rows])
    print(*head, sep="\t"); [print(*r, sep="\t") for r in rows]
