"""Follow the light through the drawn parts: from the lasers to the crossing and the trap, and from the crossing to the sensors.

Opaque parts are the drawn shapes (STL files). Lens surfaces are exact curves with the real index of their glass
for each colour: N-BK7 for the two lenses of the lasers, N-SF11 for the lenses of the five plain sensors.
Then everything is repeated with parts out of place.

    python ray_trace.py folder_with_stl
"""
import json, os, sys
import numpy as np, trimesh
from small_lenses import index
from common import OUT, write

DIR = sys.argv[1] if len(sys.argv) > 1 else "parts_stl"
SOLID = [n for n in "block laser_arm nozzle needle outlet trap_mirror trap_tube monitor_frame monitor monitor_white lens_spacer wide_tube wide_ring1 wide_ring2 wide_ring3 plug_green plug_violet".split()] + \
        [p + d for d in ("ring", "45", "90", "135", "tilt") for p in ("gap", "tube", "press")]
MIRRORS = ("mirror_violet1", "mirror_violet2", "mirror_green1", "mirror_green2")
NM = dict(green=520, red=658, violet=405); HEIGHT = dict(green=.2, red=0., violet=-.2); START = dict(green=16., red=0., violet=-16.)
LENS_R, CT, CLEAR = 9.42, 2.50, 4.05                       # mm, Edmund 49-895: 9 mm, f 12 mm, N-SF11. Curve, thickness, clear radius
CYL = 25.93                                              # mm, curved side of the cylinder lenses
rng = np.random.default_rng(1)


def sf11(nm): l = (nm*1e-3)**2; return np.sqrt(1 + 1.73759695*l/(l - .013188707) + .313747346*l/(l - .0623068142) + 1.89878101*l/(l - 155.23629))


class Scene:
    def __init__(s, names):
        s.names, ms = names, [trimesh.load(f"{DIR}/{n}.stl") for n in names]; s.own = np.concatenate([[i]*len(m.faces) for i, m in enumerate(ms)])
        s.mesh = trimesh.util.concatenate(ms); s.nrm = np.array(s.mesh.face_normals); s.ray = trimesh.ray.ray_pyembree.RayMeshIntersector(s.mesh)
    def first(s, p, d):
        """name index (-1 for nothing), distance, normal"""
        t = s.ray.intersects_first(p, d); ok = t >= 0; far = np.full(len(p), np.inf); who = np.full(len(p), -1); n = np.zeros_like(p)
        a = s.mesh.triangles[t[ok], 0]; n[ok] = s.nrm[t[ok]]; far[ok] = ((a - p[ok])*n[ok]).sum(1)/(d[ok]*n[ok]).sum(1); who[ok] = s.own[t[ok]]
        return who, far, n


def bend(d, n, n1, n2):
    n = -n*np.sign((n*d).sum(1))[:, None]; mu = n1/n2; c = -(n*d).sum(1); k = 1 - mu*mu*(1 - c*c)
    return mu*d + (mu*c - np.sqrt(np.maximum(k, 0)))[:, None]*n, k > 0


def cylinder_lens(p, d, x, axis, nm, shift=0.):
    """Curved side first at x (vertex), flat side 1.89 mm later. axis: 1 focuses sideways, 2 focuses up and down."""
    g = index(nm); c = np.zeros(3); c[0] = x + CYL; c[axis] = shift; q = (p - c); keep = [0, axis]; np.seterr(divide="ignore", invalid="ignore")
    a = (d[:, keep]**2).sum(1); b = (q[:, keep]*d[:, keep]).sum(1); k = b*b - a*((q[:, keep]**2).sum(1) - CYL**2); ok = k > 0
    p = p + d*((-b - np.sqrt(np.maximum(k, 0)))/a)[:, None]; n = np.zeros_like(p); n[:, keep] = (p - c)[:, keep]/CYL; ok &= np.hypot(p[:, 1], p[:, 2]) < 5.6   # clear radius
    d, _ = bend(d, n, 1., g); p = p + d*((x + 1.89 - p[:, 0])/d[:, 0])[:, None]; d, _ = bend(d, np.tile([1., 0, 0], (len(p), 1)), g, 1.); return p, d, ok


def beams(scene, n=60000, wide=2.32/2, tall=1.08/2, moved=0., turned=0., lens=0., aim=None):
    """Three beams from the laser holders. moved: holder sideways and up, mm. turned: extra angle, rad. lens: shift of both lenses, mm.
    aim: {colour: (sideways, up, 1/distance)}, the angles of the holder in rad and the bending of the beam set by the focus ring."""
    out = {}
    for c, y0 in START.items():
        a, b = rng.normal(0, .5, (2, n)); lost = {}; w = np.ones(n, bool)
        # the holder is tilted so that the beam crosses at the wanted height; focus of the pair is found below
        ay, az, cur = aim[c] if aim else (0., HEIGHT[c]/50., 0.)
        p = np.c_[np.full(n, -90.), y0 + moved + a*wide, moved + b*tall]; d = np.c_[np.ones(n), ay + turned + cur*a*wide, az + turned + cur*b*tall]; d /= np.linalg.norm(d, axis=1)[:, None]
        for _ in range(3):                               # up to two mirrors, then the first lens
            to_lens = np.where(d[:, 0] > .5, (-56.9 - p[:, 0])/np.where(d[:, 0] > .5, d[:, 0], 1), np.inf); who, far, nn = scene.first(p, d); go = far < to_lens
            stop = go & ~np.isin(who, [scene.names.index(m) for m in MIRRORS]) & w
            for i in np.unique(who[stop]): lost[scene.names[i]] = lost.get(scene.names[i], 0) + float(((who == i) & stop).mean())
            w &= ~stop; m = go & w; p[m] = p[m] + d[m]*far[m][:, None]; d[m] = d[m] - 2*(d[m]*nn[m]).sum(1)[:, None]*nn[m]; p[m] += d[m]*1e-4
        p = p + d*((-56.79 - p[:, 0])/d[:, 0])[:, None]
        for x, ax in ((-56.79, 1), (-51.79, 2)):
            p, d, ok = cylinder_lens(p, d, x, ax, NM[c], lens); lost["edge of a lens"] = lost.get("edge of a lens", 0) + float((w & ~ok).mean()); w &= ok
        who, far, _ = scene.first(p + d*1e-3, d); cross = -p[:, 0]/d[:, 0]; early = w & (far < cross - 1e-2)
        for i in np.unique(who[early]): lost[scene.names[i]] = lost.get(scene.names[i], 0) + float(((who == i) & early).mean())
        w &= ~early; q = p + d*cross[:, None]; q0, d0 = q.copy(), d.copy(); who, far, _ = scene.first(q, d); trap = w & np.isin(who, [scene.names.index("trap_mirror"), scene.names.index("trap_tube")])
        miss = w & ~trap
        # each laser is focused on its own: the best plane up and down, and what is left of the blur there
        z = [np.std((q0 + d0*s)[w, 2]) for s in np.arange(-6, 6, .1)]; best = float(np.arange(-6, 6, .1)[int(np.argmin(z))])
        y_, z_ = q[w, 1], q[w, 2]; roll = np.polyfit(y_, z_, 2); flat_z = z_ - np.polyval(roll, y_); mid = np.abs(y_ - y_.mean()) < .02
        out[c] = dict(at_crossing=float(w.mean()), y=float(q[w, 1].mean()), z=float(q[w, 2].mean()), slope_z=float(d0[w, 2].mean()), width=float(4*q[w, 1].std()), focus_off=best, blur_um=float(4e3*min(z)),
                      thick_um=float(4e3*z_.std()), thick_middle_um=float(4e3*z_[mid].std()), lean_deg=float(np.degrees(np.arctan(np.polyfit(y_[np.abs(y_ - y_.mean()) < .06], z_[np.abs(y_ - y_.mean()) < .06], 1)[0]))), diffraction_um=float(4*NM[c]*1e-6*50/np.pi/(2*tall)*1e3), in_trap=float(trap.sum()/w.sum()), missed_trap=float(miss.sum()/w.sum()), lost={k: round(v, 5) for k, v in lost.items() if v > 1e-5})
    return out


def set_up(scene, **kw):
    """Aim and focus each laser as the builder would: crossing on the needle, right height, thinnest sheet."""
    aim = {c: (0., HEIGHT[c]/50., 0.) for c in START}
    for _ in range(4):
        base = beams(scene, 20000, aim=aim, **kw); new = {}
        for c, (ay, az, cur) in aim.items():
            s = {}
            for i, h in enumerate((1e-3, 1e-3)): q = list(aim[c]); q[i] += h; s[i] = (beams(scene, 20000, aim={**aim, c: tuple(q)}, **kw)[c]["yz"[i]] - base[c]["yz"[i]])/h
            tries = [(cur + e, beams(scene, 8000, aim={**aim, c: (ay, az, cur + e)}, **kw)[c]["thick_middle_um"]) for e in np.linspace(-2e-3, 2e-3, 21)]
            f = np.polyfit(*zip(*sorted(tries, key=lambda x: x[1])[:7]), 2); best = -f[1]/2/f[0] if f[0] > 0 else min(tries, key=lambda x: x[1])[0]
            new[c] = (ay - base[c]["y"]/s[0], az - (base[c]["z"] - HEIGHT[c])/s[1], float(best))
        aim = new
    return aim


def frame(z):
    z = np.array(z, float); z /= np.linalg.norm(z); u = np.cross(z, [0, 0, 1.] if abs(z[2]) < .9 else [1., 0, 0]); u /= np.linalg.norm(u); return np.c_[u, np.cross(z, u), z]


k = np.sqrt(.5); t = np.radians(35)
# axis, flat side of the first lens, curved side of the second, sensor board, inner and outer angle of the cone in degrees
SENSORS = {"ring": ((1, 0, 0), 10.2, 14.15, 28.32, 12., 21.6), "45": ((k, -k, 0), 12.5, 19.05, 31.52, 0., 18.), "90": ((0, -1, 0), 12.5, 19.05, 31.52, 0., 18.), "135": ((-k, -k, 0), 12.5, 19.05, 31.52, 0., 18.),
           "tilt": ((0, -np.sin(t), -np.cos(t)), 12.5, 19.05, 31.52, 0., 18.)}
DEPTH = 3.6 - 2.8                                        # mm, the chip behind the top of the can: the maker draws it 2.8 mm above the seat of a 3.6 mm can
CHIP = 1.2/2                                             # mm, radius of the S5971's sensitive area


def collect(scene, name, nm=520, n=60000, depth=DEPTH, off=(0., 0.), lens=(0., 0.), src=(0., 0., 0.)):
    """Share of the light inside the cone that lands on the chip. depth: chip behind the window. off: board moved. lens: lens pair moved."""
    ax, a, b, at, lo, hi = SENSORS[name]; F = frame(ax); u = rng.uniform(np.cos(np.radians(hi)), np.cos(np.radians(lo)), n); f = rng.uniform(0, 2*np.pi, n); s = np.sqrt(1 - u*u)
    d = np.c_[s*np.cos(f), s*np.sin(f), u]; p = np.c_[rng.uniform(-.01, .01, n), rng.uniform(-.125, .125, n), rng.uniform(-.017, .017, n)] + src; p = p@F
    ok = np.ones(n, bool); g = sf11(nm); lost = {}
    def reach(p, d, z, ok):                              # free flight to height z, unless a drawn part is in the way
        w = d@F.T; who, far, _ = scene.first(p@F.T + w*1e-3, w); stop = far < (z - p[:, 2])/d[:, 2] - 2e-2
        for i in np.unique(who[stop & ok]): lost[scene.names[i]] = lost.get(scene.names[i], 0) + float(((who == i) & stop & ok).mean())
        return ok & ~stop
    def flat(p, d, z, n1, n2): p = p + d*((z - p[:, 2])/d[:, 2])[:, None]; d, o = bend(d, np.tile([0, 0, 1.], (len(p), 1)), n1, n2); return p, d, o & (np.hypot(p[:, 0] - lens[0], p[:, 1] - lens[1]) < CLEAR)
    def ball(p, d, z, rad, n1, n2):
        c = np.array([lens[0], lens[1], z + rad]); q = p - c; h = (q*d).sum(1); disc = h*h - (q*q).sum(1) + rad*rad; s = np.sqrt(np.maximum(disc, 0)); p = p + d*(-h - s if rad > 0 else -h + s)[:, None]
        d, o = bend(d, (p - c)/abs(rad), n1, n2); return p, d, o & (disc > 0) & (np.hypot(p[:, 0] - lens[0], p[:, 1] - lens[1]) < CLEAR)
    ok = reach(p, d, a, ok); p, d, o = flat(p, d, a, 1., g); e1 = ok & ~o; ok &= o; p, d, o = ball(p, d, a + CT, -LENS_R, g, 1.); e1 |= ok & ~o; ok &= o
    ok = reach(p, d, b, ok); p, d, o = ball(p, d, b, LENS_R, 1., g); e1 |= ok & ~o; ok &= o; p, d, o = flat(p, d, b + CT, g, 1.); ok &= o; lost["edge of a lens"] = float(e1.mean())
    z = at - 3.6; ok = reach(p, d, z, ok); q = p + d*((z + depth - p[:, 2])/d[:, 2])[:, None]; r = np.hypot(q[:, 0] - off[0], q[:, 1] - off[1]); hit = ok & (r < CHIP); lost["beside the chip"] = float((ok & ~hit).mean())
    return float(hit.mean()), {k_: round(v, 4) for k_, v in lost.items() if v > 5e-4}, q[ok][:, :2]


if __name__ == "__main__":
    lasers = Scene(["laser_arm", "block", "lens_spacer", "plug_green", "plug_violet", "nozzle", "needle", "outlet", "trap_mirror", "trap_tube", "monitor_frame", "monitor"] + list(MIRRORS)); R = {}
    aim = set_up(lasers); print("aimed and focused:", {c: f"{1e3*a:.1f} mrad sideways, {1e3*b:.1f} up, ring turned for a beam that bends by 1/{1/k_/1e3 if abs(k_) > 1e-7 else 0:.1f} m" for c, (a, b, k_) in aim.items()})
    for name, kw in (("as drawn", {}), ("beams 15% wider", dict(wide=1.334, tall=.621)), ("holders moved 0.1 mm", dict(moved=.1)), ("lenses 0.1 mm off", dict(lens=.1)), ("holders turned 1 mrad", dict(turned=.001))):
        R[name] = b = beams(lasers, aim=aim, **kw); print("==", name)
        for c, v in b.items(): print(f"  {c:7s} reaches the crossing {100*v['at_crossing']:.2f} %, at y {1e3*v['y']:.0f} um, z {1e3*v['z']:.0f} um, {1e3*v['width']:.0f} um wide; lens errors make it {v['thick_middle_um']:.1f} um thick in the middle and {v['thick_um']:.1f} um over the width, beside {v['diffraction_um']:.0f} um from diffraction; leans {v['lean_deg']:.2f} deg; into the trap {100*v['in_trap']:.3f} %; lost {v['lost']}")
    see = Scene(SOLID); rows = []
    for name in SENSORS:
        base = {nm: collect(see, name, nm) for nm in NM.values()}; cases = {f"chip {x} mm behind the window": min(collect(see, name, nm, depth=x)[0] for nm in NM.values()) for x in (.5, .6, 1., 1.1)}
        for x in (.1, .2): cases[f"board {x} mm off"] = min(collect(see, name, nm, off=o)[0] for nm in NM.values() for o in ((x, 0), (0, x)))
        cases["lenses 0.1 mm off"] = min(collect(see, name, nm, lens=o)[0] for nm in NM.values() for o in ((.1, 0), (0, .1))); cases["crossing 0.05 mm off"] = min(collect(see, name, nm, src=o)[0] for nm in NM.values() for o in ((.05, 0, 0), (0, .05, 0), (0, 0, .05)))
        shift = {c: collect(see, name, NM[c], src=(0, 0, HEIGHT[c]))[0] for c in NM}; print(f"== sensor {name}: share of its light on the chip", {c: round(100*v, 1) for c, v in shift.items()}, "lost at 520 nm", base[520][1]); print("  worst colour, %:", {a: round(100*b, 1) for a, b in cases.items()})
        rows += [[name, "as drawn, " + c, round(100*v, 1)] for c, v in shift.items()] + [[name, a, round(100*b, 1)] for a, b in cases.items()]
    write("ray_trace", ["sensor", "case", "share_of_light_on_chip_pct"], rows); json.dump(R, open(os.path.join(OUT, "ray_trace_beams.json"), "w"), indent=1)
