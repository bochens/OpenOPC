"""What the mechanical checks need to know about the way OpenOPC Nano is fixed to the host's wall."""
import numpy as np

STEP_FILE = "nano/cad/mounting.step"
SKIP = []
THREADS = ("screw", "nut")
X, Y, Z = np.eye(3)
WALL_SCREWS = ["Wall screw M3", "Wall screw M3 #2"]

# In the reverse of fitting it. The lid and its four screws belong to the closed module, which stays closed.
STEPS = [
    ("cable plug", ["Cable plug GHR-08V-S"], [(X, 12)], None, []),
    ("wall screws, from outside", WALL_SCREWS, [(Z, 15)], Z, []),
    ("host's wall", ["Your wall"], [(Z, 20)], None, []),
    ("nuts, from below", ["Nut M3", "Nut M3 #2"], [(-Z, 12)], None, []),
]
KEEP_AFTER = ""

PRINTED = {"Base": ("SLA", (0, 1, 0))}
FITS = [("Nut M3", "Base", (X, Y), 0)]

# What the nuts pull on.
NUTS = [((-38.8, -1.4, 22.1), (-32.4, 4.6, 22.8)), ((12.2, -1.4, 22.1), (18.6, 4.6, 22.8))]
# Where the ears lean on the wall when the module is pushed sideways.
EDGE = [((-40.3, -4.5, 24.2), (-30.5, -2.4, 24.7)), ((10.3, -4.5, 24.2), (20.1, -2.4, 24.7))]
# The corner posts that carry the lid and the board.
POSTS = [((x - 2.3, 3.4, z - 2.3), (x + 2.3, 3.9, z + 2.3)) for x in (-28, 7.8) for z in (20, -6.2)]
PORT = [((9.9, -2, 2), (11.3, 6, 18))]
LOADS = [
    dict(name="Module pulled away from the wall, 50 N", part="Base", grid=0.4, held=NUTS, push=[(b, (0, 0, -12.5)) for b in POSTS], limit=1.0, look=(0.4, 1, -0.4)),
    dict(name="Thumb, 50 N sideways on the lid", part="Base", grid=0.4, held=NUTS + EDGE, push=[(b, (0, -12.5, 0)) for b in POSTS], limit=1.0, look=(0.4, 1, -0.4)),
    dict(name="Cable pulled, 30 N", part="Base", grid=0.4, held=NUTS, push=[(b, (30, 0, 0)) for b in PORT], limit=1.0, look=(0.4, 1, -0.4)),
]
LOAD_NOTES = ["The base is held only where its two nuts sit, and for the sideways push also where its ears lean on the wall"]
