"""Do Trio's scatter signals get mixed up when particles come close together?

Particles of random size arrive at random moments. Each one makes a scatter signal at the green, red
and violet sheet if it is bright enough. The five angle sensors (added up here) see all three
scatter signals; the wide sensor sees violet only. The sampled, noisy traces go through the pairing
rules below, which know nothing about the true particles. Then the result is compared.

PAIRING RULES (for the firmware)
 1. Work back from violet. Every counted particle has a violet scatter signal in the wide sensor.
 2. Take the largest scatter signal first, subtract its known shape, then look again. A scatter signal next to a
    much larger one must also exceed 2 % of that larger one.
 3. For each violet scatter signal, list the angle-sensor scatter signals that came one red-violet flight and one
    green-violet flight earlier (windows below).
 4. Accept a green-red-violet triple only if its two time gaps fit one particle size at an air speed
    within 1 % of the present one, and its three brightnesses fit that size roughly.
 5. A green or red scatter signal can belong to one particle only. If two particles want the same one, or if two triples
    fit equally well, both keep their optical size, and neither gets a flight-time size.
    EVENT CLASSES, counted separately: small = violet only; full = a clean triple; unclear = more scatter signals than one particle
    can make, so timing is thrown away; damaged = bright violet, but no triple that fits.
 5b. If a bright violet scatter signal without a good triple lies within one green-violet flight of another bright one, both lose
    their flight-time size, because their green and red scatter signals may be swapped.
 5c. Flight time gives a size only above 0.5 um. Below that, particles keep up with the air and only the optical size is used.
 6. A violet scatter signal alone is a small particle: optical size only. If violet is bright enough that green and red
    should have been seen, mark it as damaged and leave it out of the density statistics.
"""
import numpy as np, sys
import trio as T, order as O, scattering as sc
from common import write

SPEED, FLOW_SAMPLE, DT = 80., .46, 50e-9
GOALS = (.15e-3, .35e-3, .55e-3); SIG = np.array([35e-6, 38e-6, 24e-6])/4/SPEED        # s, green red violet
GRID = np.geomspace(.1, 10, 41)
LOOK = .35                                    # scatter brightness may differ from the expected one by this much (sd of the logarithm)


O.W = T.W = (*sc.theta_weights(), *sc.angular_functions(130, np.cos(sc.THETA)))      # enough terms for 10 um in violet


def tables():
    t = T.fly(GRID, SPEED, GOALS, np.pi/4*.2e-3**2*SPEED, n=5).mean(1)                # arrival at each sheet after green
    keep = O.SIZES; O.SIZES = tuple(GRID); tab = O.table(); O.SIZES = keep
    ang = np.array([np.sqrt(np.sum([x**2 for (c, n), x in tab.items() if c == col], 0)) for col in O.LASER]).T
    cs = np.array([sc.collected(d, np.array([1.45 + 1e-5j]), 405, *T.W)[0, T.WIDE] for d in GRID])
    ref = T.violet(SPEED, thick=24e-6)[0]; i = T.SMALL.index(.2); c0 = T.CROSS[.2]*1e12
    return t, ang, ref[i]*cs/c0


TT, ANG, WIDE = tables()
lg = np.log(GRID)
at = lambda d, tab: np.array([np.interp(np.log(d), lg, tab[:, j]) for j in range(tab.shape[1])]).T


def particles(rng, n, conc):
    """sizes > 0.12 um: a fine outdoor mode, a mode near 0.35 um and coarse dust; arrival times at green"""
    u = rng.random(3*n); d = np.where(u < .80, rng.lognormal(np.log(.12), .45, 3*n), np.where(u < .995, rng.lognormal(np.log(.33), .35, 3*n), rng.lognormal(np.log(2.), .55, 3*n)))
    d = d[(d > .12) & (d < 9)][:n]; return d, np.cumsum(rng.exponential(1/(conc*FLOW_SAMPLE), d.size))


def trace(rng, d, t0, speed):
    """filtered traces in units of noise. Returns time axis, angle trace, wide trace, true crossing times"""
    cross = t0[:, None] + at(d, TT)/speed[:, None]; look = np.exp(LOOK*rng.standard_normal((d.size, 4)) - LOOK**2/2)
    a = np.exp(at(d, np.log(ANG)))*look[:, :3]; w = np.exp(np.interp(np.log(d), lg, np.log(WIDE)))*look[:, 3]
    start = cross.min() - 1.5e-6; time = np.arange(start, cross.max() + 1.5e-6, DT)
    shape = lambda c, s: np.exp(-(time[:, None] - c)**2/4/s**2)
    angle = sum(shape(cross[:, j], SIG[j])@a[:, j] for j in range(3)); wide = shape(cross[:, 2], SIG[2])@w
    k = np.exp(-(np.arange(-8, 9)*DT)**2/2/SIG[1]**2); k /= np.sqrt((k**2).sum())
    noise = lambda x: np.convolve(rng.standard_normal(x.size + 16), k, "valid") + np.sqrt(np.maximum(x, 0))*.15*rng.standard_normal(x.size)
    return time, angle + noise(angle), wide + noise(wide), cross


def flashes(time, y, sig, wrong=.02, limit=5.):
    """rule 2: largest first, subtract, repeat. Returns times, heights, time errors (s)"""
    y = y.copy(); need = np.full(y.size, limit); out = []
    for _ in range(40):
        ok = y > need; ok[:1] = ok[-1:] = False; ok[1:-1] &= (y[1:-1] >= y[:-2]) & (y[1:-1] >= y[2:])
        if not ok.any(): break
        i = np.flatnonzero(ok)[np.argmax(y[ok])]; l = np.log(np.maximum(y[i-1:i+2], .1)); c = l[0] - 2*l[1] + l[2]
        x = 0. if c >= 0 else np.clip(.5*(l[0] - l[2])/c, -.6, .6); t = time[i] + x*DT; h = y[i]*np.exp((x*DT)**2/4/sig**2)
        out.append((t, h, np.hypot(sig*np.sqrt(2)/h, 1e-9)))
        y = y - h*np.exp(-(time - t)**2/4/sig**2); need = np.maximum(need, wrong*h*np.exp(-np.maximum(abs(time - t) - .15e-6, 0)/.25e-6))
    return np.array(sorted(out)).reshape(-1, 3)


def look_up():
    global FINE, T12, T23, AF
    FINE = np.geomspace(.2, 10, 160); a = at(FINE, TT); T12, T23, AF = a[:, 1], a[:, 2] - a[:, 1], np.exp(at(FINE, np.log(ANG)))


look_up()


def match(g, r, v, wide):
    """best aerodynamic size and misfit for one triple (each: time, height, error). Air speed may be off by 0.3 % (1 sd)"""
    a, b = r[0] - g[0], v[0] - r[0]; w1, w2 = 1/(g[2]**2 + r[2]**2 + (2e-3*a)**2), 1/(r[2]**2 + v[2]**2 + (2e-3*b)**2)
    s = (w1*a*T12 + w2*b*T23 + (1/.003)**2)/(w1*T12**2 + w2*T23**2 + (1/.003)**2)
    m = w1*(a - s*T12)**2 + w2*(b - s*T23)**2 + ((s - 1)/.003)**2
    i = np.argmin(m); return FINE[i], m[i], s[i]


def rules(ang, wide):
    lo, hi = .985, 1.015; got = []
    for v in wide:                                   # rule 1
        od = np.exp(np.interp(np.log(v[1]), np.log(np.maximum.accumulate(WIDE)), lg)); tri = []
        R = ang[(ang[:, 0] > v[0] - hi*T23.max()) & (ang[:, 0] < v[0] - lo*T23.min())] if len(ang) else []
        for r in R:
            for g in ang[(ang[:, 0] > r[0] - hi*T12.max()) & (ang[:, 0] < r[0] - lo*T12.min())]:
                d, m, s = match(g, r, v, v[1]); i = np.searchsorted(FINE, np.clip(od, .2, 9.9))      # rule 4
                bright = abs(np.log(g[1]/AF[i, 0])) < 2.2 and abs(np.log(r[1]/AF[i, 1])) < 2.2 and abs(np.log(g[1]/r[1]) - np.log(AF[i, 0]/AF[i, 1])) < 1.8
                if m < 12 and bright: tri.append((m, d, g[0], r[0]))
        got.append([v[0], od, sorted(tri)])
    used = [(t[2][0][2], t[2][0][3]) for t in got if t[2]]; res = []
    for tv, od, tri in got:
        if not tri: res.append((tv, od, np.nan, "damaged" if od > .3 else "small")); continue
        m, d, tg, tr = tri[0]; twice = sum((tg == a) or (tr == b) for a, b in used) > 1 or (len(tri) > 1 and tri[1][0] < m + 4)
        res.append((tv, od, np.nan if twice else d, "unclear" if twice else "full"))
    for i, a in enumerate(res):                      # rule 5b
        if a[1] > .3 and a[3] != "full" and any(j != i and b[1] > .3 and abs(b[0] - a[0]) < 1.05*(T12 + T23).max()*.75 for j, b in enumerate(res)):
            res = [(b[0], b[1], np.nan, "unclear") if b[1] > .3 and b[3] == "full" and abs(b[0] - a[0]) < 1.05*(T12 + T23).max()*.75 else b for b in res]
    return res


def run(conc, n, seed=1, size=None, times=None):
    rng = np.random.default_rng(seed); d, t = particles(rng, n, conc); speed = 1 + .003*rng.standard_normal(d.size)
    cut_ = np.flatnonzero(np.diff(t) > 15e-6) + 1; rows = []
    for g in np.split(np.arange(d.size), cut_):
        alone = g.size == 1; time, a, w, cross = trace(rng, d[g], t[g] - t[g[0]], speed[g]); res = rules(flashes(time, a, SIG[1]*.93), flashes(time, w, SIG[2]))
        tv = np.array([x[0] for x in res]); free = np.ones(len(res), bool)
        for i in np.argsort(-d[g]):
            j = np.flatnonzero(free & (abs(tv - cross[i, 2]) < .08e-6)); k = j[np.argmin(abs(tv[j] - cross[i, 2]))] if j.size else -1
            if k >= 0: free[k] = False
            rows.append((d[g][i], alone, res[k][3] if k >= 0 else "lost", res[k][2] if k >= 0 else np.nan))
    return rows


CLASSES = ((.12, .18), (.18, .3), (.3, .5), (.5, 1.), (1., 9.))
if __name__ == "__main__":
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 40000; out = []
    print("flight times us (green-red, red-violet) at 0.3 0.5 1 2 5 um:", [(round(1e6*np.interp(np.log(x), np.log(FINE), T12), 3), round(1e6*np.interp(np.log(x), np.log(FINE), T23), 3)) for x in (.3, .5, 1, 2, 5)])
    global_goals = {"0.20 mm apart": (.15e-3, .35e-3, .55e-3), "0.05 mm apart, scatter signals touch": (.15e-3, .20e-3, .25e-3)}
    for layout, goals in global_goals.items():
        GOALS = goals; TT, ANG, WIDE = tables(); look_up(); print("\n#### sheets", layout)
        e = T.size_error(GOALS, SPEED, T.stamps(SPEED, "grv"), .003, wrong_gap=.2e-6/(GOALS[1] - GOALS[0])); print("flight-time size error % if each sheet is known to 0.2 um, at", T.SIZES, e.round(1))
        for conc in (300, 3000, 20000):
            rows = run(conc, n); d = np.array([r[0] for r in rows]); kind = np.array([r[2] for r in rows]); aps = np.array([r[3] for r in rows]); alone = np.array([r[1] for r in rows])
            print(f"\n{conc} particles/cm3 above 0.12 um; {100*(1 - alone.mean()):.1f} % have another within 15 us")
            for lo, hi in CLASSES:
                m = (d >= lo) & (d < hi); share = {k: 100*float(np.mean(kind[m] == k)) for k in ("full", "small", "unclear", "damaged", "lost")}
                tol = .15 if lo >= .5 else .5; f = m & (kind == "full"); wrong = 100*float(np.sum(abs(np.log(aps[f]/d[f])) > tol)/m.sum()); err = 100*float(np.median(abs(np.log(aps[f]/d[f])))) if f.any() else np.nan
                print(f"  {lo}-{hi} um ({m.sum()}):", ", ".join(f"{k} {v:.2f}%" for k, v in share.items()), f"| wrong flight-time size (> {100*tol:.0f}%): {wrong:.2f}% | typical size error {err:.1f}%"); out.append([layout, conc, lo, hi, int(m.sum()), *share.values(), wrong, err])
    GOALS = global_goals["0.20 mm apart"]; TT, ANG, WIDE = tables(); look_up()
    write("pairing", ["layout", "per_cm3", "from_um", "to_um", "particles", "full_pct", "violet_only_pct", "unclear_pct", "damaged_pct", "lost_pct", "wrong_flight_size_pct", "typical_size_err_pct"], out)
    # chosen cases
    print("\nA 1 um particle with a second one, second violet scatter signal earlier or later by dt:"); rows = []
    rng = np.random.default_rng(5)
    for second in (.13, .25, .5, 1.):
        for dt in (-5., -2.5, -1., -.4, -.2, -.1, 0., .1, .2, .4, 1., 2.5, 5.):
            ok1 = ok2 = wrong = 0; N = 100
            for _ in range(N):
                d = np.array([1., second]); v = at(d, TT)[:, 2]; t0 = np.array([0., v[0] - v[1] + dt*1e-6]); sp = 1 + .003*rng.standard_normal(2)
                time, a, w, cross = trace(rng, d, t0, sp); res = rules(flashes(time, a, SIG[1]*.93), flashes(time, w, SIG[2])); tv = np.array([x[0] for x in res] or [9.])
                i, j = np.argmin(abs(tv - cross[0, 2])), np.argmin(abs(tv - cross[1, 2]))
                if abs(tv[i] - cross[0, 2]) < .08e-6 and res[i][3] == "full": ok1 += abs(np.log(res[i][2])) < .15; wrong += abs(np.log(res[i][2])) >= .15
                ok2 += (i != j) and abs(tv[j] - cross[1, 2]) < .08e-6
            rows.append([second, dt, 100*ok1/N, 100*wrong/N, 100*ok2/N])
    write("pairing_cases", ["second_um", "violet_dt_us", "large_flight_size_right_pct", "large_flight_size_wrong_pct", "second_seen_pct"], rows)
