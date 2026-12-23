"""Find parts that occupy the same space, and the narrowest gaps, in an assembly STEP file.

    python overlaps.py FILE.step [--skip NAME ...] [--gap 0.3]

Prints every pair whose shared volume is over 0.05 mm3, and with --gap every pair closer
than that. Curved faces are off by up to 0.01 mm, so a drawn gap of zero can show as a
sliver. Drawn light beams should be skipped.
"""
import argparse
import itertools

import manifold3d as m3

from solid import manifolds


def boxes_near(a, b, gap=0.0):
    x, y = a.bounding_box(), b.bounding_box()
    return all(x[i] - gap <= y[i + 3] and y[i] - gap <= x[i + 3] for i in range(3))


def check(parts, gap=0.0, least=0.05):
    """(overlaps, gaps): lists of (value, name, name, bounding box of the overlap)."""
    hit, close = [], []
    for (na, a), (nb, b) in itertools.combinations(parts.items(), 2):
        if not boxes_near(a, b, gap):
            continue
        c = a ^ b
        v = c.volume()
        if v > least:
            hit.append((v, na, nb, c.bounding_box()))
        elif gap:
            d = a.min_gap(b, gap)
            if d < gap:
                close.append((d, na, nb, None))
    return sorted(hit, key=lambda r: -r[0]), sorted(close, key=lambda r: r[0])


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("step")
    ap.add_argument("--skip", nargs="*", default=["Laser light"])
    ap.add_argument("--gap", type=float, default=0.0)
    o = ap.parse_args()
    parts, bad = manifolds(o.step)
    print(f"{len(parts)} parts")
    for name, wrong, total in bad:
        print(f"NOT CLOSED  {name}: {wrong} of {total} solids")
    hit, close = check({n: p for n, p in parts.items() if n not in o.skip}, o.gap)
    for v, a, b, box in hit:
        size = " x ".join(f"{box[i + 3] - box[i]:.2f}" for i in range(3))
        mid = ", ".join(f"{(box[i + 3] + box[i]) / 2:.1f}" for i in range(3))
        print(f"OVERLAP {v:9.2f} mm3  {a} / {b}   {size} at ({mid})")
    for d, a, b, _ in close:
        print(f"gap     {d:9.3f} mm   {a} / {b}")
