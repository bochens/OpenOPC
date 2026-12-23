"""Does the light of a particle get through the drawn parts to the sensor?

    python particle_light.py nano|micro|light|trio [--step FILE.step or folder with STL files] [--file] [--note TEXT]

The sizing test works with simple shapes for what each sensor sees. This follows the same light through every drawn part,
as straight rays from the crossing to the sensor or lens, with one bounce where there is a mirror. A wall that somebody forgot
to open, or a mirror that sits behind plastic, shows up as a sensor that gets less than the sizing test assumes.
"""
import argparse
import importlib
import pathlib
import sys
import tempfile

import manifold3d as m3
import matplotlib
import numpy as np

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE / "sizing"))
import evidence  # noqa: E402
import scatter as S  # noqa: E402
from common import places  # noqa: E402
from rays import Scene, reflect, sphere_points  # noqa: E402
from solid import bodies, manifolds  # noqa: E402

LEAST = 0.9                      # share of the assumed light that must arrive
CHIP = 1.325                     # mm, half side of the BPW34's chip
SKIN = 0.05                      # mm, start a bounced ray this far off the mirror, to clear its flat triangles
SIZES = (0.3, 1.0)               # um, where the assumed and the traced light are compared


def first(scene, p, d):
    """Name of the first part each ray meets ("" for none), and the distance."""
    tri, t = scene.hit(p, d)
    names = np.array([*scene.names, ""])
    return names[scene.part_of(tri)], t


def on_chip(o, d, centre, normal):
    """True where a ray crosses the square of the chip, from its front. The chip's sides run along z and across it."""
    c, n = np.asarray(centre, float), np.asarray(normal, float)
    u = np.array([0, 0, 1.0])
    w = np.cross(n, u)
    t = ((c - o) @ n) / np.where(abs(d @ n) < 1e-9, 1e-9, d @ n)
    q = o + t[:, None] * d - c
    return (t > 0) & (d @ n < 0) & (abs(q @ u) < CHIP) & (abs(q @ w) < CHIP)


def chip(scene, p, d, sensor, centre, normal, mirror=None, radius=20.0, good=11.25):
    """1 where a ray ends on a bare chip straight, 2 by the mirror, and the name of the last part that each ray met."""
    o = np.tile(p, (len(d), 1)).astype(float)
    name, far = first(scene, o, d)
    depth = (np.asarray(centre, float) - o - far[:, None] * d) @ np.asarray(normal, float)      # how far the chip lies behind the spot that was hit
    how = np.where((name == sensor) & (abs(depth) < 1.5) & on_chip(o, d, centre, normal), 1, 0)
    lost = [n for n in (sensor, mirror) if n and n not in scene.names]
    if lost:
        raise SystemExit(f"Not in this drawing: {', '.join(lost)}. The sizing input is for another version of the instrument.")
    if mirror:
        v = scene.home[mirror][0]                      # the drawn mirror: its front in the middle faces the air
        n = np.asarray(normal, float)
        front = v[np.linalg.norm(v - (v @ n)[:, None] * n, axis=1) < 0.6] @ n
        toward = np.sign((v @ n).mean())
        ball = n * (toward * abs(front).min() - toward * radius)
        i = np.flatnonzero(name == mirror)
        b = ((o[i] - ball) * d[i]).sum(1)
        q = o[i] + (-b + np.sqrt(b * b - ((o[i] - ball)**2).sum(1) + radius**2))[:, None] * d[i]
        nrm = (ball - q) / radius
        r = reflect(d[i], nrm)
        name2, _ = first(scene, q + SKIN * nrm, r)
        off = np.linalg.norm((q - ball) - ((q - ball) @ n)[:, None] * n, axis=1)
        how[i[(name2 == sensor) & (off < good) & on_chip(q, r, centre, normal)]] = 2
        name[i] = name2
    return how, name


def nano(ins, scene):
    sees = ins.detectors[0]["sees"]
    x, y = (next(v for w, v, *_ in ins.inputs if w == k) for k in ("photodiode centre downstream along the laser", "air to photodiode chip"))
    board = next((n for n in ("Photodiode BPW34S", "pcb") if n in scene.names), "pcb")          # newer drawings have it on the circuit board
    yield "photodiode", sees, lambda p, d: (lambda how, name: ((how > 0) * 1.0, name))(*chip(scene, p, d, board, (x, y, 0), (0, -1, 0)))


def micro(ins, scene):
    v = {w: a for w, a, *_ in ins.inputs}
    share = v["photodiode case lets through"] * np.array([0, 1.0, v["mirror reflects"]])
    yield "photodiode", ins.detectors[0]["sees"], lambda p, d: (lambda how, name: (share[how], name))(
        *chip(scene, p, d, "Detector board", (0, v["air to photodiode chip"], 0), (0, -1, 0), "Curved mirror, 25 mm"))


def trio(ins, scene):
    """Only as far as the first lens of each sensor. trio/analysis/ray_trace.py goes on through the lenses."""
    lens = {"violet lens": "wide_lens", "ring": "frontring", "45 degrees": "front45", "90 degrees": "front90", "135 degrees": "front135", "tilted": "fronttilt"}
    turn = {"violet lens": np.diag([1.0, -1, 1])}     # the sizing file puts this lens on the other side, which changes nothing there
    v = {w: a for w, a, *_ in ins.inputs}
    for det in ins.detectors:
        m = turn.get(det["name"], np.eye(3)) @ np.diag([1.0, -1, 1] if det["name"] in ("45 degrees", "135 degrees", "90 degrees", "tilted") else [1.0, 1, 1])

        def sees(d, p, f=det["sees"], m=m):
            return f(d @ m, p)

        shadow = v["ring's share past the trap tube and chip"]["green"] if det["name"] == "ring" else 1.0      # already in the sizing file

        def trace(p, d, f=sees, want=lens[det["name"]], shadow=shadow):
            name, _ = first(scene, np.tile(p, (len(d), 1)).astype(float), d)
            return f(d, p) / shadow * (name == want), name
        yield det["name"], sees, trace


# parts left out: drawn light, and for Trio everything behind the lenses
LEAVE = {"nano": ("Laser light",), "micro": (), "trio": ("beam_", "Green light", "Red light", "Violet light")}


def light(path):
    """Light's sizing input is itself a trace of the drawing. Trace it again and compare."""
    from light_signal import REFLECT, Optics
    m = np.load(HERE / "sizing/instruments/light_map.npz")
    opt, d = Optics(path), S.sphere(60000)
    now = S.weights(d, [np.array([0, 1.0, REFLECT])[opt.to_chip(p, d)] for p in m["at"]], (0, 0, 1))
    pairs = [tuple(S.cross_section(d_um, 1.5, 658, *w).mean() for w in ((m["w1"], m["w2"]), now)) for d_um in SIZES]
    return [("photodiode", d_um, b / a, {}) for d_um, (a, b) in zip(SIZES, pairs)]


def others(which, path):
    ins = importlib.import_module(f"instruments.{which}").ins
    names = [n for n in bodies(path, 0.02) if not n.startswith(LEAVE[which])]
    scene, d = Scene(path, names), sphere_points(60000)
    at = places(ins.stream_mm, getattr(ins, "stream_along_mm", None))
    nm = ins.lasers[-1 if which == "trio" else 0]["nm"]
    rows, lines = [], []
    a = np.radians(np.arange(0, 360, 0.75))
    flat = np.column_stack([np.cos(a), np.sin(a), 0 * a])
    for what, sees, trace in {"nano": nano, "micro": micro, "trio": trio}[which](ins, scene):
        want = np.array([sees(d, p) for p in at])
        got, met = map(np.array, zip(*(trace(p, d) for p in at)))
        lost = (want > 0) & (got <= 0)
        stops = {k: float((want * (lost & (met == k))).sum() / want.sum()) for k in np.unique(met[lost])}
        stops = {k or "nothing, it misses the sensor": v for k, v in sorted(stops.items(), key=lambda x: -x[1]) if v > 0.005}
        for d_um in SIZES:
            x, y = (S.cross_section(d_um, 1.5, nm, *S.weights(d, w, (0, 0, 1))).mean() for w in (want, got))
            rows.append((what, d_um, y / x, stops))
        middle = np.zeros(3)
        expected = sees(flat, middle) > 0
        _, far = first(scene, np.tile(middle, (len(flat), 1)), flat)
        lines += [(flat[i] * min(far[i], 60), bool(trace(middle, flat)[0][i] > 0)) for i in np.flatnonzero(expected)]
    return rows, lines, names


def draw(path, names, lines, out):
    """The cut through the drawing at the height of the crossing, and the light that should reach a sensor."""
    fig, ax = plt.subplots(figsize=(8, 6))
    parts, _ = manifolds(path)
    for n in names:
        if n in parts:
            for loop in parts[n].slice(0.01).to_polygons():
                ax.fill(*np.asarray(loop).T, fc="#d5d8dc", ec="#59616b", lw=0.6)
    for end, ok in lines:
        ax.plot([0, end[0]], [0, end[1]], color="#1a7f4b" if ok else "#c62828", lw=0.7)
    r = 1.25 * max([np.linalg.norm(e) for e, _ in lines] + [8])
    ax.set(xlim=(-r, r), ylim=(-r, r), aspect="equal", xlabel="along the laser, mm", ylabel="mm")
    ax.set_title("Light of a particle, up to the first part it meets. Green arrives, red is stopped", fontsize=10)
    fig.savefig(out, dpi=130, bbox_inches="tight")


def main(which, path, save, note):
    rows, lines, names = (light(path), [], []) if which == "light" else others(which, path)
    good = [r[2] >= LEAST for r in rows]
    for (what, d_um, share, stops), ok in zip(rows, good):
        print(f"  {'ok  ' if ok else 'FAIL'} {what}, {d_um} um particle: {100 * share:.0f}% of the light that the sizing test assumes"
              + ("" if not stops else ", some stopped by " + ", ".join(f"{k} ({100 * v:.0f}%)" for k, v in stops.items())))
    if not save:
        return
    with tempfile.TemporaryDirectory() as tmp:
        files, media = [HERE / "particle_light.py"], []
        if lines:
            png = pathlib.Path(tmp) / "particle-light.png"
            draw(path, names, lines, png)
            files.append(png)
            media = [dict(file=png.name, caption="Cut through the drawing at the height of the laser. Lines: light that the sizing test counts on", from_cad=True)]
        blocked = sorted({k for _, _, share, stops in rows if share < LEAST for k in stops})
        evidence.file(which, "particle-light", dict(
            title="Light of a particle followed through the drawn parts", group="optical", status="passed" if all(good) else "failed",
            summary=("Every sensor gets the light that the sizing test counts on." if all(good) else
                     f"The sensor gets only {100 * min(r[2] for r in rows):.0f}% of the light that the sizing test counts on. In the way: {', '.join(blocked)}."),
            what_was_done="Straight rays were sent from the crossing in 60,000 directions through every drawn part, with one bounce where there is a mirror. "
                          "What reaches the sensor was compared with what the sizing test assumes." + (" For Trio this ends at the first lens of each sensor." if which == "trio" else ""),
            numbers=[evidence.number(f"{w}, {d_um} um particle", round(100 * s), "% of assumed", f"at least {100 * LEAST:.0f}", bool(ok)) for (w, d_um, s, _), ok in zip(rows, good)],
            media=media, evidence=[f.name for f in files], design_version=evidence.version(path),
            cannot_tell=["Whether real mirrors, lenses and black surfaces are as good as assumed"], change=note or "New design file"), files)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("instrument", choices=("nano", "micro", "light", "trio"))
    ap.add_argument("--step", help="default: the drawing in the repository")
    ap.add_argument("--file", action="store_true", help="file the result as test evidence")
    ap.add_argument("--note")
    a = ap.parse_args()
    main(a.instrument, a.step or str(HERE.parent / a.instrument / "cad" / f"openopc_{a.instrument}.step"), a.file, a.note)
