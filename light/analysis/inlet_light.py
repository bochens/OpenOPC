"""How much laser light can come up the air inlet if a white object sits in the beam.

Calculated, not measured. Random rays leave a small white surface that lies in the beam and
faces straight up, which is the worst direction. They are followed up the nozzle and
the steel tube and the part above it. Walls are treated as perfectly smooth, so each bounce follows the Fresnel
law. Real walls are rougher and let less light through. Needs numpy.
"""
import numpy as np

POWER = 120.0   # mW, pessimistic for an ML101J25 (100 mW absolute maximum)
FAULT = 160.0   # mW, estimate for the worst single fault on main board r6
# Inlet from bottom to top: (start, end, radius at start, radius at end, wall), in mm above the beam.
NOZZLE = [(2.5, 12, 0.85, 0.85, "plastic"), (12, 24, 0.85, 3.4, "plastic")]
INLETS = {
    "short steel tube and funnel": NOZZLE + [(24, 41.6, 0.875, 0.875, "steel"), (41.6, 45.8, 0.875, 3.9, "plastic")],
    "short steel tube and hose fitting, with no hose on it": NOZZLE + [
        (24, 41.4, 0.875, 0.875, "steel"), (41.4, 44.5, 0.875, 0.875, "plastic"),
        (44.5, 51.5, 0.875, 2.465, "plastic"), (51.5, 75.5, 2.465, 2.465, "steel")],
    "short steel tube alone, with neither part fitted": NOZZLE + [(24, 41.4, 0.875, 0.875, "steel")],
}
INDEX = {"plastic": 1.55, "steel": 2.9 + 4.0j}   # refractive index near 658 nm, rough values


def reflected(cosine, index):
    """Share of unpolarised light that a smooth surface reflects."""
    inside = np.sqrt(1 - (1 - cosine**2) / index**2)
    s = (cosine - index * inside) / (cosine + index * inside)
    p = (inside - index * cosine) / (inside + index * cosine)
    return (abs(s)**2 + abs(p)**2) / 2


def escaping(inlet, black=False, n=3_000_000, seed=2):
    """Share of the scattered light that leaves the top. With black=True, walls reflect nothing."""
    rng = np.random.default_rng(seed)
    u, turn = rng.random(n), 2 * np.pi * rng.random(n)
    d = np.column_stack([np.sqrt(u) * np.cos(turn), np.sqrt(u) * np.sin(turn), np.sqrt(1 - u)])
    p = np.column_stack([(rng.random(n) - 0.5) * 0.8, (rng.random(n) - 0.5) * 0.1, np.zeros(n)])
    low, high, r_low, r_high = np.array([piece[:4] for piece in inlet], float).T
    slope = (r_high - r_low) / (high - low)
    index = [INDEX[piece[4]] for piece in inlet]
    up = d[:, 2] > 0.02
    d, p = d[up], p[up]
    p = p + d * (low[0] / d[:, 2])[:, None]
    inside = np.hypot(p[:, 0], p[:, 1]) < r_low[0]
    d, p = d[inside], p[inside]
    weight, piece, total = np.ones(len(p)), np.zeros(len(p), int), 0.0
    for _ in range(400):
        if not len(p):
            break
        m, r = slope[piece], r_low[piece] + slope[piece] * (p[:, 2] - low[piece])
        a = d[:, 0]**2 + d[:, 1]**2 - (m * d[:, 2])**2
        a = np.where(abs(a) < 1e-12, 1e-12, a)
        b = p[:, 0] * d[:, 0] + p[:, 1] * d[:, 1] - r * m * d[:, 2]
        root = np.sqrt(np.clip(b**2 - a * (p[:, 0]**2 + p[:, 1]**2 - r**2), 0, None))
        t = np.stack([(-b - root) / a, (-b + root) / a])
        to_wall = np.where(t > 1e-7, t, np.inf).min(0)
        rising = d[:, 2] > 0
        climb = np.where(d[:, 2] == 0, 1e-9, d[:, 2])
        to_end = np.maximum((np.where(rising, high[piece], low[piece]) - p[:, 2]) / climb, 1e-9)
        ends = to_end <= to_wall
        p = p + d * np.minimum(to_end, to_wall)[:, None]
        # A wall reflects part of the light. The rest is absorbed.
        normal = np.column_stack([-p[:, 0], -p[:, 1], np.hypot(p[:, 0], p[:, 1]) * m])
        normal /= np.linalg.norm(normal, axis=1)[:, None]
        cosine = (d * normal).sum(1)
        for k, value in enumerate(index):
            here = ~ends & (piece == k)
            weight[here] *= 0 if black else reflected(np.clip(abs(cosine[here]), 0, 1), value)
        d = np.where(ends[:, None], d, d - 2 * cosine[:, None] * normal)
        # At the top of a piece, light passes on only if it fits into the next piece.
        piece = np.where(ends, piece + np.where(rising, 1, -1), piece)
        out = piece >= len(inlet)
        total += weight[out].sum()
        next_radius = r_low[np.clip(piece, 0, len(inlet) - 1)]
        blocked = ends & rising & ~out & (np.hypot(p[:, 0], p[:, 1]) > next_radius + 1e-6)
        keep = ~out & (piece >= 0) & ~blocked & (weight > 1e-6)
        p, d, weight, piece = p[keep], d[keep], weight[keep], piece[keep]
    return total / n


if __name__ == "__main__":
    print("White object in the beam, light out of the top of the inlet")
    for inlet, pieces in INLETS.items():
        print(f"  {inlet}")
        for name, black in (("straight up only", True), ("with bounces off smooth walls", False)):
            share = escaping(pieces, black)
            print(f"    {name}: {POWER * share:.2f} mW, or {FAULT * share:.2f} mW with the worst board fault")
