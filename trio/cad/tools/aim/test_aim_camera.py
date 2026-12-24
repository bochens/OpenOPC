"""Try the aiming program on made-up pictures: a hand without a dial that is off by 15 % of every turn and by one nudge, screws that answer differently from the first guess, a camera mounted upside down."""
import json, pathlib, shutil, sys, tempfile
import numpy as np
from PIL import Image
import aim_camera as A

def picture(path, y, z, thick, wide, rng, up=1, tilt=0.0, level=180):
    """y to the right and z up in um from the middle of a 1280 x 800 picture"""
    c, r = np.meshgrid(np.arange(1280.), np.arange(800.))
    u = (c - 640) * 3 - y; v = up * (400 - r) * 3 - z
    u, v = u * np.cos(tilt) + v * np.sin(tilt), -u * np.sin(tilt) + v * np.cos(tilt)
    img = 6 + level * np.exp(-2 * (u / (wide / 2)) ** 2 - 2 * (v / (thick / 2)) ** 2) + rng.normal(0, 1.5, c.shape)
    Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).save(path)

def run(seed, up, flip, scale, out):
    rng = np.random.default_rng(seed); d = pathlib.Path(tempfile.mkdtemp())
    true = np.array([[-12.0, 12.0], [12.0, 12.0]]) * scale; true[0] *= flip          # what the screws really do
    true = true @ (np.eye(2) + rng.normal(0, .1, (2, 2)))
    red = np.array([rng.uniform(-150, 150), rng.uniform(-150, 150)])
    picture(d / "red.png", *red, 39, 250, rng, up); A.main(["red", str(d / "red.png")])
    worst = 0; rounds = []
    for laser in ("green", "violet"):
        at = red + np.array([rng.uniform(-400, 400), rng.uniform(-400, 400)]); turned = None
        for k in range(14):
            picture(d / "p.png", *at, A.THIN[laser], 250, rng, up, tilt=rng.normal(0, .01))
            A.main([laser, str(d / "p.png")])
            notes = json.loads((d / "aim_notes.json").read_text()); turned = np.array(notes[laser]["advised"])
            if not turned.any(): break
            at = at + true @ (turned * (1 + rng.normal(0, .15, 2)) + rng.normal(0, 1.0, 2) * (turned != 0))   # a hand without a dial: off by 15 % of the turn and by one nudge (6 degrees)
        err = at - red - np.array([0, A.ABOVE_RED[laser]]); worst = max(worst, float(np.hypot(*err))); rounds.append(k)
        thick = notes[laser]["sheet"]["thickness"]; assert abs(thick - A.THIN[laser]) < 7, (thick, laser)
    out.append((seed, up, flip, scale, rounds, round(worst, 1))); shutil.rmtree(d)
    return worst, max(rounds)

if __name__ == "__main__":
    import io, contextlib
    out = []; res = []
    for seed in range(24):
        with contextlib.redirect_stdout(io.StringIO()):
            res.append(run(seed, up=(1, -1)[seed % 2], flip=(1, -1)[(seed // 2) % 2], scale=(0.7, 1.0, 1.4)[seed % 3], out=out))
    w = max(r[0] for r in res); n = max(r[1] for r in res); m = float(np.mean([r[1] for r in res]))
    for o in out: print(o)
    print(f"worst distance from the goal after aiming {w:.1f} um, most rounds {n}, on average {m:.1f}")
    json.dump(dict(cases=len(res), worst_um=w, most_rounds=n, mean_rounds=m, table=out), open(sys.argv[1] if len(sys.argv) > 1 else "aim_camera_test.json", "w"))
    assert w < 30 and n <= 12, (w, n)
