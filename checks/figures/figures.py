"""Draws the figures of the size test and the airflow and strength calculations that the README pages show.

    python figures.py size            images/response.png, images/counting.png and trio/images/response.png, from checks/sizing
    python figures.py air             the airflow figures, from data/air.npz and data/inlet.json
    python figures.py strength LIGHT MICRO
                                     images/strength.png, from the folders that `mechanical.py light strong --save LIGHT`
                                     and the same for micro write

Everything in them is calculated. data/air.npz holds upright cuts through the solved air of the 3D flow model
(OpenFOAM): speeds in m/s on a grid in mm. The laser crosses at 0, 0. In "wind", 0 is the top of the cover.
"""
import importlib.util
import json
import pathlib
import re
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
from matplotlib.colors import LinearSegmentedColormap
from matplotlib.ticker import FixedLocator, FuncFormatter, NullLocator

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
INK, SOFT, GRID, HOUSING, LASER = "#191919", "#666666", "#e4e4e4", "#d3d5d8", "#dc3c3d"
COLOUR = {"Nano": "#257de0", "Micro": "#f47230", "Light": "#00b894", "Trio": "#6a4ce2"}
SPEED = LinearSegmentedColormap.from_list("speed", [(0, "#ffffff"), (0.08, "#cce3fd"), (0.25, "#84b9f3"), (0.5, "#338ced"), (0.75, "#1757ac"), (1, "#0a2c5e")])
EDGES = {"Nano": "nano/firmware/core/response_table.c", "Micro": "micro/firmware/core/response_table.c", "Light": "firmware/core/response_table.c"}
plt.rcParams.update({"font.family": ["Inter", "DejaVu Sans"], "font.size": 13, "text.color": INK, "axes.labelcolor": INK, "axes.edgecolor": "#b5b5b5",
                     "xtick.color": SOFT, "ytick.color": SOFT, "axes.spines.top": False, "axes.spines.right": False, "axes.titlesize": 15,
                     "axes.titleweight": "bold", "axes.titlelocation": "left", "axes.titlepad": 10, "lines.linewidth": 2.4, "savefig.dpi": 220})


def sizes(ax, ticks, low, high):
    ax.set_xscale("log")
    ax.set_xlim(low, high)
    ax.xaxis.set_major_locator(FixedLocator(ticks))
    ax.xaxis.set_minor_locator(NullLocator())
    ax.xaxis.set_major_formatter(FuncFormatter(lambda v, _: f"{v:g}"))


def save(f, path):
    f.savefig(ROOT / path, bbox_inches="tight", pad_inches=0.12, facecolor="white")
    plt.close(f)
    print(path)


# ---- size test ------------------------------------------------------------------------------------
def signals(name):
    """Scatter signals of one instrument in nA, [size][channel][place in the air], with the names and the counting threshold."""
    sys.path[:0] = [str(ROOT / "checks/sizing")]
    import common as C
    import sizing as Z
    s = importlib.util.spec_from_file_location(name, ROOT / f"checks/sizing/instruments/{name.lower()}.py")
    m = importlib.util.module_from_spec(s)
    s.loader.exec_module(m)
    op = Z.Optics(m.ins)
    return C.GRID, op.names, 1e9 * op.table(C.PARTICLES["outdoor"], C.GRID)[0]


def response():
    f, axes = plt.subplots(2, 2, figsize=(9.2, 8.6))
    for ax, name in zip(axes.flat, COLOUR):
        d, names, y = signals(name)
        low, high = json.loads((ROOT / f"checks/sizing/results/{name.lower()}.json").read_text())["claimed"]
        on = (d >= low * 0.75) & (d <= high * 1.15)
        shown = [("", names[0], COLOUR[name])] if name != "Trio" else [
            ("violet laser", "violet lens, violet", COLOUR["Trio"]), ("green laser", "45 degrees, green", "#008a17"), ("red laser", "45 degrees, red", "#ec4647")]
        if name in EDGES:
            text = re.search(r"bin_edges_um\[BINS \+ 1\] = \{(.*?)\}", (ROOT / EDGES[name]).read_text(), re.S)[1]
            edges = [float(x) for x in re.findall(r"[\d.]+(?=f)", text)]
            for e in edges:
                ax.axvline(e, color="#c9c9c9", lw=0.9, zorder=0)
            ax.set_title(f"{name}, {len(edges) - 1} size bins")
        else:
            ax.set_title(f"{name}, single-particle sizing")
        for label, channel, colour in shown:
            z = y[on, names.index(channel)]
            ax.fill_between(d[on], *np.percentile(z, (5, 95), axis=1), color=colour, alpha=0.22, lw=0)
            ax.plot(d[on], z.mean(1), color=colour, label=label)
        if name == "Trio":
            ax.legend(frameon=False, loc="lower right", fontsize=12, handlelength=1.4)
        ax.set_yscale("log")
        ax.yaxis.set_major_formatter(FuncFormatter(lambda v, _: f"{v:g}" if v < 1e4 else f"{v:,.0f}"))
        ax.yaxis.set_minor_locator(NullLocator())
        ax.grid(axis="y", color=GRID, lw=0.8)
        ax.set_axisbelow(True)
        sizes(ax, (0.2, 0.5, 1, 2, 5, 10, 20, 40), low * 0.75, high * 1.15)
    for ax in axes[1]:
        ax.set_xlabel("optical diameter, µm")
    for ax in axes[:, 0]:
        ax.set_ylabel("calculated scatter signal, nA")
    f.tight_layout(w_pad=2, h_pad=2)
    save(f, "images/response.png")


ANGLES = (("ring", "12 to 22° (ring)", "#eda100", "-"), ("45 degrees", "45 ± 18°", "#e34948", "-"), ("90 degrees", "90 ± 18°", "#2a78d6", "-"),
          ("tilted", "90 ± 18°, 55° out of plane", "#4a3aa7", (0, (3, 1.6))), ("135 degrees", "135 ± 18°", "#1baf7a", "-"),
          ("violet lens", "90 ± 50° (405 nm only)", "#191919", "-"))


def angles():
    """Trio's scatter signal on each of its six detectors, one panel for each wavelength."""
    f, axes = plt.subplots(2, 2, figsize=(9.2, 8.6), sharex=True, sharey=True)
    d, names, y = signals("Trio")
    low, high = json.loads((ROOT / "checks/sizing/results/trio.json").read_text())["claimed"]
    on = (d >= low * 0.75) & (d <= high * 1.15)
    for ax, (laser, nm) in zip(axes.flat, (("violet", 405), ("green", 520), ("red", 658))):
        for detector, label, colour, dash in ANGLES:
            if f"{detector}, {laser}" in names:
                ax.plot(d[on], y[on, names.index(f"{detector}, {laser}")].mean(1), color=colour, ls=dash, lw=1.9, label=label)
        ax.set_title(f"{nm} nm")
        ax.set_yscale("log")
        ax.yaxis.set_major_formatter(FuncFormatter(lambda v, _: f"{v:g}" if v < 1e4 else f"{v:,.0f}"))
        ax.yaxis.set_minor_locator(NullLocator())
        ax.grid(axis="y", color=GRID, lw=0.8)
        ax.set_axisbelow(True)
        sizes(ax, (0.2, 0.5, 1, 2, 5, 10, 20), low * 0.75, high * 1.15)
        ax.tick_params(labelbottom=True, labelleft=True)
        ax.set_xlabel("optical diameter, µm")
    for ax in axes[:, 0]:
        ax.set_ylabel("calculated scatter signal, nA")
    axes[1, 1].axis("off")
    axes[1, 1].legend(*axes[0, 0].get_legend_handles_labels(), title="Scattering angle", title_fontproperties=dict(weight="bold", size=14),
                      alignment="left", frameon=False, loc="center left", fontsize=13, handlelength=2, labelspacing=0.7)
    f.tight_layout(w_pad=2, h_pad=2)
    save(f, "trio/images/response.png")


def counting():
    f, (a, b) = plt.subplots(1, 2, figsize=(9.2, 4.6), sharey=True)
    for name, colour in COLOUR.items():
        x, y = np.array(json.loads((ROOT / f"checks/sizing/results/{name.lower()}.json").read_text())["cases"]["expected"]["counted"]).T
        a.plot(x, y, color=colour, label=name)
    a.legend(frameon=False, loc="center right", handlelength=1.4)
    sizes(a, (0.1, 0.2, 0.3, 0.5, 1), 0.07, 0.9)
    a.set_title("Counting efficiency")
    a.set_ylabel("calculated efficiency, %")
    ends = json.loads((HERE / "data/inlet.json").read_text())["still air to the laser"]
    for name, points in ends.items():
        x, y = np.array([(float(k), v) for k, v in points.items()]).T
        b.plot(x, y, color=COLOUR[name], marker="o", ms=6, mec="white", mew=1.2)
    b.annotate("Nano, openings\nto the side", (12, 32), xytext=(-12, -14), textcoords="offset points", ha="right", va="center", weight="bold")
    b.annotate("Micro", (30, 100), xytext=(0, 9), textcoords="offset points", ha="center", weight="bold")
    b.annotate("Light", (2.2, 97), xytext=(0, 9), textcoords="offset points", ha="center", weight="bold")
    sizes(b, (1, 2, 5, 10, 20, 50), 0.9, 60)
    b.set_title("Transmission, still air to laser")
    for ax in (a, b):
        ax.set_ylim(0, 112)
        ax.set_yticks(range(0, 101, 20))
        ax.grid(axis="y", color=GRID, lw=0.8)
        ax.set_axisbelow(True)
    a.set_xlabel("optical diameter, µm")
    b.set_xlabel("aerodynamic diameter, µm")
    f.tight_layout(w_pad=2)
    save(f, "images/counting.png")


# ---- airflow --------------------------------------------------------------------------------------
class Cut:
    def __init__(self, name):
        with np.load(HERE / "data/air.npz") as z:
            self.h, self.z = z[f"{name}_h"].astype(float), z[f"{name}_z"].astype(float)
            self.solid = z[f"{name}_solid"]
            self.speed, self.u, self.w = (z[f"{name}_{q}"].astype(float) for q in ("speed", "u_h", "u_z"))

    def draw(self, ax, top):
        ax.set_facecolor(HOUSING)
        m = ax.pcolormesh(self.h, self.z, np.ma.array(self.speed, mask=self.solid), cmap=SPEED, vmin=0, vmax=top, shading="nearest", rasterized=True)
        ax.set_aspect("equal")
        for s in ax.spines.values():
            s.set_visible(False)
        return m

    def path(self, h, z, step=0.04, longest=6000):
        """The way of a bit of air that starts at h, z. Small particles follow it."""
        dh, dz, out = self.h[1] - self.h[0], self.z[1] - self.z[0], [(h, z)]
        for _ in range(longest):
            i, j = int(round((z - self.z[0]) / dz)), int(round((h - self.h[0]) / dh))
            if not (0 <= i < len(self.z) and 0 <= j < len(self.h)) or self.solid[i, j] or self.speed[i, j] < 0.004:
                break
            v = np.hypot(self.u[i, j], self.w[i, j]) or 1
            h, z = h + step * self.u[i, j] / v, z + step * self.w[i, j] / v
            out.append((h, z))
        return np.array(out).T


def laser(ax, reach, label=True, x=None):
    ax.plot((-reach, reach), (0, 0), color=LASER, lw=1.8)
    if label:
        ax.text(x or reach * 0.97, 0.35, "laser", ha="right", va="bottom", fontsize=12)


def airflow():
    show = {"Nano": (22.8, 0.9), "Micro": (24.4, 1.9), "Light": (24.4, 0.8)}
    f, axes = plt.subplots(1, 3, figsize=(9.2, 8.6), sharey=True, gridspec_kw={"wspace": 0.06})
    for ax, (name, (start, wide)) in zip(axes, show.items()):
        c = Cut(name.lower())
        m = c.draw(ax, 4.5)
        for h in np.linspace(-wide, wide, 5):
            ax.plot(*c.path(h, start), color=INK, lw=0.55)
        laser(ax, 4.95)
        ax.set_xlim(-5, 5)
        ax.set_ylim(-7.5, 24.5)
        ax.set_title(name)
        ax.set_xticks((-4, 0, 4))
        ax.set_xlabel("mm")
        ax.tick_params(length=0)
    axes[0].set_ylabel("height above the laser, mm")
    bar = f.colorbar(m, ax=axes, orientation="horizontal", shrink=0.6, aspect=32, pad=0.09)
    bar.set_label("calculated air speed, m/s")
    bar.outline.set_visible(False)
    save(f, "images/airflow.png")


def near(cut, wide, path, top):
    """One instrument: the jet close to the laser, and the speed across it."""
    f, (a, b) = plt.subplots(1, 2, figsize=(9.2, 5.2), width_ratios=(1, 1.25))
    c = Cut(cut)
    m = c.draw(a, top)
    laser(a, 2.95, x=2.9)
    a.set_xlim(-3, 3)
    a.set_ylim(-4, 5.5)
    a.set_xlabel("mm")
    a.set_ylabel("height above the laser, mm")
    a.set_title("Air speed, cut through the jet")
    bar = f.colorbar(m, ax=a, shrink=0.85, pad=0.04)
    bar.set_label("calculated, m/s")
    bar.outline.set_visible(False)
    b.axvspan(-wide / 2, wide / 2, color="#ececec", lw=0)
    b.text(0, 0.04 * top, "sample", ha="center", color=INK, fontsize=12)
    i = np.argmin(abs(c.z))
    ok = ~c.solid[i]
    b.plot(c.h[ok], -c.w[i][ok], color="#257de0")
    b.set_xlim(-2, 2)
    b.set_ylim(0, top)
    b.grid(color=GRID, lw=0.8)
    b.set_axisbelow(True)
    b.set_xlabel("distance from the middle, mm")
    b.set_ylabel("calculated velocity, m/s")
    b.set_title("Velocity profile at the laser")
    f.tight_layout(w_pad=2)
    save(f, path)


def wind():
    f, (a, b) = plt.subplots(1, 2, figsize=(9.2, 4.3), width_ratios=(1.15, 1))
    c = Cut("wind")
    m = c.draw(a, 2.3)
    for z in (0.25, 0.5, 1, 1.5, 2, 3, 4.5, 6.5, 9):
        a.plot(*c.path(-14.8, z), color=INK, lw=0.8)
    a.set_xlim(-15, 15)
    a.set_ylim(-7, 11)
    a.set_xlabel("mm")
    a.set_ylabel("height above the cover, mm")
    a.set_title("Funnel in a 2 m/s wind")
    bar = f.colorbar(m, ax=a, orientation="horizontal", pad=0.24, shrink=0.8)
    bar.set_label("calculated air speed, m/s")
    bar.outline.set_visible(False)
    curves(b, "Light", (("0.5", "0.5 m/s", "#84b9f3"), ("1", "1 m/s", "#257de0"), ("2", "2 m/s", "#0f4a96")), (1, 3, 5, 10))
    f.tight_layout(w_pad=2)
    save(f, "light/images/inlet-in-wind.png")


def curves(ax, name, lines, ticks, still=False):
    data = json.loads((HERE / "data/inlet.json").read_text())
    todo = [("still air", data["still air to the laser"][name], "#84b9f3")] if still else []
    todo += [(label, data["into the inlet in wind"][name][w], colour) for w, label, colour in lines]
    for label, points, colour in todo:
        x, y = np.array([(float(k), v) for k, v in points.items()]).T
        ax.plot(x, y, color=colour, marker="o", ms=6, mec="white", mew=1.2, label=label)
    sizes(ax, ticks, ticks[0] * 0.85, ticks[-1] * 1.2)
    ax.set_ylim(0, 108)
    ax.set_yticks(range(0, 101, 20))
    ax.grid(axis="y", color=GRID, lw=0.8)
    ax.set_axisbelow(True)
    ax.legend(frameon=False, loc="lower left", fontsize=12, handlelength=1.6)
    ax.set_xlabel("aerodynamic diameter, µm")
    ax.set_ylabel("calculated efficiency, %")
    ax.set_title("Inlet efficiency")


def micro_inlet():
    f, ax = plt.subplots(figsize=(7.2, 4.3))
    curves(ax, "Micro", (("0.5", "wind of 0.5 m/s", "#257de0"), ("2", "wind of 2 m/s", "#0f4a96")), (1, 3, 5, 10, 20, 50), still=True)
    f.tight_layout()
    save(f, "micro/images/inlet.png")


def air():
    airflow()
    near("nano_near", 0.62, "nano/images/airflow.png", 2.7)
    near("micro_near", 0.64, "micro/images/airflow.png", 4.7)
    near("light_near", 0.76, "light/images/airflow.png", 2.6)
    wind()
    micro_inlet()


# ---- strength -------------------------------------------------------------------------------------
def strength(folders):
    f, axes = plt.subplots(1, 2, figsize=(9.2, 4.2))
    for ax, folder, title in zip(axes, folders, ("Light", "Micro")):
        im = plt.imread(sorted(pathlib.Path(folder).rglob("load-thumb-50-n-on-the-top.png"))[0])[..., :3].copy()
        im[:44, :720] = 1                                  # the test's own title
        rows, cols = (np.flatnonzero((im.min(2) < 0.98).any(k)) for k in (1, 0))
        im = im[rows[0]:rows[-1] + 1, cols[0]:cols[-1] + 1]
        ax.imshow(im, interpolation="lanczos")
        ax.set_title(title)
        ax.axis("off")
    rgb = np.array([(70, 110, 200), (235, 215, 90), (205, 40, 30)]) / 255 * 0.95          # as mechanical.py paints them
    m = plt.cm.ScalarMappable(plt.Normalize(0, 12.5), LinearSegmentedColormap.from_list("stress", rgb))
    bar = f.colorbar(m, ax=axes, orientation="horizontal", shrink=0.6, aspect=32, pad=0.04, ticks=(0, 2.5, 5, 7.5, 10, 12.5))
    bar.set_label("calculated stress, MPa. The scale ends at half the plastic's strength")
    bar.outline.set_visible(False)
    save(f, "images/strength.png")


if __name__ == "__main__":
    what = sys.argv[1] if len(sys.argv) > 1 else ""
    if what == "size":
        response()
        angles()
        counting()
    elif what == "air":
        air()
    elif what == "strength" and len(sys.argv) == 4:
        strength(sys.argv[2:])
    else:
        raise SystemExit(__doc__)
