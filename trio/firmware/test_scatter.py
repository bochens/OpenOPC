"""Test scatter.c with simulated particles: sizes one by one, two at a time, and made-up outdoor air.

    python test_scatter.py [height | sizes | sweep | pairs | air | empty | spread | swings | jump] [good | expected | bad]

Writes results/<test>_<case>.csv. A simulation: it can't show how real light, sensors and amplifiers behave.
"""
import csv, pathlib, sys
from concurrent.futures import ProcessPoolExecutor
import numpy as np
import design as D, simulate as S
from common import AIR, PARTICLES, draw, sweep_grid

OUT = pathlib.Path(__file__).parent/"results"; DENSITY = {"outdoor": 1.5, "sulfate-like": 1.77, "moist": 1.2, "mineral dust": 2.6}
CASE = sys.argv[2] if len(sys.argv) > 2 else "expected"; FLOW = D.ins.flow; BALL = 5       # row of the 1 um spheres in trio_spheres


def save(name, head, rows):
    rows = list(rows)
    OUT.mkdir(exist_ok=True)
    with open(OUT/f"{name}_{CASE}.csv", "w", newline="") as f: w = csv.writer(f); w.writerow(head); w.writerows(rows)
    print(f"== {name}, {CASE} case"); print(*head, sep="\t"); [print(*[f"{v:.3g}" if isinstance(v, float) else v for v in r], sep="\t") for r in rows]


def balls(farad):
    """600 test spheres of 1 um, as the calibration sees them"""
    rng = np.random.default_rng(11); m = 600; d = np.exp(rng.normal(0, .01, m)); t = 60000 + np.arange(m)*700. + rng.random(m)
    return S.Air(CASE, PARTICLES["calibration spheres"], 1.05, farad).samples(rng, d, t, 62000 + 700*m)[0]


def isolated(air, rng, dd):
    """Run separated particles through the converter simulation and match the firmware reports."""
    m = len(dd)
    t = 60000 + np.arange(m)*700. + rng.random(m)
    x, tv = air.samples(rng, dd, t, 62000 + 700*m)
    p, _ = S.count(x)
    k = S.pair_up(tv[:, 2], dd, p)
    found = k >= 0
    return p[k[found]], dd[found], len(p) - found.sum()


def sweep_density(density):
    """Keep optics fixed and change the flight times. The firmware assumes 1.5 g/cm³ throughout."""
    S.build()
    grid = sweep_grid(D.ins)
    air = S.Air(CASE, PARTICLES["outdoor"], density, grid=grid)
    rows = []
    for d in grid:
        q, true, extra = isolated(air, np.random.default_rng(int(d*1e6)), np.full(500, d))
        errors = [100 * np.median(q[k] / true - 1) if len(q) > 30 else np.nan for k in ("optical", "um")]
        rows.append([density, d, len(q), (q["flight_um"] > 0.6).sum(), extra, *errors])
    return rows


def sweep(pool):
    """Compare both diameter estimates on the same isolated pulses at exact test diameters."""
    runs = pool.map(sweep_density, (DENSITY["outdoor"], 1.2, 1.8))
    save("sweep", ["density_g_cm3", "um", "found", "timed", "extra_counts", "optical_bias_pct", "reported_bias_pct"],
         [row for run in runs for row in run])


def one_size(a):
    kind, d, farad, calibrated = (*a, D.FARAD, False)[:4] if len(a) == 2 else a; S.build(); air = S.Air(CASE, PARTICLES[kind], DENSITY[kind], farad); m = 500
    if calibrated: S.calibrate(balls(farad), BALL)
    rng = np.random.default_rng(int(d*1000))
    q, dq, extra = isolated(air, rng, d*np.exp(rng.uniform(-.05, .05, m)))
    full = q["flight_um"] > 0; pc = lambda e: [100*float(v) for v in np.percentile(e, (50, 16, 84))] if len(e) else [np.nan]*3
    fl = q["flight_um"][full]/dq[full]/np.sqrt(DENSITY[kind]) - 1
    return [kind, d, 100*len(q)/m, 100*float((q["kind"] == 1).sum())/m, 100*float((abs(fl) > .15).sum())/m, *pc(q["um"]/dq - 1), *pc(fl), *pc((q["flight_um"][full]/q["optical"][full])**2/DENSITY[kind] - 1), extra]


def sizes(pool):
    todo = [(k, d) for k in DENSITY for d in (.1, .11, .12, .13, .15, .2, .3, .4, .5, .7, 1., 1.5, 2., 2.5, 3., 4., 5., 7., 10., 15., 20., 25.)]
    save("sizes", ["particle", "um", "found_pct", "three_signals_paired_pct", "wrong_flight_size_pct", "size_error_pct", "low", "high", "flight_size_error_pct", "low", "high", "density_error_pct", "low", "high", "extra_counts"], pool.map(one_size, todo, chunksize=1))


def spread(pool):
    """boards whose small capacitors are off by up to 0.05 pF: before calibration, and after a calibration with test spheres of 1 um"""
    rng = np.random.default_rng(7); rows = []
    boards = [tuple(np.array(D.FARAD) + rng.uniform(-.05e-12, .05e-12, 6)) for _ in range(6)]; todo = [("outdoor", d, b, c) for c in (False, True) for b in boards for d in (.5, .7, 1., 2., 5.)]
    for (_, d, b, c), r in zip(todo, pool.map(one_size, todo, chunksize=1)): rows.append(["yes" if c else "no", boards.index(b) + 1, d, r[2], r[3], r[5], r[8]])
    save("spread", ["calibrated", "board", "um", "found_pct", "three_signals_paired_pct", "size_error_pct", "flight_size_error_pct"], rows)


def swing(a):
    """small particles while the stray light of every sensor swings: nA is the height of the swing above its middle"""
    d, na, hz = a; S.build(); rng = np.random.default_rng(int(d*1000 + 10*na + hz)); air = S.Air(CASE); m = 500; dd = np.full(m, d); n = 62000 + 1600*m
    t = 60000 + np.arange(m)*1600. + rng.random(m); wave = na*1e-9*np.sin(2*np.pi*hz*np.arange(n)/D.FS + rng.random()*6)[:, None]/D.STEP
    x, tv = air.samples(rng, dd, t, n, bias=wave); p, _ = S.count(x); k = S.pair_up(tv[:, 2], dd, p); q = p[k[k >= 0]]
    return [d, na, hz, 100*len(q)/m, 100*float(np.median(q["um"]/d) - 1), int((p["time"] > 8192).sum()) - len(q)]


def swings(pool):
    todo = [(d, *w) for d in (.15, .2, .5) for w in ((0., 0.), (3., 20.), (3., 50.), (3., 100.), (3., 200.), (1., 500.))]
    save("swings", ["um", "swing_nA", "swing_Hz", "found_pct", "size_error_pct", "extra_counts"], pool.map(swing, todo, chunksize=1))


def jumped(a):
    """the stray light jumps and stays: how long until particles are found again?"""
    na, dense = a; S.build(); rng = np.random.default_rng(5); air = S.Air(CASE); m = 2000; n = 60000 + dense*m; at = 60000 + dense*m//4; dd = np.full(m, .3)
    t = 60000 + np.arange(m)*float(dense) + rng.random(m); step = na*1e-9*(np.arange(n) > at)[:, None]/D.STEP; x, tv = air.samples(rng, dd, t, n, bias=step); p, _ = S.count(x)
    k = S.pair_up(tv[:, 2], dd, p); missed = tv[(tv[:, 2] > at) & (k < 0), 2]; extra = np.delete(p["time"], k[k >= 0]); ms = lambda v: 1e3*float(v.max() - at)/D.FS if len(v) else 0.
    return [na, dense, len(missed), ms(missed), len(extra), ms(extra)]


def jump(pool):
    save("jump", ["jump_nA", "samples_between_particles", "missed", "ms_until_all_found", "extra_counts", "ms_until_no_extra_counts"], pool.map(jumped, [(j, g) for j in (-30., 3., 30., 300.) for g in (150, 800)], chunksize=1))


def two(a):
    """a 1 um particle and a second one whose violet signal comes dt later"""
    second, dt = a; S.build(); rng = np.random.default_rng(int(1e4*second + 100*dt + 5000)); air = S.Air(CASE); m = 300
    v = [np.interp(np.log(q*np.sqrt(1.5)), np.log(air.size), air.arrive[:, 2]) for q in (1., second)]; t = 60000 + np.arange(m)*500. + rng.random(m)
    d = np.r_[np.full(m, 1.), np.full(m, second)]; tt = np.r_[t, t + v[0] - v[1] + dt*3]; x, tv = air.samples(rng, d, tt, 62000 + 500*m)
    p, _ = S.count(x); k = S.pair_up(tv[:, 2], d, p); a, b = k[:m], k[m:]; ok = (a >= 0) & (p["kind"][a] == 1); e = p["flight_um"][a]/np.sqrt(1.5) - 1
    return [second, dt, 100*float((ok & (abs(e) < .15)).mean()), 100*float((ok & (abs(e) >= .15)).mean()), 100*float((b >= 0).mean())]


def pairs(pool):
    save("pairs", ["second_um", "violet_later_by_us", "first_flight_size_right_pct", "first_flight_size_wrong_pct", "second_counted_pct"],
         pool.map(two, [(s, t) for s in (.13, .25, .5, 1.) for t in (-5.3, -2.7, -1., -.4, .4, 1., 2.7, 5.3)], chunksize=1))


EDGES = (.15, .2, .3, .5, 1., 2.5, 10.)


def mixture(a):
    """particles at random times. Quiet stretches between them are shortened to 130 us, longer than any flight"""
    name, part = a; groups, kind = AIR[name]; S.build(); rng = np.random.default_rng(100 + part); air = S.Air(CASE, PARTICLES[kind], DENSITY.get(kind, 1.5))
    volume = {"clean room": 60., "smoke": .6, "dust": 2.}.get(name, 2.); d = draw(groups, volume, rng, .07, 30.); rng.shuffle(d)
    gap = rng.exponential(volume/FLOW*D.FS/len(d), len(d)); t = 60000 + np.cumsum(np.minimum(gap, 400.)); x, tv = air.samples(rng, d, t, int(t[-1]) + 2000)
    p, crowded = S.count(x); k = S.pair_up(tv[:, 2], d, p); h = lambda v: np.histogram(v, EDGES)[0]
    if not len(p): raise RuntimeError(f"{name}: nothing counted. Violet sensor at {x[:, 5].mean():.0f} of {D.FULL:.0f} steps")
    big = (d > .5) & (d*np.sqrt(air.density) < 38); full = (k >= 0) & (p["kind"][k] == 1); timed = p["flight_um"][k] > 0; fl = p["flight_um"][k]/d/np.sqrt(air.density) - 1
    rho = p["flight_um"][p["kind"] == 1]; op = p["optical"][p["kind"] == 1]; use = (rho > .7) & (rho < 3)
    return volume, h(d), h(p["um"]), int(big.sum()), int((big & full).sum()), int((big & full & timed & (abs(fl) > .15)).sum()), list((rho[use]/op[use])**2), float((gap < 45).mean()), crowded, int((p["kind"] == 2).sum())


def air(pool):
    rows = []; todo = [(n, i) for n in AIR for i in range(4)]; got = list(pool.map(mixture, todo, chunksize=1))
    for n in AIR:
        r = [g for (m, _), g in zip(todo, got) if m == n]; true, seen = sum(g[1] for g in r), sum(g[2] for g in r); big, full, wrong = (sum(g[i] for g in r) for i in (3, 4, 5)); rho = np.concatenate([g[6] for g in r])
        err = lambda s: 100*(float(seen[s].sum())/max(true[s].sum(), 1) - 1)
        rows.append([n, sum(g[0] for g in r), int(true.sum()), err(slice(0, None)), err(slice(2, None)), err(slice(3, None)), 100*np.mean([g[7] for g in r]), 100*full/max(big, 1), 100*wrong/max(big, 1), float(np.median(rho)) if len(rho) > 9 else np.nan, DENSITY.get(AIR[n][1], 1.5), sum(g[8] for g in r), "/".join(map(str, true)), "/".join(map(str, seen))])
    save("air", ["air", "cm3", "particles_above_0.15", "count_error_pct", "error_above_0.3", "error_above_0.5", "another_within_15us_pct", "above_0.5_paired_pct", "above_0.5_wrong_flight_size_pct", "density_found", "true_density", "cut_short", "true_per_class", "counted_per_class"], rows)


def nothing(seed):
    S.build(); air = S.Air(CASE); x, _ = air.samples(np.random.default_rng(seed), np.array([.1]), np.array([100.]), int(2*D.FS)); return len(S.count(x)[0])


def empty(pool):
    """counts in air without particles"""
    n = list(pool.map(nothing, range(50), chunksize=1)); save("empty", ["seconds", "false_counts"], [[2*len(n), sum(n)]])


def height(pool):
    """converter steps of every signal against the noise and the limit, no filter in the way"""
    um = np.array([.1, .12, .15, .2, .3, .5, 1., 2., 5., 10.]); top = D.steps(lambda nm: 1.5 + 0j, um)[0]; noise = [np.sqrt(D.alike(D.chain(s, CASE)[1], 1)[0]) for s in range(6)]
    names = "ring 45 90 135 tilted violet".split(); kept = np.array([D.pulses(D.chain(s)[0], D.SIGMA, np.arange(0, 1e-6, 1e-8)).max(1) for s in range(6)]).T
    save("height", ["sensor", "colour", "noise_steps", "limit_steps", *[f"{d}um" for d in um]], [[names[s], ("green", "red", "violet")[c], float(noise[s]), int(D.FULL), *[float(top[i, c, s].mean()*kept[c, s]) for i in range(len(um))]] for s in range(6) for c in range(3) if top[-1, c, s].mean() > 0])


if __name__ == "__main__":
    with ProcessPoolExecutor(4) as pool:
        for n in ([sys.argv[1]] if len(sys.argv) > 1 else ["height", "sizes", "pairs", "air", "empty", "spread", "swings", "jump"]): globals()[n](pool)
