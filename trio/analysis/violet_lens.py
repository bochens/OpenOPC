"""How much of a particle's violet light reaches the violet sensor through its two lenses?

Rays start in the air jet, fill a cone, and are bent at every lens and filter face of the drawn tube. The front lens follows
its maker's curve, and so does the rear lens (radius 5.49 mm, conic -0.623, 5.8 mm thick, B270 glass).
What the filter absorbs and reflects is left out here: the signal calculation counts it separately.
Run:  python violet_lens.py      writes results/violet_lens.csv
"""
import csv, pathlib
import numpy as np

HERE = pathlib.Path(__file__).resolve().parent
rng = np.random.default_rng(3)
N = 200000
NM = .405
COAT = .45                                     # a face with the lenses' coating reflects about this much of what bare glass does
BOARD = 35.0                                   # mm from the violet sheet to the sensor board, on four 0.3 mm washers
SEAT = 2.8                                     # the sensor's maker draws the chip 2.8 mm above the seat of the can
CHIP = BOARD - SEAT
JET = .036                                     # mm, half width of the particle stream


def glass(nd, v):
    """index at 405 nm from the index and Abbe number at 588 nm (two-term Cauchy)"""
    b = (nd - 1)/v/(1/.4861**2 - 1/.6563**2); return nd - b/.5876**2 + b/NM**2


def b270(um):
    """B270, the glass of the rear lens: the glass maker's dispersion formula"""
    l = um*um; return np.sqrt(1 + 1.03620383*l/(l - .00636947962) + .249213863*l/(l - .0225584069) + .860667704*l/(l - 108.489755))


CROWN = glass(1.523, 58.6); REAR = b270(NM); FILTER = glass(1.5231, 59)
# curved face of the front lens, published (sag from its top, mm): radius, conic, r^4, r^6, ...
FRONT = (4.7531, -1.205070933941, 5.3324182908e-4, 1.116288700581e-5, -3.745566605609e-7, -7.634201667258e-9, 1.360220018284e-10)
BACK = (5.49, -.623)                           # curved face of the rear lens, published: radius and conic, no higher terms
REAR_THICK = 5.8                               # mm at its centre, published


def sag(r2, shape):
    c, k = 1/shape[0], shape[1]; root = np.sqrt(np.maximum(1 - (1 + k)*c*c*r2, 1e-9)); z = c*r2/(1 + root); dz = c/root*.5      # slope with r^2
    for i, a in enumerate(shape[2:]): z = z + a*r2**(i + 2); dz = dz + (i + 2)*a*r2**(i + 1)
    return z, dz


def cross(p, d, z0, sign, shape, off, n1, n2, clear):
    """go to the face z = z0 + sign*sag, bend there. off: sideways shift of the lens"""
    t = (z0 - p[:, 2])/d[:, 2]
    for _ in range(12):
        q = p + d*t[:, None]; x, y = q[:, 0] - off[0], q[:, 1] - off[1]
        s, ds = sag(x*x + y*y, shape) if shape else (0*x, 0*x)
        f = q[:, 2] - z0 - sign*s; slope = d[:, 2] - sign*ds*2*(x*d[:, 0] + y*d[:, 1]); t = t - f/slope
    q = p + d*t[:, None]; x, y = q[:, 0] - off[0], q[:, 1] - off[1]; _, ds = sag(x*x + y*y, shape) if shape else (0, 0*x)
    n = np.c_[-sign*2*ds*x, -sign*2*ds*y, np.ones(len(x))]; n /= np.linalg.norm(n, axis=1)[:, None]
    c = (d*n).sum(1); r = n1/n2; k = 1 - r*r*(1 - c*c); ok = (k > 0) & (np.hypot(x, y) < clear)
    ct = np.sqrt(np.maximum(k, 0)); out = r*d + (ct - r*c)[:, None]*n
    lost = .5*(((n1*c - n2*ct)/(n1*c + n2*ct))**2 + ((n1*ct - n2*c)/(n1*ct + n2*c))**2)
    return q, out/np.linalg.norm(out, axis=1)[:, None], ok, 1 - lost


def trace(at=(0, 0, 0), cone=50., front=(0, 0), rear=(0, 0), gap1=0., gap2=0., wide=1., back=BACK):
    """rays behind the rear lens, their share of the light, and which got through. Heights as drawn, from the violet sheet"""
    u = rng.uniform(np.cos(np.radians(cone)), 1, N); f = rng.uniform(0, 2*np.pi, N); s = np.sqrt(1 - u*u)
    p = np.c_[rng.normal(0, JET/2, (N, 2)), np.zeros(N)] + np.asarray(at, float); d = np.c_[s*np.cos(f), s*np.sin(f), u]
    ok = np.ones(N, bool); w = np.ones(N)
    r = p + d*((4.2 - p[:, 2])/d[:, 2])[:, None]; ok &= np.hypot(r[:, 0], r[:, 1]) < 5.8                      # front rim of the tube
    a = 3.7 + gap1; top = a + 7.5; b = top + 9.0 + gap2
    for z, sg, sh, off, n1, n2, cl in ((a, 1, (15.649, 0), front, 1, CROWN, 6.1), (top, -1, FRONT, front, CROWN, 1, 5.95), (12.2, 1, None, (0, 0), 1, FILTER, 6.2),
                                       (15.2, 1, None, (0, 0), FILTER, 1, 5.99), (b, 1, back, rear, 1, REAR, 5.3), (b + REAR_THICK, 1, None, rear, REAR, 1, 5.3)):
        p, d, o, t = cross(p, d, z, sg, sh, off, n1, n2, cl); ok &= o; w = w*(1 - COAT*(1 - t)) if FILTER not in (n1, n2) else w
    return p, d, w, ok


def caught(ray, z, chip=.5, off=(0, 0)):
    p, d, w, ok = ray; q = p + d*((z - p[:, 2])/d[:, 2])[:, None]
    return float((w*(ok & (np.hypot(q[:, 0] - off[0], q[:, 1] - off[1]) < chip))).sum()/N)


def best(ray, **kw):
    z = np.arange(28, 38, .05); c = np.array([caught(ray, a, **kw) for a in z]); i = c.argmax(); keep = z[c > .95*c[i]]
    return (keep[0] + keep[-1])/2, c[i], keep[0], keep[-1]


if __name__ == "__main__":
    rows = []
    def show(name, chip=.5, **kw):
        ray = trace(**kw); z, c, lo, hi = best(ray, chip=chip); g = caught(ray, 1e-9 + z, chip=9.)
        rows.append([name, round(100*g, 1), round(100*c, 1), round(z, 2), round(lo, 2), round(hi, 2)]); print(*rows[-1], sep="\t")
        return z
    print("case\tthrough_the_lenses_pct\ton_the_sensor_pct\tmiddle_of_focus_mm\t95pct_from\tto")
    z0 = show("as drawn, 1.0 mm sensor")
    show("as drawn, 1.2 mm sensor", chip=.6)
    for n, kw in (("particle 0.1 mm off in x", dict(at=(.1, 0, 0))), ("particle 0.2 mm too near", dict(at=(0, 0, .2))), ("particle 0.2 mm too far", dict(at=(0, 0, -.2))), ("front lens 0.1 mm off", dict(front=(.1, 0))),
                  ("rear lens 0.1 mm off", dict(rear=(.1, 0))), ("rear lens 5% stronger", dict(back=(BACK[0]/1.05, BACK[1]))), ("rear lens 5% weaker", dict(back=(BACK[0]*1.05, BACK[1])))):
        show(n, **kw); show(n + ", 1.2 mm sensor", chip=.6, **kw)
    ray = trace()
    for off in (.1, .2, .3): print(f"sensor {off} mm off: {100*caught(ray, z0, off=(off, 0)):.1f} %  (1.2 mm: {100*caught(ray, z0, chip=.6, off=(off, 0)):.1f} %)")
    for n in range(7): print(f"{n} washers, chip {CHIP + .3*(n - 4):.1f} mm from the light sheet: {100*caught(ray, CHIP + .3*(n - 4)):.1f} %")
    for dz in (.3, .6, .9, 1.2, 1.5): print(f"sensor {dz} mm out of focus: {100*min(caught(ray, z0 - dz), caught(ray, z0 + dz)):.1f} %  (1.2 mm: {100*min(caught(ray, z0 - dz, chip=.6), caught(ray, z0 + dz, chip=.6)):.1f} %)")
    with open(HERE/"results/violet_lens.csv", "w", newline="") as f: csv.writer(f).writerows([["case", "through_the_lenses_pct", "on_the_sensor_pct", "middle_of_focus_mm", "95pct_from", "to"], *rows])
