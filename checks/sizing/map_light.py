"""Trace Light's drawn parts once and keep what the photodiode sees, for sizing.py.

    python map_light.py [FILE.step]
"""
import pathlib
import sys

import numpy as np

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import scatter as S  # noqa: E402
from common import places  # noqa: E402
from light_signal import REFLECT, Optics  # noqa: E402

path = sys.argv[1] if len(sys.argv) > 1 else str(HERE.parents[1] / "light/cad/openopc_light.step")
opt, at, dirs = Optics(path), places(0.8), S.sphere(60000)
share = [np.array([0, 1.0, REFLECT])[opt.to_chip(p, dirs)] for p in at]
w1, w2 = S.weights(dirs, share, (0, 0, 1))
np.savez_compressed(HERE / "instruments/light_map.npz", at=at, w1=w1.astype(np.float32), w2=w2.astype(np.float32))
print("collected from all directions: %.1f%%" % (100 * (w1 + w2).sum(1).mean() / 4 / np.pi))
