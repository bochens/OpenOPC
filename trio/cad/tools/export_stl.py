"""Write one STL file per part, in the assembly's coordinates. ../../analysis/ray_trace.py and stray_light.py read such a folder.

    python export_stl.py parts_stl
"""
import pathlib
import sys

import numpy as np

import model

out = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "parts_stl")
out.mkdir(parents=True, exist_ok=True)
kind = np.dtype([("normal", "<f4", 3), ("corners", "<f4", (3, 3)), ("extra", "<u2")])
for name, t in model.triangles().items():
    rows = np.zeros(len(t), kind)
    n = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    rows["normal"], rows["corners"] = n / np.maximum(np.linalg.norm(n, axis=1), 1e-12)[:, None], t
    (out / f"{name}.stl").write_bytes(b"OpenOPC Trio".ljust(80) + np.uint32(len(t)).tobytes() + rows.tobytes())
    print(name, len(t))
