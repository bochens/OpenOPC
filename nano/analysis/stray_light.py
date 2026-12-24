#!/usr/bin/env python3
"""Stray light in the OpenOPC Nano: rays through the drawn parts, bouncing until they fade.

Reads the assembly (nano/cad/openopc_nano.step), sends the laser's light through the lens, the slit and the
glass rod, and lets it scatter off every printed wall. Asks two things: how much lands on the
photodiode with no particles present, and how much escapes from the closed module.

Axes as in the drawing: light +x, air -z, photodiode at +y.
The walls' reflectance is assumed: 5% for black resin, 2% for black flocked paper in the trap, 0.3% scattered by the
shiny black plate there. The laser's light is polarized along z, as in most diodes of this kind (the data sheet
does not say); 5% is taken as polarized the other way. The plate stands near the angle at which it hardly mirrors
such light.
Needs numpy, cadquery, trimesh and embreex.
Run: python nano/analysis/stray_light.py [step file]
"""
import math
import re
import sys
from pathlib import Path

import numpy as np
import trimesh

ROOT = Path(__file__).resolve().parents[2]
POWER = 5.0                         # mW out of the diode
FOCAL, THROW = 4.0, 18.0            # mm, as in nano_model.py
SLOW, FAST = 9.0, 28.0              # degrees, full width at half maximum: slow along z, fast along y
LENS = -THROW                       # x of the lens
ROD_X, ROD_R, ROD_N = -5.0, 1.5, 1.513
CHIP = (2.2, 3.2, 0.0, 1.325)       # x, y, z, half side
WALL, FLOCK, BRASS, BOARD = 0.05, 0.02, 0.5, 0.2
PLATE_N, PLATE_DULL = 1.49, 0.003    # shiny black acrylic: mirrors like glass, and scatters 0.3% (assumed, for dust and scratches)
OTHER = 0.05                        # share of the laser's light with the other polarization
REFLECT = {"nozzle": BRASS, "laser": BRASS, "photodiode": 0.1}
ELECTRONIC = re.compile(r"=>|board$|(R|C|U|Q|D|F|J|L|FB|TP)\d+$", re.I)   # the circuit board and its parts
SKIP = ("laser light", "rod", "foam seal", "insert", "screw", "connector", "switch", "fan")
rng = np.random.default_rng(1)


READABLE = {"D2": "Photodiode D2", "SW1": "Lid switch SW1", "SW2": "Lid switch SW2"}      # parts of the board that matter here by name


def parts(path):
    """Name and mesh of every solid in the STEP file."""
    import cadquery as cq
    from OCP.STEPCAFControl import STEPCAFControl_Reader
    from OCP.TCollection import TCollection_ExtendedString
    from OCP.TDataStd import TDataStd_Name
    from OCP.TDF import TDF_Label, TDF_LabelSequence
    from OCP.TDocStd import TDocStd_Document
    from OCP.TopLoc import TopLoc_Location
    from OCP.XCAFDoc import XCAFDoc_DocumentTool
    reader = STEPCAFControl_Reader()
    reader.SetNameMode(True)
    reader.ReadFile(str(path))
    doc = TDocStd_Document(TCollection_ExtendedString("d"))
    reader.Transfer(doc)
    tool = XCAFDoc_DocumentTool.ShapeTool_s(doc.Main())

    def name(label):
        n = TDataStd_Name()
        return n.Get().ToExtString() if label.FindAttribute(TDataStd_Name.GetID_s(), n) else ""

    def walk(label, loc):
        ref = TDF_Label()
        target = label
        if tool.IsReference_s(label):
            tool.GetReferredShape_s(label, ref)
            target, loc = ref, loc.Multiplied(tool.GetLocation_s(label))
        if tool.IsAssembly_s(target):
            seq = TDF_LabelSequence()
            tool.GetComponents_s(target, seq)
            for i in range(1, seq.Length() + 1):
                yield from walk(seq.Value(i), loc)
        else:
            shape = cq.Shape.cast(tool.GetShape_s(target).Moved(loc))
            v, f = shape.tessellate(0.02, 0.2)
            found = name(label) or name(target)
            yield READABLE.get(found, found), trimesh.Trimesh([p.toTuple() for p in v], f, process=False)

    top = TDF_LabelSequence()
    tool.GetFreeShapes(top)
    for i in range(1, top.Length() + 1):
        yield from walk(top.Value(i), TopLoc_Location())


def rod(p, d, w):
    """Rays through the glass rod, with the light that bounces off its faces as extra rays."""
    out = []
    rel = p[:, [0, 1]] - [ROD_X, 0]
    a = (d[:, :2]**2).sum(1)
    b = (rel * d[:, :2]).sum(1)
    disc = b * b - a * ((rel**2).sum(1) - ROD_R**2)
    hit = (disc > 0) & (-b - np.sqrt(np.maximum(disc, 0)) > 1e-6)
    p, d, w = p[hit], d[hit], w[hit]
    t = ((-b - np.sqrt(np.maximum(disc, 0))) / a)[hit]
    p = p + t[:, None] * d

    def split(p, d, eta):
        n = np.c_[(p[:, 0] - ROD_X) / ROD_R, p[:, 1] / ROD_R, np.zeros(len(p))]
        n *= -np.sign((n * d).sum(1))[:, None]
        c = -(n * d).sum(1)
        s2 = eta**2 * (1 - c * c)
        ct = np.sqrt(np.maximum(1 - s2, 0))
        rs = ((eta * c - ct) / (eta * c + ct))**2
        rp = ((c - eta * ct) / (c + eta * ct))**2
        r = np.where(s2 > 1, 1.0, (rs + rp) / 2)
        return eta * d + (eta * c - ct)[:, None] * n, d + 2 * c[:, None] * n, r

    through, back, r = split(p, d, 1 / ROD_N)
    out.append((p, back, w * r))
    d, w = through, w * (1 - r)
    for _ in range(4):              # inside the glass
        rel = p[:, :2] - [ROD_X, 0]
        t = -2 * (rel * d[:, :2]).sum(1) / (d[:, :2]**2).sum(1)
        p = p + t[:, None] * d
        w = w * (abs(p[:, 2]) < 2.15)                  # the rod's ends sit in black glue
        through, back, r = split(p, d, ROD_N)
        out.append((p, through, w * (1 - r)))
        d, w = back, w * r
    return tuple(np.concatenate(x) for x in zip(*out))


def source(n):
    """Rays that leave the lens, aimed at the focus, in mW."""
    s = 1 / (1 / FOCAL - 1 / THROW)
    size = lambda angle: s * math.tan(math.radians(0.8493 * angle)) / 2      # sigma of the brightness at the lens
    y, z = rng.normal(0, size(FAST), n), rng.normal(0, size(SLOW), n)
    ok = np.hypot(y, z) < 2.6
    y, z = y[ok], z[ok]
    p = np.c_[np.full(len(y), LENS + 1.0), y * (1 - 1 / THROW), z * (1 - 1 / THROW)]
    d = np.c_[np.full(len(y), THROW), -y, -z]
    d /= np.linalg.norm(d, axis=1)[:, None]
    return p, d, np.full(len(y), POWER * 0.92 / n)


def run(path, n=300_000, wall=WALL, flock=FLOCK, dull=PLATE_DULL, bounces=12, dy=0.0, other=OTHER):
    names, meshes = zip(*[(k, m) for k, m in parts(path) if not any(s in k.lower() for s in SKIP)])
    mesh = trimesh.util.concatenate(meshes)
    owner = np.repeat(np.arange(len(names)), [len(m.faces) for m in meshes])
    reflect = np.array([BOARD if ELECTRONIC.match(q) else next((v for k, v in REFLECT.items() if k in q.lower()), wall) for q in names])
    plate = np.array(["trap plate" in q.lower() for q in names])
    normal = mesh.face_normals
    ray = mesh.ray
    lo, hi = mesh.bounds
    p, d, w = source(n)
    p[:, 1] += dy
    straight = np.ones(len(p), bool)                            # not scattered by a wall yet, so still polarized
    chip = {"direct": 0.0, "bounced": 0.0}
    order = np.zeros(bounces + 1)
    where = {}
    escaped, exits = 0.0, []
    started = w.sum()
    for k in range(bounces + 1):
        # the rod is glass, not in the mesh: rays that reach it before a wall go through it
        loc = np.full((len(p), 3), np.nan)
        tri = np.full(len(p), -1)
        for step in range(3):
            todo = np.flatnonzero(tri == -1)
            if not len(todo):
                break
            h, ir, it = ray.intersects_location(p[todo], d[todo], multiple_hits=False)
            loc[todo[ir]], tri[todo[ir]] = h, it
            far = np.full(len(p), np.inf)
            far[todo[ir]] = np.linalg.norm(h - p[todo[ir]], axis=1)
            rel = p[todo][:, :2] - [ROD_X, 0]
            a = (d[todo][:, :2]**2).sum(1)
            b = (rel * d[todo][:, :2]).sum(1)
            disc = b * b - a * ((rel**2).sum(1) - ROD_R**2)
            t = (-b - np.sqrt(np.maximum(disc, 0))) / np.maximum(a, 1e-12)
            z = p[todo][:, 2] + t * d[todo][:, 2]
            glass = (disc > 0) & (t > 1e-5) & (t < far[todo]) & (abs(z) < 2.15) if step == 0 else np.zeros(len(todo), bool)
            if glass.any():
                g = todo[glass]
                np2, nd, nw = rod(p[g], d[g], w[g])
                keep = nw > w[g].max() * 1e-6
                from_ = np.tile(g, len(nw) // len(g))[keep]
                nd = nd[keep] / np.linalg.norm(nd[keep], axis=1)[:, None]
                rest = np.ones(len(p), bool)
                rest[g] = False
                p = np.r_[p[rest], np2[keep] + 1e-4 * nd]
                d, w = np.r_[d[rest], nd], np.r_[w[rest], nw[keep]]
                straight = np.r_[straight[rest], straight[from_]]
                loc = np.r_[loc[rest], np.full((keep.sum(), 3), np.nan)]
                tri = np.r_[tri[rest], np.full(keep.sum(), -1)]
            else:
                tri[tri == -1] = -2
        out = tri < 0
        escaped += w[out].sum()
        exits.append(np.c_[p[out], d[out], w[out]])
        p, d, w, loc, tri, straight = p[~out], d[~out], w[~out], loc[~out], tri[~out], straight[~out]
        on = (abs(loc[:, 0] - CHIP[0]) < CHIP[3]) & (abs(loc[:, 2] - CHIP[2]) < CHIP[3]) & (loc[:, 1] > 2.55) & (loc[:, 1] < 2.65)
        chip["direct" if k == 0 else "bounced"] += w[on].sum()
        order[k] = w[on].sum()
        n_ = normal[tri]
        n_ = n_ * -np.sign((n_ * d).sum(1))[:, None]
        own = owner[tri]
        r = reflect[own].copy()
        r[(loc[:, 0] > 5.1) & (loc[:, 0] < 9.6) & (abs(loc[:, 2]) < 3.2)] = flock
        # the shiny plate: Fresnel mirror plus a little scatter, one of the two picked at random
        shiny = plate[own]
        c = -(n_ * d).sum(1)
        ct = np.sqrt(1 - (1 - c * c) / PLATE_N**2)
        rs, rp = ((c - PLATE_N * ct) / (c + PLATE_N * ct))**2, ((ct - PLATE_N * c) / (ct + PLATE_N * c))**2
        side = np.cross(n_, d)
        field = np.array([0, 0, 1.0]) - d[:, 2:] * d            # the laser's electric field: along z, across the ray
        s_share = (side * field).sum(1)**2 / np.maximum((side**2).sum(1) * (field**2).sum(1), 1e-12)
        s_share = np.where(straight, s_share * (1 - other) + (1 - s_share) * other, 0.5)
        mirror = s_share * rs + (1 - s_share) * rp
        flat = shiny & (rng.random(len(p)) < 0.5)
        r[shiny] = np.where(flat[shiny], 2 * mirror[shiny], 2 * dull)
        bounce = d + 2 * c[:, None] * n_
        w = w * r
        straight &= flat
        p = loc + 1e-4 * n_
        # everything else scatters evenly (Lambert)
        u, v = rng.random(len(p)), 2 * math.pi * rng.random(len(p))
        t1 = np.cross(n_, np.where(abs(n_[:, :1]) < 0.9, [[1.0, 0, 0]], [[0, 1.0, 0]]))
        t1 /= np.linalg.norm(t1, axis=1)[:, None]
        t2 = np.cross(n_, t1)
        new = np.sqrt(u)[:, None] * (np.cos(v)[:, None] * t1 + np.sin(v)[:, None] * t2) + np.sqrt(1 - u)[:, None] * n_
        d = np.where(flat[:, None], bounce, new)
        # drop faint rays at random, keep the total right
        cut = started / n * 1e-3
        live = (w > cut) | (rng.random(len(w)) < w / cut)
        w = np.maximum(w, cut)
        p, d, w, straight = p[live], d[live], w[live], straight[live]
        if not len(p):
            break
    return chip, order, escaped, np.concatenate(exits)


def main():
    path = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "nano" / "cad" / "openopc_nano.step"
    cases = (("as drawn, 5% walls, flocked trap", {}), ("10% walls", dict(wall=0.10)), ("trap without flocked paper", dict(flock=WALL)), ("dusty trap plate, scatters 1%", dict(dull=0.01)),
             ("light not polarized", dict(other=0.5)), ("laser 0.2 mm too high", dict(dy=0.2)), ("laser 0.2 mm too low", dict(dy=-0.2)))
    if len(sys.argv) > 2:                                       # one case, to run several at once
        cases = cases[int(sys.argv[2]):][:1]
    else:
        print("Stray light on the photodiode with no particles, and light that leaves the closed module, uW")
        print("%-36s %9s %9s %9s   by place" % ("case", "straight", "bounced", "escapes"))
    for label, kw in cases:
        chip, order, escaped, e = run(path, **kw)
        z, x = e[:, 2] + 0 * e[:, 0], e[:, 0]
        place = np.where(x > 10, "plug", np.where(z > 21, np.where(x > -10, "air inlet side", "air outlets"), "elsewhere"))
        by = ", ".join("%s %.4f" % (k, 1e3 * e[place == k, 6].sum()) for k in np.unique(place))
        print("%-36s %9.3f %9.3f %9.4f   %s" % (label, 1e3 * chip["direct"], 1e3 * chip["bounced"], 1e3 * escaped, by))


if __name__ == "__main__":
    main()
