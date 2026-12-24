"""Mechanical tests on the drawn parts of one instrument.

    python mechanical.py PLAN [collide] [apart] [tools] [fits] [print] [strong] [--step FILE] [--file]

PLAN is a file in plans/, such as light. Without names, all tests run. --file also writes
each result, with pictures and moving parts, to the test evidence folder.

  collide  every pair of parts, at rest
  apart    each part taken out in the reverse of the assembly steps, 0.5 mm at a time
  tools    a straight 3 mm key with a 12 mm handle reaches every screw head at the moment it is needed
  fits     sideways room of every sliding fit, against the worst printing error
  print    closed solids, thin walls, overhangs
  strong   the loads listed in the plan: pressed by hand, dropped
"""
import argparse
import importlib
import json
import os
import pathlib
import re
import shutil
import tempfile
from multiprocessing import Pool

import manifold3d as m3
import numpy as np
from scipy.spatial import cKDTree

import evidence
import overlaps
import printable
import strength
from picture import BLUE, GREY, RED, arrays, draw, save_stl
from solid import manifolds

ROOT = pathlib.Path(__file__).resolve().parent.parent
KEY = {"Set": 0.9, "Nylon set": 1.2}        # mm, radius of the tool: 1.5 mm hex key over its corners, 2.4 mm flat blade. Others get 3 mm
SPOT = 10                      # mm2 of thin wall within 8 mm that is still taken for a sharp edge
GRID, SMALL = 0.5, 0.15        # mm between steps; mm3 below which surfaces only touch
ERROR = {"FDM": 0.2, "SLA": 0.1, "TPU": 0.3, "ALU": 0.05, None: 0.0}      # mm, on a width or a hole, either way


def not_done(test, title, what):
    """A test with nothing to test is not a pass."""
    print(f"  NOT DONE: {what}")
    return test, dict(title=title, status="not-done", summary=f"Not tested: {what}.", numbers=[]), []


def verdict(fails):
    return "failed" if fails else "passed"


def shared(a, b):
    x, y = a.bounding_box(), b.bounding_box()
    return 0.0 if any(x[i] > y[i + 3] or y[i] > x[i + 3] for i in range(3)) else (a ^ b).volume()


def middle(m):
    b = m.bounding_box()
    return np.array([(b[i] + b[i + 3]) / 2 for i in range(3)])


def leaning(way):
    """Directions 10 and 20 degrees off, which a ball-end key can still turn."""
    u = np.cross(way, [1, 0, 0] if abs(way[0]) < 0.9 else [0, 1, 0])
    u /= np.linalg.norm(u)
    for deg in (10, 20):
        for f in np.radians(np.arange(0, 360, 30)):
            yield deg, way * np.cos(np.radians(deg)) + (u * np.cos(f) + np.cross(way, u) * np.sin(f)) * np.sin(np.radians(deg))


def driver(head, way, key=1.5):
    b, c = head.bounding_box(), middle(head)
    half = sum(abs(way[i]) * (b[i + 3] - b[i]) / 2 for i in range(3)) * (1 if max(abs(way)) > 0.99 else 0.6)
    shape = m3.Manifold.cylinder(60, key, key, 24) + m3.Manifold.cylinder(60, 6, 6, 24).translate([0, 0, 60])
    x = np.cross([0, 1, 0] if abs(way[1]) < 0.9 else [1, 0, 0], way)
    x /= np.linalg.norm(x)
    return shape.transform(np.column_stack([x, np.cross(way, x), way, c + way * half * 0.98]))


def missing_rows(names):
    return [evidence.number(n, "not in the drawing", "", "drawn", False) for n in names]


def missing_text(names):
    return " Missing from the drawing: " + ", ".join(names) + "." if names else ""


def slug(t):
    return re.sub(r"[^a-z0-9]+", "-", t.lower()).strip("-")


def matrix(shift):
    m = np.eye(4)
    m[:3, 3] = shift
    return m.ravel().round(4).tolist()


def near(m, where, half):
    """The part of m inside a cube, so that a close-up is not hidden behind other parts."""
    return m ^ m3.Manifold.cube([2 * half] * 3, True).translate([float(c) for c in where])


def section(fixed, moving, path, title, label, span=45):
    """Cut both parts open through the middle of the space they share, and look straight at the cut."""
    hit = fixed ^ moving
    c, b = middle(hit), hit.bounding_box()
    axis = int(np.argmin([b[i + 3] - b[i] for i in range(3)][:2]))       # look along x or y, whichever shows more of it
    look = np.array([[-1, 0.35, -0.3], [0.35, 1, -0.3]][axis])
    keep = np.zeros(3)
    keep[axis] = np.sign(look[axis])
    cut = lambda m: near(m, c, span).trim_by_plane(keep.tolist(), float(keep @ c))
    draw([(cut(fixed - hit), GREY), (cut(moving - hit), BLUE), (cut(hit), RED)], path, look=look, at=c, span=span, marks=[(c, label)], title=title)


def spots(parts, places, out):
    """STL of every part involved and a poses.json that marks each place: (label, gap, parts, xyz)."""
    files = []
    for n in sorted({n for _, _, names, _ in places for n in names}):
        files.append(out / f"{slug(n)}.stl")
        save_stl(parts[n], files[-1])
    files.append(out / "poses.json")
    files[-1].write_text(json.dumps([{"label": label, "gap_mm": gap, "closest": " / ".join(names), "at": [round(float(c), 1) for c in at], "move": {}}
                                     for label, gap, names, at in places], indent=1))
    return files


def collide(plan, parts, bad, out):
    threads = getattr(plan, "THREADS", ("screw",))
    hit, _ = overlaps.check(parts, 0)
    real, thread, pressed = [], [], []
    meant = getattr(plan, "MEANT", ())                 # pairs that press on each other on purpose, named in the plan
    give = {n for n in parts if any(w in n for w in getattr(plan, "GIVE", ()))} | set(getattr(plan, "SOFT", ()))
    for v, a, b, box in hit:
        c = [(box[i] + box[i + 3]) / 2 for i in range(3)]
        ends = [n for n in (a, b) if any(w in n.lower() for w in threads)]
        # a thread in a tapped or insert hole overlaps by a thin ring, far less than the screw's own volume
        if (a, b) in meant or (b, a) in meant:
            continue
        ring = ends and v < 0.62 * inside_volume(parts, ends[0], b if ends[0] == a else a)
        (thread if ring else pressed if v < 1 and give & {a, b} else real).append((v, a, b, c))
    for v, a, b, c in real:
        print(f"  CLASH {v:8.2f} mm3  {a} / {b} at {np.round(c, 1)}")
    print(f"  {len(real)} clashes, {len(thread)} screw threads in their holes, {len(pressed)} soft parts pressed by under 1 mm3, {len(bad)} parts not closed")
    files = []
    for i, (v, a, b, c) in enumerate(real[:4]):
        f = out / f"clash-{i + 1}.png"
        section(parts[a], parts[b], f, f"{a} / {b}, cut open", f"{v:.1f} mm3 shared")
        files.append(f)
    extra = spots(parts, [(f"{a} cuts into {b}", 0, [a, b], c) for _, a, b, c in real], out) if real else []
    return "collision-static", dict(
        title="Every pair of parts, as drawn", status="failed" if real or bad else "passed",
        summary=f"{len(real)} pairs of parts cut into each other." if real else f"None of the {len(parts)} parts cut into each other. Screw threads in their holes and rubber or cables pressed by under 1 mm3 are left out." + (" So are pairs meant to press on each other: " + ", ".join(f"{a} on {b}" for a, b in meant) + "." if meant else ""),
        what_was_done=f"All {len(parts)} parts were turned into closed solids from the drawing, and every pair was intersected. Shared volume over 0.05 mm3 counts.",
        numbers=[evidence.number("Pairs that clash", len(real), "", "0", not real), evidence.number("Parts that are not closed solids", len(bad), "", "0", not bad)]
        + [evidence.number(f"{a} / {b}", round(v, 2), "mm3", "0", False) for v, a, b, _ in real],
        media=[dict(file=f.name, caption=f"{r[1]} and {r[2]}: red is the shared space", from_cad=True) for f, r in zip(files, real)]), files + extra


def inside_volume(parts, s, host):
    """Volume of the screw's own shank within the box of the overlap: what a missing hole would give."""
    o = (parts[s] ^ parts[host]).bounding_box()
    size = [max(o[i + 3] - o[i], 1e-3) for i in range(3)]
    return (parts[s] ^ m3.Manifold.cube(size).translate(list(o[:3]))).volume()


def apart(plan, parts, bad, out):
    if not getattr(plan, "STEPS", None):
        why = "the plan has no assembly steps"
        return not_done("assembly-order", "Taken apart one part at a time", why), not_done("tool-access", "A straight key reaches every screw", why)
    soft = [n for n in getattr(plan, "SOFT", ()) if n in parts]
    here = {n: p for n, p in parts.items() if n not in soft}
    rows, files, media, poses, tools, leant = [], [], [], [], [], []
    aside, on_base, swapped = {}, getattr(plan, "ON_BASE", ()), False
    for what, names, path, way, may_cut in plan.STEPS:
        if (what in on_base) != swapped:               # these steps happen in the empty base, not on the part kept after KEEP_AFTER
            here, aside, swapped = aside, here, not swapped
        lost = [n for n in names if n not in here]
        if lost:                                       # a part that the plan names must be there
            rows.append((what, None, "not in the drawing: " + ", ".join(lost)))
        names = [n for n in names if n in here]
        if not names:
            continue
        rest = {n: p for n, p in here.items() if n not in names}
        if way is not None:
            way = np.asarray(way, float)
            for n in names:
                tool = driver(here[n], way, KEY.get(n.split(" screw")[0], 1.5))
                block = [(shared(tool, p), r) for r, p in rest.items()]
                v, r = max(block, default=(0, ""))
                if v > SMALL:                          # a ball-end key may lean
                    for deg, w in leaning(way):
                        t = driver(here[n], w, KEY.get(n.split(" screw")[0], 1.5))
                        if all(shared(t, p) <= SMALL for p in rest.values()):
                            v, tool = 0, t
                            leant.append((n, deg))
                            break
                tools.append((n, what, v if v > SMALL else 0, r, tool))
        at_rest = {(n, r): shared(here[n], p) for n in names for r, p in rest.items()}
        worst, first, at = {}, None, np.zeros(3)
        boxes = {n: np.array(here[n].bounding_box()) for n in here}
        way_points = [at.copy()]
        for d, length in path:
            for k in range(1, int(round(length / GRID)) + 1):
                if first is not None and k % 4:     # already blocked: coarser steps are enough to see how badly
                    continue
                pos = at + np.asarray(d) * k * GRID
                for n in names:
                    lo, hi = boxes[n][:3] + pos, boxes[n][3:] + pos
                    m = None
                    for r, p in rest.items():
                        if r in may_cut or (lo > boxes[r][3:]).any() or (hi < boxes[r][:3]).any():
                            continue
                        m = here[n].translate(pos.tolist()) if m is None else m
                        v = shared(m, p) - at_rest[n, r]
                        if v > SMALL:
                            if first is None:
                                first = (pos.copy(), n, r)
                            if v > worst.get((n, r), (0,))[0]:
                                worst[n, r] = (v, pos.copy())
            at = at + np.asarray(d) * length
            way_points.append(at.copy())
        rows.append((what, worst, first))
        stl = out / f"{slug(what)}.stl"
        save_stl([here[n] for n in names], stl)
        files.append(stl)
        for p in way_points + ([first[0]] if first else []):
            entry = {"label": f"{what}, moved {np.round(p, 1).tolist()} mm", "move": {stl.name: matrix(p)}}
            if first and p is first[0]:
                hit = here[first[1]].translate(p.tolist()) ^ rest[first[2]]
                entry.update(gap_mm=0, closest=f"{first[1]} / {first[2]}", at=np.round(middle(hit), 1).tolist(), label=f"{what}, stopped after {np.linalg.norm(p):.1f} mm")
            poses.append(entry)
        if first:
            (n, r), (v, pos) = max(worst.items(), key=lambda kv: kv[1][0])
            m = here[n].translate(pos.tolist())
            f = out / f"stopped-{slug(what)}.png"
            section(rest[r], m, f, f"{what}, cut open", f"{r} is in the way")
            files.append(f)
            media.append(dict(file=f.name, caption=f"{what}: cut open. Blue moves, red is where it would have to pass through {r}", from_cad=True))
        for n in names:
            if what != plan.KEEP_AFTER:
                here.pop(n)
        if what == plan.KEEP_AFTER:
            aside = {n: p for n, p in here.items() if n not in names}
            here = {n: p for n, p in here.items() if n in names}
    fails = [r for r in rows if r[1] is None or r[1]]
    for what, worst, first in rows:
        if worst is None:
            print(f"  FAIL {what}: {first}")
        elif worst:
            print(f"  FAIL {what}: stopped after {np.linalg.norm(first[0]):.1f} mm by {first[2]}; " + ", ".join(f"{n} / {r} {v:.1f} mm3" for (n, r), (v, _) in worst.items()))
        else:
            print(f"  ok   {what}")
    left = [n for n in here]
    moved = {n for _, names, *_ in plan.STEPS for n in names}
    f = out / "all-parts-that-stay.stl"
    save_stl([p for n, p in parts.items() if n not in moved], f)
    files.append(f)
    f = out / "poses.json"
    f.write_text(json.dumps(poses, indent=1))
    files.append(f)
    ok = len(rows) - len(fails)
    a = "assembly-order", dict(
        title="Taken apart one part at a time", status="failed" if fails else "passed",
        summary=f"{ok} of {len(rows)} steps go cleanly." + (" Blocked: " + "; ".join(r[0] for r in fails) + "." if fails else ""),
        what_was_done=f"The assembly was taken apart in the reverse of its written steps. Each part moved along a straight path in {GRID} mm steps and was checked against every part still in place.",
        numbers=[evidence.number(what, "clear" if w == {} else first if w is None else f"stopped after {np.linalg.norm(first[0]):.1f} mm by {first[2]}", "", "clear", w == {}) for what, w, first in rows],
        media=media, assumptions=["Parts are stiff and exactly the drawn size", "Hoses, cables and rubber feet are left out of the way, because they bend: " + ", ".join(soft) if soft else "No hoses or cables are drawn"],
        cannot_tell=["Whether fingers can hold each part", "Parts left inside at the end and not tested: " + (", ".join(left) or "none")]), files
    if not tools:
        return a, not_done("tool-access", "A straight key reaches every screw", "no step in the plan undoes a screw that is in the drawing")
    blocked = [t for t in tools if t[2]]
    tfiles, tmedia = [], []
    for i, (n, what, v, r, tool) in enumerate(blocked[:3]):
        c = middle(tool ^ parts[r])
        g = out / f"tool-{i + 1}.png"
        draw([(parts[r], GREY), (parts[n], BLUE), (tool, "#d9a400")], g, at=c, span=110, marks=[(c, f"{r} is in the way")], title=what)
        tfiles.append(g)
        tmedia.append(dict(file=g.name, caption=f"{what}: the key meets {r}", from_cad=True))
    if blocked:
        tfiles += spots(parts, [(f"{n}: key blocked by {r}", 0, [n, r], middle(tool ^ parts[r])) for n, _, _, r, tool in blocked], out)
    print(f"  tools: {len(tools) - len(blocked)} of {len(tools)} screw heads reached" + (f", {len(leant)} with a ball-end key leaning 10 or 20 degrees" if leant else "") + "".join(f"\n    BLOCKED {n} ({w}) by {r}" for n, w, _, r, _ in blocked))
    b = "tool-access", dict(
        title="A straight key reaches every screw", status="failed" if blocked else "passed",
        summary=f"A straight key reaches {len(tools) - len(blocked)} of {len(tools)} screw heads at the moment each one is needed." + (f" {len(leant)} of them need a ball-end key that leans by {max(d for _, d in leant)} degrees." if leant else ""),
        what_was_done="A 3 mm key (1.8 mm for set screws), 60 mm long, with a 12 mm wide handle was placed on each screw head, with all parts present that are there at that step.",
        numbers=[evidence.number("Screw heads reached", len(tools) - len(blocked), "", f"all {len(tools)}", not blocked)] + [evidence.number(n, f"blocked by {r}", "", "free", False) for n, _, _, r, _ in blocked],
        media=tmedia, cannot_tell=["Whether there is room to swing an L-shaped key"]), tfiles
    return a, b


def fits(plan, parts, bad, out):
    if not getattr(plan, "FITS", None):
        return not_done("collision-tolerance", "Sliding fits at the worst printing error", "the plan has no sliding fits")
    rows, files, poses, lost = [], [], [], []
    for inner, outer, ways, own, *lift in plan.FITS:
        if inner not in parts or outer not in parts:
            lost += [n for n in (inner, outer) if n not in parts]
            rows.append((inner, outer, None, 0, False))
            continue
        part = parts[inner].translate(lift[0].tolist()) if lift else parts[inner]
        rest = shared(part, parts[outer])
        for d in ways:
            d = np.asarray(d, float)
            room = 0.0
            for sign in (1, -1):
                lo, hi = 0.0, 0.0
                while hi < 3 and shared(part.translate((d * sign * (hi + 0.1)).tolist()), parts[outer]) - rest < SMALL:
                    hi += 0.1
                lo, hi = hi, hi + 0.1
                for _ in range(5):
                    mid = (lo + hi) / 2
                    lo, hi = (mid, hi) if shared(part.translate((d * sign * mid).tolist()), parts[outer]) - rest < SMALL else (lo, mid)
                room += lo
                poses.append({"label": f"{inner} pushed {lo:.2f} mm until it touches {outer}", "gap_mm": 0, "closest": f"{inner} / {outer}",
                              "move": {f"{slug(inner)}.stl": matrix(d * sign * lo + (lift[0] if lift else 0))}})
            made = [plan.PRINTED.get(n, (None,))[0] for n in (inner, outer)]
            worst = ERROR[made[0]] + ERROR[made[1]] + own
            rows.append((inner, outer, room, worst, bool(room >= worst - 0.02)))
    # one row per fit: the tighter direction
    best = {}
    for r in rows:
        if (r[0], r[1]) not in best or (r[2] or 0) - r[3] < (best[r[0], r[1]][2] or 0) - best[r[0], r[1]][3]:
            best[r[0], r[1]] = r
    rows = list(best.values())
    for i, o, room, worst, ok in rows:
        print(f"  {'ok  ' if ok else 'FAIL'} {i} in {o}: " + ("not in the drawing" if room is None else f"{room:.2f} mm of room, needs {worst:.2f}"))
    for n in {n for r in rows if r[2] is not None for n in r[:2]}:
        f = out / f"{slug(n)}.stl"
        save_stl(parts[n], f)
        files.append(f)
    f = out / "poses.json"
    f.write_text(json.dumps(poses, indent=1))
    files.append(f)
    lost = sorted(set(lost))
    rows = [r for r in rows if r[2] is not None]
    tight = [r for r in rows if not r[4]]
    return "collision-tolerance", dict(
        title="Sliding fits at the worst printing error", status=verdict(tight or lost),
        summary=f"{len(rows) - len(tight)} of {len(rows)} sliding fits still go together if every size is off by its worst error." + (" Too tight: " + "; ".join(f"{a} in {b}" for a, b, *_ in tight) + "." if tight else "") + missing_text(lost),
        what_was_done="Each inner part was pushed sideways, both ways, until it touched its hole. The sum is the drawn room. The hole was then taken as too small and the part as too large by the printing error.",
        numbers=[evidence.number(f"{a} in {b}, room", round(room, 2), "mm", f"at least {worst:.2f}", ok) for a, b, room, worst, ok in rows] + missing_rows(lost),
        assumptions=["Width errors: filament prints 0.2 mm, resin prints 0.1 mm, bought parts by their maker's tolerance"],
        cannot_tell=["The real printer's error. Print one test ring first"]), files


def bend(job):
    solid, load, how = job
    p = strength.Part(m3.Manifold(m3.Mesh(*solid)), load.get("grid", 1.0), {"SLA": strength.RESIN, "ALU": strength.ALUMINIUM}.get(how, strength.PETG))
    held = np.any([p.box(*b) for b in load["held"]], 0)
    push = [(p.box(*b), f) for b, f in load.get("push", ())]
    move, mises, u = p.solve(held, push, load.get("g"))
    return p.at, (p.cell + 0.5) * p.h + p.lo, move, mises, u, *p.worst(mises, [held, *[b for b, _ in push]]), p.mat


def strong(plan, parts, bad, out):
    """Each load of the plan on its printed part: how far it bends, how hard it is stressed."""
    if not getattr(plan, "LOADS", None):
        return not_done("drop-and-handling", "Pressed by hand and dropped", "the plan has no loads")
    rows, files, media = [], [], []
    loads = [x for x in plan.LOADS if x["part"] in parts]
    lost = sorted({x["part"] for x in plan.LOADS} - set(parts))
    for n in lost:
        print(f"  FAIL {n}: not in the drawing")
    jobs = []
    for x in loads:
        solid = parts[x["part"]]
        for n in x.get("glued", []):                        # screwed on, taken as one piece
            solid = solid + parts[n]
        if x.get("crop"):                                  # a fine cut of one corner, held where the plan says
            lo, hi = np.array(x["crop"], float)
            solid = solid ^ type(solid).cube((hi - lo).tolist()).translate(lo.tolist())
        mesh = solid.to_mesh()
        jobs.append(((np.array(mesh.vert_properties)[:, :3], np.array(mesh.tri_verts)), x, plan.PRINTED[x["part"]][0]))
    with Pool(int(os.environ.get("WORKERS", 3))) as pool:          # a large part needs about 5 GB
        done = pool.map(bend, jobs, chunksize=1)
    for load, (nodes, cubes, move, mises, u, top, at, mat) in zip(loads, done):
        name, n = load["name"], load["part"]
        ok = bool(top <= mat["strength"] / 2 and move <= load["limit"])
        rows.append((name, move, load["limit"], top, mat["strength"] / 2, ok))
        print(f"  {'ok  ' if ok else 'FAIL'} {name}: bends {move:.2f} mm (limit {load['limit']}), stress {top:.1f} MPa (limit {mat['strength'] / 2}) at {np.round(at, 1)}")
        f = out / f"load-{slug(name)}.png"
        tree, cells = cKDTree(nodes), cKDTree(cubes)
        v, t = arrays(parts[n].refine_to_length(6.0))
        big = min(30.0, 6 / max(move, 1e-6))
        d, i = tree.query(v, k=4)
        w = 1 / (d + 0.1)
        warped = v + big * (u[i] * w[:, :, None]).sum(1) / w.sum(1)[:, None]
        hot = mises[cells.query(v[t].mean(1))[1]] / (mat["strength"] / 2)

        def paint(_, h=np.clip(hot, 0, 1)[:, None]):
            return np.where(h < 0.5, np.array([70, 110, 200]) * (1 - 2 * h) + np.array([235, 215, 90]) * 2 * h,
                            np.array([235, 215, 90]) * (2 - 2 * h) + np.array([205, 40, 30]) * (2 * h - 1))
        draw([((warped, t), paint)], f, look=load.get("look", (1, 1, -0.6)), title=f"{name}: bending drawn {big:.0f} times larger")
        files.append(f)
        media.append(dict(file=f.name, caption=f"{name}. Blue is unloaded, yellow a quarter of the plastic's strength, red half of it. Bending is drawn {big:.0f} times larger", from_cad=True))
    wrong = [r for r in rows if not r[5]]
    return "drop-and-handling", dict(
        title="Pressed by hand and dropped", status=verdict(wrong or lost),
        summary=f"{len(rows) - len(wrong)} of {len(rows)} loads stay under half the strength of the material." + (" Too weak or too soft: " + "; ".join(r[0] for r in wrong) + "." if wrong else "") + missing_text(lost),
        what_was_done="Each printed part was cut into small elastic bricks. The load was put on, and bending and stress were solved for the whole part. The method gives the bending of a simple beam within 2%.",
        numbers=[x for name, move, lim, top, smax, ok in rows for x in (
            evidence.number(f"{name}: bends", round(float(move), 2), "mm", f"at most {lim}", bool(move <= lim)),
            evidence.number(f"{name}: highest stress", round(float(top), 1), "MPa", f"at most {smax}", bool(top <= smax)))] + missing_rows(lost),
        media=media, assumptions=["Printed solid, strength between layers 25 MPa for filament and 35 MPa for resin", "A drop counts as 100 times the part's weight, about a 10 cm fall onto a hard desk", *getattr(plan, "LOAD_NOTES", [])],
        cannot_tell=["How well the printed layers stick together", "Damage from many small knocks"]), files


def prints(plan, parts, bad, out, path):
    if not getattr(plan, "PRINTED", None):
        return not_done("print-check", "Closed files, thin walls and ceilings", "the plan names no printed parts")
    rows, files, media = [], [], []
    for n, (how, up) in plan.PRINTED.items():
        if n not in parts:
            print(f"  FAIL {n}: not in the drawing")
            rows.append((n, how, None))
            continue
        least = {"FDM": 0.8, "TPU": 0.8, "SLA": 0.4, "ALU": 0.5}[how]
        r = printable.check(path, n, up, least - 0.05, 20)
        r["spot"] = r["thin_at"][0][0] if r["thin_at"] else 0.0
        r["least"], r["bad"] = least, not r["closed"] or r["pieces"] != 1 or bool(r["spot"] > SPOT)
        rows.append((n, how, r))
        print(f"  {'FAIL' if r['bad'] else 'ok  '} {n} ({how}): {'closed' if r['closed'] else 'NOT CLOSED'}, {r['pieces']} piece, {r['spot']:.0f} mm2 in one place ({r['thin']:.0f} in all) thinner than {least} mm, "
              f"{r['hang']:.0f} mm2 of near-flat ceiling" + (f", thin at {r['thin_at'][:2]}" if r["spot"] > SPOT else ""))
        if r["spot"] > SPOT:
            c = np.array(r["thin_at"][0][1])
            f = out / f"thin-{slug(n)}.png"
            draw([(near(parts[n], c, 15), GREY)], f, at=c, span=36, look=getattr(plan, "LOOK", {}).get("thin " + n, (-1, 1, -0.7)), marks=[(c, f"under {least} mm")], title=n)
            files.append(f)
            media.append(dict(file=f.name, caption=f"{n}: largest thin place", from_cad=True))
    wrong = [r for r in rows if r[2] is None or r[2]["bad"]]
    thin = [(f"{n}: under {r['least']} mm", 0, [n], at) for n, _, r in rows if r and r["spot"] > SPOT for _, at in r["thin_at"][:3]]
    files += spots(parts, thin, out) if thin else []
    nums = []
    for n, how, r in rows:
        if r:
            nums += [evidence.number(f"{n}: largest place thinner than {r['least']} mm", round(float(r["spot"]), 1), "mm2", f"at most {SPOT}", bool(r["spot"] <= SPOT)),
                     evidence.number(f"{n}: near-flat ceilings that need a bridge or support", round(float(r["hang"])), "mm2")]
    nums += missing_rows([n for n, _, r in rows if r is None])
    return "print-check", dict(
        title="Closed files, thin walls and ceilings", status="failed" if wrong else "passed",
        summary=f"{len(rows) - len(wrong)} of {len(rows)} printed parts are closed, in one piece and thick enough." + (" Look at: " + ", ".join(r[0] for r in wrong) + "." if wrong else ""),
        what_was_done="60,000 points on each printed part were measured straight through to the other side. Faces within 20 degrees of level that look down, over 0.3 mm above the bed, were added up.",
        numbers=nums, media=media, assumptions=["Filament prints need 0.8 mm, two lines of a 0.4 mm nozzle. Resin prints need 0.4 mm", f"Sharp edges count as thin too, so up to {SPOT} mm2 within 8 mm is allowed",
                                                "Ribs under 1 mm high between engraved letters are left out: " + (", ".join(f"{n} {r['letters']:.0f} mm2" for n, _, r in rows if r and r["letters"] > 1) or "none")],
        cannot_tell=["Whether bridges sag on a real printer"]), files


def by_place(parts, where):
    """Rename parts that the plan knows by their place (centre of the bounding box). The rest of that kind get the numbers left over."""
    def centre(p):
        b = np.array(p.bounding_box())
        return (b[:3] + b[3:]) / 2
    kinds = {n.split(" #")[0] for n in where}
    loose = {n: centre(p) for n, p in parts.items() if n.split(" #")[0] in kinds}
    new = {}
    for name, at in where.items():
        near = min(loose, key=lambda n: np.linalg.norm(loose[n] - at), default=None)
        if near and np.linalg.norm(loose[near] - at) < 1:
            new[near] = name
            loose.pop(near)
    for i, n in enumerate(loose):
        new[n] = f"{n.split(' #')[0]} #{900 + i}"               # not in the plan, so the assembly test will say so
    return {new.get(n, n): p for n, p in parts.items()}, new


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("plan")
    ap.add_argument("tests", nargs="*")
    ap.add_argument("--step")
    ap.add_argument("--file", action="store_true")
    ap.add_argument("--save", help="keep the pictures and results in this folder")
    ap.add_argument("--note", default="New design file", help="what changed since the last filed result")
    o = ap.parse_args()
    plan = importlib.import_module(f"plans.{o.plan}")
    path = pathlib.Path(o.step) if o.step else ROOT / plan.STEP_FILE
    parts, bad = manifolds(path)
    parts, new = by_place(parts, getattr(plan, "WHERE", {}))
    bad = [(new.get(b[0], b[0]), *b[1:]) for b in bad]
    lost = [n for n in plan.SKIP if n not in parts]
    if lost:
        print(f"note: the plan leaves out parts that are not in the drawing: {', '.join(lost)}")
    parts = {n: p for n, p in parts.items() if n not in plan.SKIP}
    bad = [b for b in bad if b[0] not in plan.SKIP]
    want = o.tests or ["collide", "apart", "fits", "print", "strong"]
    for t in want:
        print(t)
        with tempfile.TemporaryDirectory() as tmp:
            out = pathlib.Path(tmp)
            got = {"collide": lambda: [collide(plan, parts, bad, out)], "apart": lambda: apart(plan, parts, bad, out), "tools": lambda: apart(plan, parts, bad, out)[1:],
                   "fits": lambda: [fits(plan, parts, bad, out)], "print": lambda: [prints(plan, parts, bad, out, path)],
                   "strong": lambda: [strong(plan, parts, bad, out)]}[t]()
            for test, result, files in got:
                if o.save:
                    d = pathlib.Path(o.save) / test
                    d.mkdir(parents=True, exist_ok=True)
                    for f in files:
                        shutil.copy(f, d / f.name)
                    (d / "result.json").write_text(json.dumps(result, indent=1))
                if o.file and result["status"] == "not-done":
                    print(f"  not filed: {test}")
                elif o.file:
                    result.update(design_version=evidence.version(path), change=o.note)
                    here = pathlib.Path(__file__).parent
                    code = [here / "mechanical.py", here / f"plans/{o.plan}.py"]
                    result["evidence"] = [c.name for c in code] + [f.name for f in files if f.suffix in (".json", ".stl")]
                    evidence.file(o.plan, test, result, [*files, *code])
