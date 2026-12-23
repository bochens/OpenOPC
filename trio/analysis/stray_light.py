"""How much laser light reaches each light sensor when there is no particle?

Traces rays through the drawn parts (STL files exported from the model).
1. Forward: the three beams, light scattered by the last lens, and a weak halo around each beam bounce around the
   chamber. Every hit is stored with its power.
2. Backward: from each sensor's field of view, find which surfaces it looks at, and how brightly those surfaces glow.
3. Added on top: light scattered by the air itself, which nothing can remove.

Surface values are typical figures, not measurements of our parts; the cases at the bottom show how much they matter.
"""
import sys, json, numpy as np, trimesh
from scipy.spatial import cKDTree
DIR = sys.argv[1] if len(sys.argv) > 1 else "parts_stl"; N = int(float(sys.argv[2])) if len(sys.argv) > 2 else 400000
CASES = sys.argv[3].split(",") if len(sys.argv) > 3 else None
BODIES = "block nozzle outlet trap_mirror trap_tube laser_arm sheet_lens wide_tube wide_lens needle monitor_frame monitor monitor_white frontring front45 front90 front135 fronttilt".split()
GLASS = {"sheet_lens", "wide_lens", "frontring", "front45", "front90", "front135", "fronttilt"}
# share of light scattered evenly, share reflected like a mirror
MAT = {"black anodised": (.05, .02), "blackened steel": (.08, .05), "bright steel": (.25, .35), "black paint": (.04, .01), "glass": (5e-4, .04), "mirror": (.003, .88), "silicon": (2e-4, .42), "light sensor": (.02, .05), "white": (.9, .02)}
GRAZE = .5   # black coats shine at a flat angle: share added at 90 degrees, falling off as (1 - cos)^5
def material(b, bright=False):
    if b in GLASS: return "glass"
    if b in ("nozzle", "needle", "outlet"): return "bright steel" if bright or b == "outlet" else "blackened steel"
    return {"trap_mirror": "silicon", "trap_tube": "black paint", "monitor": "light sensor", "monitor_white": "white"}.get(b, "black anodised")
# power at the jet (W), side offset at the lens, height at the jet, half width at the last lens
BEAM = {"violet": (.120, 3.7*49.9/54.9, -.2, 1.07), "red": (.045, 0., 0., .96), "green": (.025, -3.7*49.9/54.9, .2, 1.25)}
XL, HZ, WJ = -49.9, .54, .125
k = np.sqrt(.5); t = np.radians(35)
# axis, first lens surface (mm from the crossing), lens radius in use, radius of the spot at the crossing that the sensor sees
DET = {"ring": ((1, 0, 0), 10.2, 4.05, .56), "45": ((k, -k, 0), 12.5, 4.05, .8), "90": ((0, -1, 0), 12.5, 4.05, .8), "135": ((-k, -k, 0), 12.5, 4.05, .8), "tilted": ((0, -np.sin(t), -np.cos(t)), 12.5, 4.05, .8), "wide violet": ((0, 1, 0), 5.0, 6.0, .36)}
RAYLEIGH = {"violet": 4.1e-8, "red": 5.7e-9, "green": 1.5e-8}   # share scattered per mm of air

class Scene:
    def __init__(s, drop=(), tweak=None):
        ms, own = [], []
        s.names = [b for b in BODIES if b not in drop]
        for i, b in enumerate(s.names):
            m = trimesh.load(f"{DIR}/{b}.stl"); m = tweak(b, m) if tweak else m
            ms.append(m); own += [i]*len(m.faces)
        s.mesh = trimesh.util.concatenate(ms); s.own = np.array(own); s.nrm = np.array(s.mesh.face_normals); s.ray = trimesh.ray.ray_pyembree.RayMeshIntersector(s.mesh)
    def hit(s, p, d):
        tri = s.ray.intersects_first(p, d); ok = tri >= 0; q = np.full_like(p, np.nan)
        a = s.mesh.triangles[tri[ok], 0]; n = s.nrm[tri[ok]]; q[ok] = p[ok] + d[ok]*(((a - p[ok])*n).sum(1)/((d[ok]*n).sum(1)))[:, None]
        return tri, q, ok

def frame(n):
    a = np.where(abs(n[:, :1]) < .9, [[1., 0, 0]], [[0, 1., 0]]); u = np.cross(n, a); u /= np.linalg.norm(u, axis=1)[:, None]; return u, np.cross(n, u)
def lambert(n, rng):
    u, v = frame(n); r, f = rng.random(len(n)), rng.random(len(n))*2*np.pi; s = np.sqrt(r); return u*(s*np.cos(f))[:, None] + v*(s*np.sin(f))[:, None] + n*np.sqrt(1 - r)[:, None]

def beam_rays(c, n, rng, grow=1., yaim=0., zaim=0.):
    P, y0, zb, wy = BEAM[c]; a, b = rng.normal(0, .5*grow, (2, n)); f = WJ/(WJ + wy)*49.9
    p0 = np.c_[np.full(n, XL + .02), y0 + a*wy, b*HZ]; p1 = np.c_[np.zeros(n), yaim - a*WJ, zb + zaim + rng.normal(0, .5*.017, n)]; d = p1 - p0
    return p0, d/np.linalg.norm(d, axis=1)[:, None], np.full(n, P/n)

def forward(sc, mats, p, d, w, rng, depth=24):
    keep = []; first = None
    for step in range(depth):
        tri, q, ok = sc.hit(p, d); p, d, w, tri, q = p[ok], d[ok], w[ok], tri[ok], q[ok]; own = sc.own[tri]; keep.append((q, own, w, tri))
        if first is None: first = (q, own, w)
        rd, rs = mats[own].T; n = sc.nrm[tri]; n = n*-np.sign((n*d).sum(1))[:, None]; rs = rs + np.where(np.isin(own, sc.rough), GRAZE*(1 + (n*d).sum(1))**5*(1 - rd - rs), 0); spec = rng.random(len(w))*(rd + rs) < rs
        d2 = d - 2*(d*n).sum(1)[:, None]*n; df = lambert(n, rng); blur = np.where(np.isin(own, sc.rough), .12, .002)[:, None]*rng.normal(size=d.shape); d2 = d2 + blur; d2 /= np.linalg.norm(d2, axis=1)[:, None]
        d = np.where(spec[:, None], d2, df); w = w*(rd + rs); p = q + n*1e-4; live = (w > 1e-16) & ((d*n).sum(1) > 0); p, d, w = p[live], d[live], w[live]
        if not len(w): break
    return [np.concatenate([a[i] for a in keep]) for i in range(4)], first

def run(name, rng, mats=None, halo=.005, tis=5e-4, drop=(), tweak=None, yaim=0., zaim=0., show=False, bright=False, view=1.):
    sc = Scene(drop, tweak); M = dict(MAT); M.update(mats or {}); mat = [material(b, bright) for b in sc.names]; T = np.array([M[m] for m in mat]); sc.rough = [i for i, m in enumerate(mat) if m not in ("glass", "mirror", "silicon")]
    out = {d: {} for d in DET}; why = {}; mon = {}
    for c in BEAM:
        P = BEAM[c][0]; src = {"beam": beam_rays(c, N, rng, 1., yaim, zaim)}
        p, d, w = beam_rays(c, N, rng, 2.5, yaim, zaim); src["halo"] = (p, d, w*halo)
        p, d, w = beam_rays(c, N, rng, 1., yaim, zaim); th = np.exp(rng.uniform(np.log(.004), np.log(1.5), N)); f = rng.uniform(0, 2*np.pi, N); u, v = frame(d); d = d*np.cos(th)[:, None] + u*(np.sin(th)*np.cos(f))[:, None] + v*(np.sin(th)*np.sin(f))[:, None]; src["lens scatter"] = (p, d, w*tis*2)
        for s, (p, d, w) in src.items():
            r = np.hypot(p[:, 1], p[:, 2]); m = r < 5.8; (q, own, wh, tri), first = forward(sc, T, p[m], d[m], w[m], rng)
            if show and s == "beam":
                q1, o1, w1 = first; print(f"  {c} beam lands on:", {sc.names[i]: float('%.2g' % (w1[o1 == i].sum()/P)) for i in np.unique(o1)})
            trees = {}; Q = np.c_[q, sc.nrm[tri]*.5]
            if s == "beam":   # the power monitor under the trap looks up through its 2 mm window at the roof of the side passage
                n = 20000; fp = np.c_[8.35 + rng.uniform(-1.37, 1.37, n), rng.uniform(-1.37, 1.37, n), np.full(n, -34.09)]; r_, f_ = 1.*np.sqrt(rng.random(n)), rng.random(n)*2*np.pi
                e = np.c_[8.35 + r_*np.cos(f_), r_*np.sin(f_), np.full(n, -32.92)] - fp; L = np.linalg.norm(e, axis=1); e /= L[:, None]; ti, h, ok = sc.hit(fp + e*1e-3, e); o = np.where(ok, sc.own[ti], -1); lum = np.zeros(n)
                for b in np.unique(o[ok]):
                    g = (own == b) & (q[:, 2] < -30.9)
                    if g.sum() < 60: continue
                    z = np.flatnonzero(o == b); dd, ii = cKDTree(Q[g]).query(np.c_[h[z], sc.nrm[ti[z]]*.5], k=30); lum[z] = wh[g][ii].sum(1)/(np.pi*np.maximum(dd[:, -1], .02)**2)*T[b, 0]/np.pi
                mon[c] = float((lum*2.74**2*np.pi*1.*e[:, 2]**2/L**2).mean())
            for dn, (ax, a, ra, rf) in DET.items():
                if dn == "wide violet" and c != "violet": continue
                n = 6000; ax = np.array(ax, float); u, v = frame(ax[None]); u, v = u[0], v[0]; R, F = np.sqrt(rng.random((2, n))), rng.random((2, n))*2*np.pi
                fp = (u*(R[0]*np.cos(F[0]))[:, None] + v*(R[0]*np.sin(F[0]))[:, None])*rf*view + (np.array([0, 0, -.2]) if dn == "wide violet" else 0); lp = ax*(a - .03) + (u*(R[1]*np.cos(F[1]))[:, None] + v*(R[1]*np.sin(F[1]))[:, None])*ra
                if dn == "wide violet": lp = ax*(3.6 + 1.35*R[1][:, None]**2) + (lp - ax*(a - .03)) + np.array([0, 0, -.2])
                e = fp - lp; L = np.linalg.norm(e, axis=1); e /= L[:, None]; cs = -(e*ax).sum(1); geo = np.pi*(rf*view)**2*np.pi*ra**2*cs**2/L**2
                ti, h, ok = sc.hit(lp, e); o = np.where(ok, sc.own[ti], -1); lum = np.zeros(n)
                for b in np.unique(o[ok]):
                    if b not in trees: g = own == b; trees[b] = (cKDTree(Q[g]) if g.sum() > 30 else None, wh[g])
                    tr, wt = trees[b]
                    if tr is None: continue
                    z = np.flatnonzero(ok & (o == b)); dd, ii = tr.query(np.c_[h[z], sc.nrm[ti[z]]*.5], k=30); E = wt[ii].sum(1)/(np.pi*np.maximum(dd[:, -1], .02)**2); lum[z] = E*T[b, 0]/np.pi
                    key = (dn, s, sc.names[b]); why[key] = why.get(key, 0) + float((lum[z]*geo[z]).sum()/n)
                got = float((lum*geo).mean()); out[dn][s] = out[dn].get(s, 0) + got
                face = {"ring": "frontring", "wide violet": "wide_lens", "tilted": "fronttilt"}.get(dn, "front" + dn)
                on = wh[own == sc.names.index(face)].sum() if face in sc.names else 0; out[dn]["own lens"] = out[dn].get("own lens", 0) + on*tis*(rf**2/ (a + 7)**2)
        for dn, (ax, a, ra, rf) in DET.items():
            if dn == "wide violet" and c != "violet": continue
            om = (1 - 1/np.sqrt(1 + (ra/a)**2))/2; out[dn]["air"] = out[dn].get("air", 0) + P*RAYLEIGH[c]*2*rf*om
    print(name, "   power monitor, uW:", {c: round(v*1e6, 3) for c, v in mon.items()}); res = {}
    for dn, q in out.items(): res[dn] = sum(q.values())*1e9; print(f"  {dn:12s} {res[dn]:9.2f} nW  ", "  ".join(f"{s} {x*1e9:.3g}" for s, x in q.items()))
    if show:
        for dn in ("wide violet", "ring", "90"): print("   ", dn, "sees mostly:", ", ".join(f"{b} lit by {s} {x*1e9:.2g} nW" for (q, s, b), x in sorted(why.items(), key=lambda z: -z[1]) if q == dn)[:230])
    return res

if __name__ == "__main__":
    rng = np.random.default_rng(1); R = {}
    todo = {"as drawn": dict(show=True), "bright steel nozzle": dict(bright=True), "blacker parts (2 %)": dict(mats={"black anodised": (.02, .01)}), "worse black (10 %)": dict(mats={"black anodised": (.10, .04), "black paint": (.08, .02)}),
            "beam halo 5 %": dict(halo=.05), "cheap lens polish (10 x scatter)": dict(tis=5e-3), "beams 0.1 mm to one side": dict(yaim=.1), "beams 0.1 mm high": dict(zaim=.1)}
    for n, q in todo.items():
        if CASES and n not in CASES: continue
        R[n] = run(n, rng, **q)
    json.dump(R, open(__import__("os").path.join(__import__("common").OUT, "stray_light.json"), "w"), indent=1)
