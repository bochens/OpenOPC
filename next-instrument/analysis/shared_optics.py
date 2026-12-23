"""Can one lens pair and one sensor collect light from two separate laser sheets?

Traces rays from points near the two light spots through real catalogue lens
shapes, through a small window (field stop) and onto the sensor. The window
blocks the lit nozzle tip but must pass both spots equally.

x runs along the air jet (0 is midway between the sheets), z along the lens
axis, all in mm. Lens shapes are from the makers' published data.
"""
import csv, os
import numpy as np

GLASS = {  # Schott Sellmeier coefficients
    "N-BAF10": ((1.5851495, .143559385, 1.08521269), (.00926681282, .0424489805, 105.613573)),
    "N-SF10": ((1.62153902, .256287842, 1.64447552), (.0122241457, .0595736775, 147.468793)),
    "N-SF6HT": ((1.77931763, .338149866, 2.08734474), (.0133714182, .0617533621, 174.01759)),
}


def index(glass, nm):
    if glass == "air": return 1.
    if glass == "B270": return 1.5120 + 0.00364*(1000/nm)**2     # 1.534 at 405 nm, 1.521 at 638 nm
    b, c = GLASS[glass]; w = (nm/1000)**2
    return np.sqrt(1 + sum(p*w/(w - q) for p, q in zip(b, c)))


# each surface: position z, radius (inf = flat), conic, r^4 coefficient, glass after it, clear radius
def doublet(r1, r2, r3, t1, t2, g1, g2, clear):
    """Two-glass lens. flip=True puts the flatter side towards the spot."""
    def lens(z, flip):
        if flip: return [(z, -r3, 0, 0, g2, clear), (z + t2, -r2, 0, 0, g1, clear), (z + t1 + t2, -r1, 0, 0, "air", clear)]
        return [(z, r1, 0, 0, g1, clear), (z + t1, r2, 0, 0, g2, clear), (z + t1 + t2, r3, 0, 0, "air", clear)]
    return lens


F25 = doublet(18.8, -10.6, -68.1, 5, 2, "N-BAF10", "N-SF10", 5.9)        # Thorlabs AC127-025-A
F19 = doublet(12.9, -11.0, -59.3, 4.5, 1.5, "N-BAF10", "N-SF6HT", 5.9)   # Thorlabs AC127-019-A


def condenser(z, flip):
    """ACL1815U, 15 mm focal length, one glass."""
    k, a = -1.817, 2.93e-4
    if flip: return [(z, np.inf, 0, 0, "B270", 8.6), (z + 8.2, -7.82, k, -a, "air", 8.6)]
    return [(z, 7.82, k, a, "B270", 8.6), (z + 8.2, np.inf, 0, 0, "air", 8.6)]


def sag(r2, s):
    _, R, k, a, _, _ = s
    c = 0. if np.isinf(R) else 1/R
    return c*r2/(1 + np.sqrt(np.maximum(1 - (1 + k)*c*c*r2, 1e-9))) + a*r2*r2


def trace(p, d, surfaces, nm):
    """p, d: arrays (rays, 3). Returns position, direction, and which rays got through."""
    ok = np.ones(len(p), bool); n1 = 1.
    for s in surfaces:
        t = (s[0] - p[:, 2])/d[:, 2]
        for _ in range(12):
            q = p + t[:, None]*d; r2 = q[:, 0]**2 + q[:, 1]**2
            h = 1e-4; g = (sag(r2 + h, s) - sag(np.maximum(r2 - h, 0), s))/(h + np.minimum(r2, h))
            f = q[:, 2] - s[0] - sag(r2, s)
            t = t - f/(d[:, 2] - 2*g*(q[:, 0]*d[:, 0] + q[:, 1]*d[:, 1]))
        p = p + t[:, None]*d; r2 = p[:, 0]**2 + p[:, 1]**2; ok &= r2 < s[5]**2
        nv = np.stack([-2*g*p[:, 0], -2*g*p[:, 1], np.ones(len(p))], 1); nv /= np.linalg.norm(nv, axis=1)[:, None]
        n2 = index(s[4], nm); mu = n1/n2; c = (d*nv).sum(1)
        root = 1 - mu**2*(1 - c*c); ok &= root > 0
        d = mu*d + (np.sqrt(np.maximum(root, 0)) - mu*c)[:, None]*nv; n1 = n2
    return p, d, ok


def cone(inner, outer, n=4000):
    """Evenly spread directions between two half-angles (degrees) around z."""
    i = np.arange(n) + .5; c0, c1 = np.cos(np.deg2rad([inner, outer]))
    c = c0 + (c1 - c0)*i/n; f = i*np.pi*(3 - np.sqrt(5)); s = np.sqrt(1 - c*c)
    return np.stack([s*np.cos(f), s*np.sin(f), c], 1)


# view: angle between the lens axis and the air jet. window: half-width beyond the outer sheets, mm
SETUPS = {
    "side": dict(lens=F25, bfl=21.47, thick=7., inner=0., outer=12., view=90., margin=.10),
    "tilted": dict(lens=F25, bfl=21.47, thick=7., inner=0., outer=12., view=35., margin=.06),
    "forward ring, 12-18 deg": dict(lens=F19, bfl=15.7, thick=6., inner=12., outer=18., view=90., margin=.11),
    "forward ring, 12-30 deg, condenser": dict(lens=condenser, bfl=10., thick=8.2, inner=12., outer=30., view=90., margin=.10),
}


def build(o, first, gap=6.):
    a = o["lens"](first, True); b = o["lens"](first + o["thick"] + gap, False)
    return a + b


def at_stop(o, first, stop, x, y, z, nm):
    d = cone(o["inner"], o["outer"]); p = np.tile([x, y, z], (len(d), 1)).astype(float)
    p, d, ok = trace(p, d, build(o, first), nm)
    q = p + ((stop - p[:, 2])/d[:, 2])[:, None]*d
    return q, d, ok


def focus(o):
    """Lens and window positions giving the smallest blur, both colours together."""
    best = None
    for first in np.linspace(o["bfl"] - 1.5, o["bfl"] + 1.5, 31):
        rays = [at_stop(o, first, 0., 0, 0, 0, nm) for nm in (405, 638)]
        end = first + 2*o["thick"] + 6
        for stop in np.linspace(end + o["bfl"] - 4, end + o["bfl"] + 4, 81):
            r = np.concatenate([(q + stop/d[:, 2][:, None]*d)[ok][:, :2] for q, d, ok in rays])
            v = np.sqrt((r**2).sum(1).mean())
            if best is None or v < best[0]: best = v, first, stop
    return best


def along_jet(o, u):
    """Where a point u mm down the jet sits, seen from the lens: (sideways, towards the lens)."""
    a = np.deg2rad(o["view"]); return u*np.sin(a), u*np.cos(a)


if __name__ == "__main__":
    rows = []
    for name, o in SETUPS.items():
        blur, first, stop = focus(o)
        spots = [np.sqrt(((lambda r: r - r.mean(0))(at_stop(o, first, stop, 0, 0, 0, nm)[0][:, :2])**2).sum(1).mean())*1e3 for nm in (405, 638)]
        print(f"\n{name}: lens {first:.2f} mm from the spot, window at {stop:.2f} mm, rms blur {spots[0]:.0f} and {spots[1]:.0f} um")
        for gap in (.1, .3, 1., 3.):
            half = gap/2*np.sin(np.deg2rad(o["view"])) + o["margin"]
            def kept(u, nm, across=0., depth=0., shift=0.):
                x, z = along_jet(o, u); q, _, ok = at_stop(o, first, stop, x, across, z + depth, nm)
                return np.mean(ok & (abs(q[:, 0] - shift) < half) & (abs(q[:, 1]) < .4))
            sheets = ((-gap/2, 405), (gap/2, 638)); centre = [kept(*s) for s in sheets]
            # a particle can be anywhere in the sample stream, 0.06 mm in radius
            wander = 100*max(abs(kept(u, nm, a, b)/c - 1) for (u, nm), c in zip(sheets, centre) for a in (-.06, .06) for b in (-.06, .06))
            moved = 100*max(abs(kept(u, nm, shift=s)/c - 1) for (u, nm), c in zip(sheets, centre) for s in (-.025, .025))
            tip = 100*max(kept(-gap/2 - .2, nm, y) for nm in (405, 638) for y in (0, .15))
            rows.append([name, gap, 2*half, 100*centre[0], 100*centre[1], wander, moved, tip])
            print("  sheets %.1f mm apart, window %.2f mm: kept %.1f %% violet, %.1f %% red; changes %.1f %% with particle position, "
                  "%.1f %% if the window is 25 um off; nozzle tip %.2f %%" % tuple(rows[-1][1:]))
    os.makedirs("results", exist_ok=True)
    with open("results/shared_optics.csv", "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["optics", "sheet_gap_mm", "window_mm", "violet_kept_pct", "red_kept_pct", "position_change_pct", "window_25um_off_change_pct", "nozzle_tip_passed_pct"])
        w.writerows([[round(v, 3) if isinstance(v, float) else v for v in r] for r in rows])
