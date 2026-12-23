"""Pictures of parts straight from the triangles that the checks use."""
import numpy as np
from embreex import rtcore_scene as rtcs
from embreex.mesh_construction import TriangleMesh
from PIL import Image, ImageDraw, ImageFont

GREY, DARK, RED, BLUE, GREEN, GOLD = "#a9b0b8", "#59616b", "#e03131", "#3b82f6", "#2f9e44", "#d9a400"


def arrays(m):
    """Vertices and triangles of a manifold3d solid."""
    k = m.to_mesh()
    return np.asarray(k.vert_properties)[:, :3].astype(float), np.asarray(k.tri_verts).astype(int)


def draw(things, path, look=(-1, 1, -0.7), at=None, span=None, size=(1200, 800), marks=(), title="", clip=None):
    """things: [(solid, colour)]. look: the way the camera points. marks: [(point, text)].
    clip: (axis, value, side) hides everything where side * coordinate > side * value."""
    vs, ts, cs, n = [], [], [], 0
    for m, c in things:
        if clip:
            axis, value, side = clip
            normal = [0.0, 0, 0]
            normal[axis] = -side
            m = m.trim_by_plane(normal, -side * value)
        v, t = m if isinstance(m, tuple) else arrays(m)
        if not len(t):
            continue
        vs.append(v)
        ts.append(t + n)
        cs.append(np.tile([int(c[i:i + 2], 16) for i in (1, 3, 5)], (len(t), 1)) if isinstance(c, str) else c(v[t].mean(1)))
        n += len(v)
    v, t, c = np.vstack(vs), np.vstack(ts), np.vstack(cs).astype(float)
    look = np.asarray(look, float) / np.linalg.norm(look)
    right = np.cross(look, [0, 0, 1.0]) if abs(look[2]) < 0.95 else np.array([1.0, 0, 0])
    right /= np.linalg.norm(right)
    up = np.cross(right, look)
    mid = (v.min(0) + v.max(0)) / 2 if at is None else np.asarray(at, float)
    if span is None:
        span = 1.08 * max(np.ptp(v @ right), np.ptp(v @ up) * size[0] / size[1])
    w, h = (2 * k for k in size)                     # drawn twice as large, then shrunk
    px = span / w
    gx, gy = np.meshgrid((np.arange(w) - w / 2 + 0.5) * px, (h / 2 - np.arange(h) - 0.5) * px)
    far = np.linalg.norm(np.ptp(v, axis=0)) + np.linalg.norm(mid - (v.min(0) + v.max(0)) / 2) + 10
    o = mid - look * far + gx.reshape(-1, 1) * right + gy.reshape(-1, 1) * up
    scene = rtcs.EmbreeScene()
    TriangleMesh(scene, v.astype(np.float32), t.astype(np.int32))
    out = scene.run(o.astype(np.float32), np.tile(look, (len(o), 1)).astype(np.float32), query="INTERSECT", output=True)
    tri = np.where(out["geomID"] >= 0, out["primID"], -1).astype(int)
    a = v[t]
    nrm = np.cross(a[:, 1] - a[:, 0], a[:, 2] - a[:, 0])
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1), 1e-30)[:, None]
    light = -look * 0.6 + up * 0.7 - right * 0.4
    light /= np.linalg.norm(light)
    shade = 0.35 + 0.65 * np.abs(nrm @ light)
    img = np.full((w * h, 3), 255.0)
    hit = tri >= 0
    img[hit] = c[tri[hit]] * shade[tri[hit]][:, None]
    depth = np.where(hit, out["tfar"], far * 3).reshape(h, w)
    edge = np.zeros((h, w), bool)
    edge[1:] |= np.abs(np.diff(depth, axis=0)) > max(0.6, 4 * px)
    edge[:, 1:] |= np.abs(np.diff(depth, axis=1)) > max(0.6, 4 * px)
    img = img.reshape(h, w, 3)
    img[edge] *= 0.35
    im = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).resize(size, Image.BOX)
    d = ImageDraw.Draw(im)
    font = ImageFont.load_default(20)
    k = size[0] / span
    for p, text in marks:
        r = np.asarray(p, float) - mid
        x, y = size[0] / 2 + r @ right * k, size[1] / 2 - r @ up * k
        d.ellipse([x - 22, y - 22, x + 22, y + 22], outline=RED, width=4)
        box = d.textbbox((0, 0), text, font=font)
        tx = min(max(x + 30, 8), size[0] - box[2] - 12)
        ty = min(max(y - 40, 44), size[1] - 34)
        d.rectangle([tx - 5, ty - 3, tx + box[2] + 5, ty + box[3] + 5], fill="white", outline=RED)
        d.text((tx, ty), text, fill="#111111", font=font)
    if title:
        d.text((14, 10), title, fill="#111111", font=ImageFont.load_default(24))
    im.save(path)


def save_stl(solids, path):
    """One or more solids as a binary STL in the assembly's coordinates, mm."""
    a = np.concatenate([v[t] for v, t in map(arrays, solids if isinstance(solids, list) else [solids])]).astype("<f4")
    n = np.cross(a[:, 1] - a[:, 0], a[:, 2] - a[:, 0])
    n /= np.maximum(np.linalg.norm(n, axis=1), 1e-30)[:, None]
    rec = np.zeros(len(a), dtype=[("n", "<f4", 3), ("v", "<f4", (3, 3)), ("a", "<u2")])
    rec["n"], rec["v"] = n, a
    with open(path, "wb") as f:
        f.write(b"openopc check".ljust(80, b" ") + np.uint32(len(a)).tobytes() + rec.tobytes())
