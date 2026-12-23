"""Do the cheap 6 mm, f 12 mm plano-convex lenses work in the side and ring detectors?

Traces rays through real spherical surfaces, from points across the crossing (0.25 mm wide, 0.4 mm tall),
to the pinhole. Lens: Edmund 32-471, N-BK7, 6.00 mm, f 12 mm, 2.4 mm thick (thickness assumed).
"""
import numpy as np
B, C = (1.03961212, .231792344, 1.01046945), (.00600069867, .0200179144, 103.560653)
def index(nm): l = (nm*1e-3)**2; return np.sqrt(1 + sum(b*l/(l - c) for b, c in zip(B, C)))
R, CT, CLEAR = 12*(index(587.6) - 1), 2.4, 2.85

def trace(p, d, surfaces, nm):
    """surfaces: (x of vertex, radius or None, clear radius, True if glass follows). Light goes along +x."""
    n1, ng = 1., index(nm); ok = np.ones(len(p), bool); p = p.copy(); d = d.copy()
    for x, rad, clear, glass in surfaces:
        if rad is None: p = p + d*((x - p[:, 0])/d[:, 0])[:, None]; n = np.tile([-1., 0, 0], (len(p), 1))
        else:
            c = np.array([x + rad, 0, 0]); q = p - c; b = (q*d).sum(1); disc = b*b - (q*q).sum(1) + rad*rad; ok &= disc > 0
            s = np.sqrt(np.maximum(disc, 0)); t = -b - s if rad > 0 else -b + s; p = p + d*t[:, None]; n = (p - c)/abs(rad); n *= -np.sign((n*d).sum(1))[:, None]
        ok &= np.hypot(p[:, 1], p[:, 2]) < clear
        n2 = ng if glass else 1.; mu = n1/n2; ci = -(n*d).sum(1); k = 1 - mu*mu*(1 - ci*ci); ok &= k > 0
        d = mu*d + (mu*ci - np.sqrt(np.maximum(k, 0)))[:, None]*n; n1 = n2
    return p, d, ok

def rays(half, n, rng, inner=0.):
    u = rng.uniform(np.cos(half), np.cos(inner), n); f = rng.uniform(0, 2*np.pi, n); s = np.sqrt(1 - u*u); return np.c_[u, s*np.cos(f), s*np.sin(f)]

def pair(a, b): return [(a, None, CLEAR, True), (a + CT, -R, CLEAR, False), (b, R, CLEAR, True), (b + CT, None, CLEAR, False)]

if __name__ == "__main__":
    rng = np.random.default_rng(0); N = 40000
    print("glass surface radius %.2f mm" % R)
    for name, a, b, cone, inner in (("side", 10.42, 17.4, 13., 0.), ("ring", 7.0, 9.6, 18., 12.), ("ring", 7.4, 10.0, 18., 12.), ("ring", 8.0, 10.6, 18., 12.)):
        p = np.c_[np.zeros(N), rng.uniform(-.125, .125, N), rng.uniform(-.2, .2, N)]; d = rays(np.deg2rad(cone), N, rng, np.deg2rad(inner))
        for nm in (520, 658, 405):
            q, e, ok = trace(p, d, pair(a, b), nm); best = None
            for x in np.arange(b + CT + 6, b + CT + 24, .1):
                h = q + e*((x - q[:, 0])/e[:, 0])[:, None]; r = np.hypot(h[:, 1], h[:, 2]); s = np.quantile(r[ok], .95)
                if best is None or s < best[1]: best = (x, s, r)
            print(f"{name} lens at {a}, {nm} nm: passes lenses {ok.mean():.2f}, best plane {best[0]:.1f} mm, 95% inside radius {best[1]:.2f} mm;", "share in pinhole 0.6/0.8/1.0/1.2:", [round(float((ok & (best[2] < q_/2)).mean()/ok.mean()), 2) for q_ in (.6, .8, 1., 1.2)])
