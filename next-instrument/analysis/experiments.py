"""The tests behind the design choice. Run: python experiments.py [name ...]"""
import csv, os, sys
import numpy as np
import retrieval as R
import scattering as sc

t = R.build_table()
OUT = os.path.join(R.HERE, "results")
os.makedirs(OUT, exist_ok=True)
MID = (0.3, 0.5, 0.8, 1.2, 2.0)
KEY = {k: R.LAYOUTS[k] for k in (
    "1 colour, 1 wide (405)", "3 colours, 1 wide", "2 colours, 2 angles",
    "1 colour, 4 angles", "1 colour, 8 angles", "2 colours, 4 angles",
    "3 colours, 4 angles", "2 colours, 6 detectors (chosen)")}


def write(name, header, rows):
    with open(os.path.join(OUT, name + ".csv"), "w", newline="") as f:
        w = csv.writer(f); w.writerow(header); w.writerows(rows)
    print("==", name); print(*header, sep="\t")
    for r in rows: print(*[f"{v:.3g}" if isinstance(v, float) else v for v in r], sep="\t")
    sys.stdout.flush()


def run(use, sizes, M, seed=0, **kw):
    Ps, S = [], []
    for d in sizes:
        rng = np.random.default_rng([seed, int(d*1000)]); P = R.population(rng, d, M)
        S.append(R.retrieve(t, R.true_signals(t, P, use), use, rng, **kw)[0]); Ps.append(P)
    return np.concatenate(Ps), np.concatenate(S)


def layouts():
    rows = []
    for name, use in R.LAYOUTS.items():
        for d in R.SIZES:
            P, st = run(use, [d], 150); rows.append([name, len(use), d, *R.summary(P, st)])
    write("layouts", ["layout", "channels", "d_um", "size_err_pct", "n_err", "absorb_wrong_pct", "cover90_pct"], rows)


def calibration():
    rows = []
    for name, use in KEY.items():
        for cal in (.01, .03, .06, .1, .2):
            P, st = run(use, MID, 50, cal=cal); rows.append([name, 100*cal, *R.summary(P, st)])
    write("calibration", ["layout", "cal_err_pct", "size_err_pct", "n_err", "absorb_wrong_pct", "cover90_pct"], rows)


def overlap():
    rows = []
    for name, use in KEY.items():
        for beam in (0., .03, .1, .3):
            P, st = run(use, MID, 50, beam=beam); rows.append([name, 100*beam, *R.summary(P, st)])
    write("beam_overlap", ["layout", "beam_mismatch_pct", "size_err_pct", "n_err", "absorb_wrong_pct", "cover90_pct"], rows)


def undeclared():
    """The error is really 10 %, but the analysis believes 3 %."""
    rows = []
    for name, use in KEY.items():
        for what in ("honest", "calibration", "beam overlap"):
            kw = {} if what == "honest" else dict(assumed=(.03, .03, .03))
            if what == "calibration": kw["cal"] = .1
            if what == "beam overlap": kw["beam"] = .1
            P, st = run(use, MID, 50, **kw)
            rows.append([name, what, *R.summary(P, st)])
    write("undeclared", ["layout", "hidden_error", "size_err_pct", "n_err", "absorb_wrong_pct", "cover90_pct"], rows)


def shapes():
    """Fit a sphere to things that are not spheres."""
    z = np.load("/tmp/openopc_shapes.npz"); keys = list(z["keys"]); names = [n.split("|") for n in z["names"]]
    idx = [keys.index(k) for k in sc.NAMES]
    logc = np.log(z["c"][:, :, idx]).reshape(len(names), -1)
    pair = np.stack([np.log(z["c"][:, :, keys.index(k + "_m")]/z["c"][:, :, keys.index(k)]) for k in ("a45", "a90", "a135")], 2)
    kinds = sorted({(n[0], float(n[1])) for n in names}); rows = []
    for extra in (0., .2):
        for name, use in KEY.items():
            # misfit that only 5 % of true spheres exceed, same analysis settings
            P, st = run(use, MID, 60, assumed=(np.hypot(.03, extra), .03, .03)); limit = np.quantile(st[:, 6], .95)
            for kind, d in kinds:
                sel = [i for i, n in enumerate(names) if n[0] == kind and float(n[1]) == d]
                rep = max(1, 48//len(sel)); L = np.repeat(logc[sel], rep, 0)[:, use]
                st, _ = R.retrieve(t, L, use, np.random.default_rng(5), assumed=(np.hypot(.03, extra), .03, .03))
                e = 100*np.expm1(st[:, 0] - np.log(d))
                rows.append([name, 100*extra, kind, d, float(np.median(e)), float(np.median(abs(e))),
                             float(np.median(st[:, 1])), float(100*np.mean(st[:, 7] > .5)),
                             float(100*np.mean(st[:, 6] > limit)),
                             float(100*np.mean((np.log(d) > st[:, 8]) & (np.log(d) < st[:, 9])))])
    write("shapes", ["layout", "allowed_shape_err_pct", "kind", "d_um", "size_bias_pct", "size_err_pct", "n_found",
                     "called_absorbing_pct", "flagged_not_sphere_pct", "cover90_pct"], rows)
    rows = []
    for kind, d in kinds:
        sel = [i for i, n in enumerate(names) if n[0] == kind and float(n[1]) == d]
        for w, wl in enumerate(sc.WAVELENGTHS):
            # flag when any of the three pairs differs by more than 3 sigma of 4.2 % (two 3 % errors)
            r = pair[sel][:, w]; rows.append([kind, d, wl, *[float(100*np.median(abs(r[:, j]))) for j in range(3)],
                                              float(100*np.mean((abs(r) > .127).any(1)))])
    write("left_right", ["kind", "d_um", "wavelength", "diff45_pct", "diff90_pct", "diff135_pct", "flagged_pct"], rows)


CANDIDATES = {
    "638, wide only": R.layout([638], ["wide"]),
    "405, wide only": R.layout([405], ["wide"]),
    "405+638+850, wide only": R.layout([405, 638, 850], ["wide"]),
    "405, fwd+back": R.layout([405], ["fwd", "back"]),
    "405, 4 angles": R.layout([405], R.FOUR),
    "405, 6 detectors": R.layout([405], R.SIX),
    "405+638, wide only": R.layout([405, 638], ["wide"]),
    "405+638, fwd+back": R.layout([405, 638], ["fwd", "back"]),
    "405+638, 4 angles": R.layout([405, 638], R.FOUR),
    "405+638, 6 detectors": R.layout([405, 638], R.SIX),
    "405+850, 6 detectors": R.layout([405, 850], R.SIX),
    "405+638+850, 6 detectors": R.layout([405, 638, 850], R.SIX),
}


def assembly():
    """Detectors point 1 deg off, openings 0.5 deg off, lasers 3 nm off (1 sigma).

    Each trial is one built instrument. Its detector gains are then set with
    polystyrene spheres of five sizes, as one would in practice, and sizes and
    indices are found with the drawing's geometry. "allowed" is the error the
    analysis assumes per detector.
    """
    from sizedistmerge.optical_geometry import CollectionChannel, CollectionCone
    rng = np.random.default_rng(11); funcs = sc.angular_functions(140, np.cos(sc.THETA))
    good = sc.theta_weights(); psl = (.3, .5, .7, 1.0, 1.6); psl_n = {405: 1.625, 638: 1.587, 850: 1.576}
    truth, P = [], []
    for trial in range(12):
        def bend(c, a, h):
            ax = np.array(c.axis); v = np.cross(ax, rng.normal(size=3)); v /= np.linalg.norm(v)
            return CollectionCone(tuple(ax + np.tan(np.deg2rad(a))*v), c.half_angle_deg + h)
        keep = dict(sc.CHANNELS)
        for k, ch in keep.items():
            a = rng.normal(0, 1.); h = rng.normal(0, .5)
            sc.CHANNELS[k] = CollectionChannel(k, tuple(bend(c, a, h) for c in ch.collect), tuple(bend(c, a, h) for c in ch.exclude))
        bad = sc.theta_weights(); sc.CHANNELS.update(keep)
        wl = np.array(sc.WAVELENGTHS) + rng.normal(0, 3, 3)
        gain = np.array([np.mean([np.log(sc.collected(d, psl_n[w0], w0, *good, *funcs)[0]/sc.collected(d, psl_n[w0], w, *bad, *funcs)[0])
                                  for d in psl], 0) for w0, w in zip(sc.WAVELENGTHS, wl)])
        p = np.concatenate([R.population(rng, d, 8) for d in MID]); P.append(p)
        for q in p:
            row = [np.log(sc.collected(np.exp(q[0]), q[1] + (q[3], 0, -.3*q[3])[j] + 1j*np.exp(q[2] + q[4]*R.LOGW[j]), wl[j], *bad, *funcs)[0]) + gain[j] for j in range(3)]
            truth.append(np.concatenate(row))
    P = np.concatenate(P); truth = np.array(truth); rows = []
    for allowed in (.03, .15):
        for name, use in CANDIDATES.items():
            st, _ = R.retrieve(t, truth[:, use], use, np.random.default_rng(3), assumed=(allowed, .03, .03))
            e = 100*abs(np.expm1(st[:, 0]-P[:, 0]))
            rows.append([name, 100*allowed, *R.summary(P, st), float(np.percentile(e, 90))])
    write("assembly", ["layout", "allowed_err_pct", "size_err_pct", "n_err", "absorb_wrong_pct", "cover90_pct", "size_err_p90_pct"], rows)


def candidates():
    rows = []
    for name, use in CANDIDATES.items():
        for d in (.13, .16, .2, .3, .5, 1., 2., 4., 6.):
            P, st = run(use, [d], 80); rows.append([name, d, *R.summary(P, st)])
    write("candidates", ["layout", "d_um", "size_err_pct", "n_err", "absorb_wrong_pct", "cover90_pct"], rows)


def pair_flag():
    """Share flagged as not a sphere by single left-right pairs at 405 nm."""
    z = np.load("/tmp/openopc_shapes.npz"); keys = list(z["keys"]); names = [n.split("|") for n in z["names"]]
    rows = []
    for kind, d in sorted({(n[0], float(n[1])) for n in names}):
        sel = [i for i, n in enumerate(names) if n[0] == kind and float(n[1]) == d]
        lr = {(w, k): abs(np.log(z["c"][sel, j, keys.index(k+"_m")]/z["c"][sel, j, keys.index(k)])) > .15
              for j, w in enumerate(sc.WAVELENGTHS) for k in ("a45", "a90", "a135")}
        rows.append([kind, d, *[float(100*lr[405, k].mean()) for k in ("a45", "a90", "a135")],
                     float(100*lr[638, "a90"].mean()), float(100*(lr[405, "a90"] | lr[638, "a90"]).mean())])
    write("pair_flag", ["kind", "d_um", "pair45_405", "pair90_405", "pair135_405", "pair90_638", "pair90_either"], rows)


def coated():
    """Soot core in a clear shell, exact coated-ball theory, chosen layout."""
    w = (*sc.theta_weights(), *sc.angular_functions(90, np.cos(sc.THETA))); rows = []
    use = R.LAYOUTS["2 colours, 6 detectors (chosen)"]
    for d in (.2, .3, .5, .8):
        for ratio in (.2, .4, .6):
            rng = np.random.default_rng(9); D = d*np.exp(rng.uniform(-.1, .1, 60))
            c = np.array([[sc.collected_coated(ratio*x, x, 1.95 + .79j, 1.48, wl, *w) for wl in sc.WAVELENGTHS] for x in D])
            for a in (.03, .15):
                P, st = run(use, [d], 100, assumed=(a, .03, .03)); limit = np.quantile(st[:, 6], .95)
                st, _ = R.retrieve(t, np.log(c).reshape(60, -1)[:, use], use, rng, assumed=(a, .03, .03))
                rows.append([d, ratio, 100*a, float(100*np.median(np.expm1(st[:, 0] - np.log(D)))), float(100*np.median(abs(np.expm1(st[:, 0] - np.log(D))))),
                             float(100*np.mean(st[:, 7] > .5)), float(100*np.mean(st[:, 6] > limit))])
    write("coated", ["d_um", "core_over_whole", "allowed_err_pct", "size_bias_pct", "size_err_pct", "called_absorbing_pct", "flagged_pct"], rows)


def dust_size():
    """Size an odd-shaped grain from one signal, with its index known."""
    z = np.load("/tmp/openopc_shapes.npz"); names = [n.split("|") for n in z["names"]]
    keys = list(z["keys"]); w = (*sc.theta_weights(), *sc.angular_functions(90, np.cos(sc.THETA)))
    grid = np.exp(np.linspace(np.log(.12), np.log(3), 260)); rows = []
    for kind, mats in (("dust", (1.56+.006j, 1.54+.0015j, 1.53+.001j)), ("salt_cube", (1.55+0j,)*3)):
        for j, (wl, m) in enumerate(zip(sc.WAVELENGTHS, mats)):
            curve = np.array([sc.collected(d, m, wl, *w)[0] for d in grid])
            for ch in ("wide", "fwd", "a45", "a90", "a135", "back"):
                c = curve[:, sc.NAMES.index(ch)]
                up = np.exp(R.sc_smooth(np.log(grid), np.log(c)))
                e = [100*np.log(np.interp(z["c"][i, j, keys.index(ch)], up, grid)/float(n[1]))
                     for i, n in enumerate(names) if n[0] == kind]
                rows.append([kind, wl, ch, float(np.median(e)), float(np.median(np.abs(e))), float(np.percentile(np.abs(e), 90))])
    write("dust_size", ["kind", "wavelength", "detector", "bias_pct", "median_err_pct", "p90_err_pct"], rows)


if __name__ == "__main__":
    for n in sys.argv[1:] or ["layouts", "calibration", "overlap", "undeclared", "shapes", "dust_size", "pair_flag", "assembly", "candidates", "coated"]: globals()[n]()
