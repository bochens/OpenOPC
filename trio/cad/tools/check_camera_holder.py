"""Does the camera holder fit where the optics block sits, does it stop every beam, and does the switch gauge fit beside both switches?

    python check_camera_holder.py

Writes results/camera_holder.txt.
"""
import re

import manifold3d as m3
import numpy as np
import trimesh

import model

# everything that comes out together with the optics block
OUT = re.compile(r"(block|nozzle|needle|inlet_tube|collar_seal|oring|outlet|trap|front(?!_)|rear|gap|glue(?!_sheet)|press|tube(?!_flow)|sensor|wide|violet_filter"
                 r"|focus_(lens|washers|tape)|seal_|monitor|barb_chamber|barb[123]|arm_seal|cable_(s(?!w)|bias|monitor)|hose_(sheath|jet|pump_in)|lens_spacer|cap_screw)")
AIM, LEAN, HALF = 1.25, 0.025, 1.0       # travel of the aiming screws at the crossing (mm), their tilt (rad), half width of a beam (mm)


def holder():
    from assembly import load, solids
    from solid import mesh, TOL
    path = model.HERE / "camera_holder/camera_holder_assembly.step"
    return {p.name: [mesh(s, TOL) for s in (solids(p.shape) or [p.shape])] for p in load(path)}


def fit(tool, solids):
    stay = {n: s for n, s in solids.items() if not OUT.match(n)}
    clashes, near = [], []
    for name, body in tool.items():
        part = m3.Manifold.batch_boolean([model.to_manifold(v, t) for v, t in body], m3.OpType.Add)
        b = model.box(part)
        for other, s in stay.items():
            c = model.box(s)
            if (b[:3] - 1 > c[3:]).any() or (c[:3] - 1 > b[3:]).any():
                continue
            shared = (part ^ s).volume()
            if shared > 0.02:
                clashes.append(f"{name} / {other} share {shared:.2f} mm3")
            else:
                near.append((round(part.min_gap(s, 1.0), 2), name, other))
    return len(stay), clashes, sorted(near)


def beams(tool, count=20000):
    """straight rays with the aiming screws anywhere in their travel: which part does each ray meet first, and which others lie behind it?"""
    names = [n for n in tool if "wire" not in n.lower()]
    meshes = [trimesh.Trimesh(np.concatenate([v[t].reshape(-1, 3) for v, t in tool[n]]), np.arange(sum(3 * len(t) for _, t in tool[n])).reshape(-1, 3), process=False) for n in names]
    owner = np.repeat(np.arange(len(names)), [len(m.faces) for m in meshes])
    rng = np.random.default_rng(1)
    lean = rng.uniform(-LEAN, LEAN, (count, 2))
    way = np.c_[np.ones(count), lean]
    at = np.c_[np.full(count, -45.0), rng.uniform(-AIM, AIM, (count, 2)) + rng.uniform(-HALF, HALF, (count, 2)) - 45 * lean]
    where, ray, face = trimesh.util.concatenate(meshes).ray.intersects_location(at, way, multiple_hits=True)
    order = np.lexsort((where[:, 0], ray))
    ray, hit = ray[order], owner[face[order]]
    first = hit[np.unique(ray, return_index=True)[1]]
    return {names[k]: (100 * float((first == k).sum()) / count, 100 * len(np.unique(ray[hit == k])) / count) for k in range(len(names)) if (hit == k).any()}


def gauge(solids):
    from solid import read_stl
    body = model.to_manifold(*read_stl(model.HERE / "switch_gauge.stl"))
    height = model.box(body)[5]
    for switch, x, y, half_turn in (("switch_a", -67.9, 18.4, 0), ("switch_b", -100.4, -18.6, 180)):
        for end, over in (("SHUT", 0), ("OPEN", 180)):
            g = body.translate([0, 0, -height / 2]).rotate([over, 0, 0]).translate([0, 0, height / 2]).rotate([0, 0, half_turn]).translate([x, y, 11.01])
            hits = [n for n, s in solids.items() if n.startswith(("top_tray", switch)) and n != switch and (g ^ s).volume() > 0.02]
            yield f"gauge, {end} end at {switch}: {g.min_gap(solids[switch], 5):.2f} mm above the drawn lever, touches {', '.join(hits) or 'nothing else'}"


if __name__ == "__main__":
    solids, tool = model.parts(), holder()
    count, clashes, near = fit(tool, solids)
    lines = [f"{count} parts stay in the box. Clashes: {'; '.join(clashes) or 'none'}", "nearest:", *(f"  {g} mm  {a} / {b}" for g, a, b in near if g < 1), "rays, % that meet it first, % that meet it at all:"]
    lines += [f"  {n}: {a:.1f}, {b:.1f}" for n, (a, b) in beams(tool).items()] + list(gauge(solids))
    (model.HERE / "results/camera_holder.txt").write_text("\n".join(lines) + "\n")
    print(*lines, sep="\n")
