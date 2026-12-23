"""What the mechanical checks need to know about the way OpenOPC Nano is fixed to the host's wall."""
import numpy as np

STEP_FILE = "nano/cad/mounting.step"
SKIP = []
THREADS = ("screw", "insert", "nut")
X, Y, Z = np.eye(3)
WALL_SCREWS = ["Wall screw M3", "Wall screw M3 #2"]
BRACKET_SCREWS = ["Countersunk screw M2 #5", "Countersunk screw M2 #6", "Countersunk screw M2 #7", "Countersunk screw M2 #8"]

# In the reverse of fitting it. The four other M2 screws and the lid belong to the closed module, which stays closed.
STEPS = [
    ("cable plug", ["Cable plug GHR-08V-S"], [(X, 12)], None, []),
    ("wall screws, from outside", WALL_SCREWS, [(Z, 15)], Z, []),
    ("divider", ["Divider, open air"], [(Z, 20)], None, []),
    ("host's wall", ["Your wall"], [(Z, 20)], None, []),
    ("nuts, from below", ["Nut M3", "Nut M3 #2"], [(-Z, 12)], None, []),
    ("bracket screws", BRACKET_SCREWS, [(-Y, 10)], -Y, []),
    ("bracket", ["Wall bracket"], [(-Y, 20)], None, []),
]
KEEP_AFTER = ""

PRINTED = {"Wall bracket": ("FDM", (0, 1, 0)), "Divider, open air": ("FDM", (0, 0, 1))}
FITS = [("Nut M3", "Wall bracket", (X, Y), 0)]

# What the nuts pull on.
NUTS = [((-40.2, -1.4, 22.1), (-34.2, 4.6, 22.8)), ((14, -1.4, 22.1), (20, 4.6, 22.8))]
# Where the ears lean on the wall when the module is pushed sideways.
EDGE = [((-41.9, -7.5, 24.2), (-31.6, -5.4, 24.7)), ((11.4, -7.5, 24.2), (21.7, -5.4, 24.7))]
TOP = [((-30.2, -7.5, 17.8), (-25.8, -4.3, 22.2)), ((5.6, -7.5, 17.8), (10, -4.3, 22.2))]
LOW = [((-30.2, -7.5, -8.4), (-25.8, -4.3, -4)), ((5.6, -7.5, -8.4), (10, -4.3, -4))]
LOADS = [
    dict(name="Module pulled away from the wall, 50 N", part="Wall bracket", grid=0.4, held=NUTS, push=[(b, (0, 0, -12.5)) for b in TOP + LOW], limit=1.0, look=(0.4, 1, -0.4)),
    dict(name="Thumb, 50 N sideways on the lid", part="Wall bracket", grid=0.4, held=NUTS + EDGE, push=[(b, (0, -12.5, 0)) for b in TOP + LOW], limit=1.0, look=(0.4, 1, -0.4)),
    dict(name="Cable pulled, 30 N", part="Wall bracket", grid=0.4, held=NUTS, push=[(b, (7.5, 0, 0)) for b in TOP + LOW], limit=1.0, look=(0.4, 1, -0.4)),
]
LOAD_NOTES = ["The bracket is held only where its two nuts sit, and for the sideways push also where its ears lean on the wall", "The module pushes on the bracket at its four screws, a quarter of the load on each"]
