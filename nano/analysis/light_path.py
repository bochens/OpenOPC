#!/usr/bin/env python3
"""Two checks of the OpenOPC Nano's drawn light path: does the beam clear every edge, and does the photodiode see the whole air jet?

Sends rays from the laser through the drawn slit, glass rod and light stop, then casts rays from the air jet to the
photodiode's chip. Reads the assembly and draws two pictures. Needs numpy, cadquery, trimesh, embreex and matplotlib.
Run: python nano/analysis/light_path.py [step file] [folder for pictures]
"""
import sys
from pathlib import Path

import numpy as np
import trimesh

import stray_light as sl
from nano_model import jet_points

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402

SHOW = {"Base": "#3a3d42", "Silicone": "#d9742b", "Black trap plate": "#000000", "Light path cover": "#8a929c", "Laser in its holder": "#cfae5b", "Brass nozzle, 0.6 mm": "#cfae5b",
        "Photodiode foam": "#d9772b", "Photodiode D2": "#2f5d8a", "Board": "#3f7a4f"}


def follow(mesh, p, d, w, chip):
    """Rays until they meet a wall, through the rod once. Returns paths, and where each ray ended."""
    ray = mesh.ray
    ends = np.full((len(p), 3), np.nan)
    h, i, _ = ray.intersects_location(p, d, multiple_hits=False)
    ends[i] = h
    far = np.full(len(p), np.inf)
    far[i] = np.linalg.norm(h - p[i], axis=1)
    rel = p[:, :2] - [sl.ROD_X, 0]
    a, b = (d[:, :2]**2).sum(1), (rel * d[:, :2]).sum(1)
    disc = b * b - a * ((rel**2).sum(1) - sl.ROD_R**2)
    t = (-b - np.sqrt(np.maximum(disc, 0))) / a
    glass = (disc > 0) & (t > 0) & (t < far)
    blocked = [(p[k], ends[k]) for k in np.flatnonzero(~glass)]
    q = p[glass]
    e, dd, ww = sl.rod(q, d[glass], w[glass])
    n = glass.sum()
    e, dd, ww = e[n:2 * n], dd[n:2 * n], ww[n:2 * n]            # straight through, first pass
    dd = dd / np.linalg.norm(dd, axis=1)[:, None]
    h, i, tri = ray.intersects_location(e + 1e-4 * dd, dd, multiple_hits=False)
    end = np.full((n, 3), np.nan)
    end[i] = h
    return blocked, q, q + t[glass][:, None] * d[glass], e, end, ww


def main():
    path = Path(sys.argv[1]) if len(sys.argv) > 1 else sl.ROOT / "nano" / "cad" / "openopc_nano.step"
    out = Path(sys.argv[2]) if len(sys.argv) > 2 else Path(".")
    # The silicone under the light path cover is four solids, which the file calls "solid 1" to "solid 4".
    found = [("Board" if k.startswith("=>") else "Silicone" if k.startswith(("Silicone", "solid")) else k, m) for k, m in sl.parts(path)]
    walls = trimesh.util.concatenate([m for k, m in found if not any(s in k.lower() for s in sl.SKIP)])
    p, d, w = sl.source(40_000)
    blocked, start, enter, leave, end, ww = follow(walls, p, d, w, sl.CHIP)
    total = w.sum()
    past = end[:, 0] > 3.4                                        # reached the far side of the light chamber
    trap = end[:, 0] > 5.0
    print("Beam: %.0f%% of the diode's light is cut by the slit, %.0f%% reaches the light trap, %.2f%% ends on an edge in between"
          % (100 * (1 - ww.sum() / total), 100 * ww[trap].sum() / total, 100 * ww[~trap].sum() / total))
    miss = end[~trap]
    if len(miss):
        print("   those rays end at x from %.1f to %.1f mm" % (np.nanmin(miss[:, 0]), np.nanmax(miss[:, 0])))
    # clearance of the beam from the photodiode and the nozzle's tip while it crosses the chamber
    s = (end - leave) / (end[:, :1] - leave[:, :1])
    at = lambda x: leave + (x - leave[:, :1]) * s
    top = max(np.nanpercentile(at(x)[trap][:, 1], 99.99) for x in np.linspace(0.2, 4.2, 9))
    print("   highest ray under the photodiode: %.2f mm above the axis, the photodiode starts at 2.57 mm" % top)
    # view from the jet to the chip
    x, z, y, half = sl.CHIP[0], sl.CHIP[2], 2.571, sl.CHIP[3]
    g = (np.arange(40) + 0.5) / 40 * 2 - 1
    gx, gz = np.meshgrid(x + half * g, z + half * g, indexing="ij")
    seen = np.zeros(gx.shape)
    pts = jet_points(0.30)[:, [0, 2, 1]]                           # the model's jet runs along its y, the drawing's along z
    for q in pts:
        to = np.c_[gx.ravel(), np.full(gx.size, y - 0.02), gz.ravel()]
        v = to - q
        r = np.linalg.norm(v, axis=1)
        h, i, _ = walls.ray.intersects_location(np.repeat(q[None], len(v), 0), v / r[:, None], multiple_hits=False)
        ok = np.ones(len(v), bool)
        ok[i] = np.linalg.norm(h - q, axis=1) > r[i] - 0.05
        seen += ok.reshape(gx.shape) / len(pts)
    print("Photodiode: sees %.1f%% of the way to its chip clear, from %d places in the jet. Worst spot on the chip %.0f%%"
          % (100 * seen.mean(), len(pts), 100 * seen.min()))

    plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 10})
    fig, ax = plt.subplots(figsize=(11, 4.2), dpi=180)
    for name, mesh in found:
        if name in SHOW:
            cut = mesh.section([0, 0, 1], [0, 0, 0.02])
            if cut is not None:
                flat, back = cut.to_2D(to_2D=np.linalg.inv(np.array([[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0.02], [0, 0, 0, 1.0]])))
                for poly in flat.polygons_full:
                    ax.fill(*np.array(poly.exterior.coords).T, color=SHOW[name], lw=0)
                    for hole in poly.interiors:
                        ax.fill(*np.array(hole.coords).T, color="white", lw=0)
    ax.add_patch(plt.Circle((sl.ROD_X, 0), sl.ROD_R, fc="#bfe3f2", ec="#6aa9c4", lw=.8, zorder=3))
    for k in range(0, len(leave), max(1, len(leave) // 90)):
        ax.plot([start[k, 0], enter[k, 0], leave[k, 0], end[k, 0]], [start[k, 1], enter[k, 1], leave[k, 1], end[k, 1]], color="#e5484d", lw=.35, alpha=.6, zorder=4)
    for a, b in blocked[:: max(1, len(blocked) // 25)]:
        ax.plot([a[0], b[0]], [a[1], b[1]], color="#e5a14d", lw=.35, alpha=.7, zorder=4)
    ax.plot(0, 0, "o", ms=4, color="black", zorder=5)
    ax.text(-28.6, -6.1, "orange: black silicone and foam in the seams", color="#b45a1a", ha="left")
    note = lambda text, xy, to: ax.annotate(text, xy, to, arrowprops=dict(arrowstyle="-", lw=.7, color="#555"), ha="center", color="#222")
    note("laser and lens", (-20, 2.4), (-21, 8.7)); note("slit", (-16, 0.5), (-15.4, 8.7)); note("glass rod", (-5, 1.4), (-7.6, 8.7))
    note("air jet, seen end on", (0, 0), (-1.6, -6.0)); note("photodiode", (2.2, 3.0), (2.2, 8.7)); note("light trap", (7.6, 0.2), (8.2, -6.0)); note("circuit board", (-11, 4.3), (-11.4, 8.7))
    ax.set(xlim=(-29, 11.5), ylim=(-6.6, 9.4), aspect="equal", xlabel="mm", ylabel="mm")
    for s_ in ("top", "right"):
        ax.spines[s_].set_visible(False)
    fig.tight_layout()
    fig.savefig(out / "light-path-rays.png")
    fig, ax = plt.subplots(figsize=(4.8, 4.2), dpi=180)
    im = ax.imshow(100 * seen.T, origin="lower", extent=(x - half, x + half, z - half, z + half), vmin=0, vmax=100, cmap="cividis")
    ax.set(xlabel="along the laser, mm", ylabel="along the air, mm", title="Share of the air jet that each\nspot of the chip can see, %")
    fig.colorbar(im)
    fig.tight_layout()
    fig.savefig(out / "photodiode-view.png")


if __name__ == "__main__":
    main()
