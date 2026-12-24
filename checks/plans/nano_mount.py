"""What the mechanical checks need to know about the way OpenOPC Nano is fixed in the host."""
import numpy as np

STEP_FILE = "nano/cad/mounting.step"
SKIP = ["Laser light"]
THREADS = ("screw",)
X, Y, Z = np.eye(3)
FLOOR_SCREWS = ["Floor screw M2", "Floor screw M2 #2", "Floor screw M2 #3", "Floor screw M2 #4"]

# In the reverse of fitting it. The module stays closed, so its own parts all stay.
STEPS = [
    ("cable plug", ["Cable plug GHR-08V-S"], [(X, 12)], None, []),
    ("floor screws, from below", FLOOR_SCREWS, [(-Y, 15)], -Y, []),
    ("host's floor and side wall", ["Your equipment"], [(-Y, 2), (Z, 12)], None, []),
]
KEEP_AFTER = ""

PRINTED = {"Base": ("SLA", (0, 1, 0))}
FITS = []

# Where the screws' threads hold: the first 3 mm of each hole, which is what a 3 mm floor leaves of an M2 x 6 screw.
SCREWS = [((x - 1.1, -4.5, z - 1.1), (x + 1.1, -1.4, z + 1.1)) for x in (-28, 7.8) for z in (20, -6.2)]
# The corner posts that carry the lid and the board.
POSTS = [((x - 2.3, 3.4, z - 2.3), (x + 2.3, 3.9, z + 2.3)) for x in (-28, 7.8) for z in (20, -6.2)]
PORT = [((9.9, -2, 2), (11.3, 6, 18))]
LOADS = [
    dict(name="Module pulled off the floor, 50 N", part="Base", grid=0.4, held=SCREWS, push=[(b, (0, 12.5, 0)) for b in POSTS], limit=1.0, look=(0.4, -1, 0.4)),
    dict(name="Module pushed sideways, 50 N", part="Base", grid=0.4, held=SCREWS, push=[(b, (0, 0, -12.5)) for b in POSTS], limit=1.0, look=(0.4, -1, 0.4)),
    dict(name="Cable pulled, 30 N", part="Base", grid=0.4, held=SCREWS, push=[(b, (30, 0, 0)) for b in PORT], limit=1.0, look=(0.4, -1, 0.4)),
]
LOAD_NOTES = ["The base is held only by the first 3 mm of its four screw holes, not by the floor under it"]
