"""What the mechanical checks need to know about OpenOPC Nano."""
import numpy as np

STEP_FILE = "nano/cad/openopc_nano.step"
SKIP = ["Laser light"]
THREADS = ("screw", "insert", "nut")
X, Y, Z = np.eye(3)
SCREWS = ["Countersunk screw M2", "Countersunk screw M2 #2", "Countersunk screw M2 #3", "Countersunk screw M2 #4"]

# In the reverse of building it. The board carries its switches, the connector and the photodiode.
STEPS = [
    ("lid screws", SCREWS, [(Y, 12)], Y, []),
    ("foam seal", ["Foam seal"], [(Z, 10)], None, []),
    ("lid", ["Lid"], [(Y, 20)], None, []),
    ("circuit board", ["Circuit board", "Board switch", "Board switch 2", "Host connector", "Photodiode BPW34S"], [(Y, 20)], None, []),
    ("light path cover", ["Light path cover"], [(Y, 20)], None, []),
    ("fan and its foam", ["Fan", "Fan foam"], [(Y, 20)], None, []),
    ("laser in its holder", ["Laser in its holder"], [(Y, 20)], None, []),
    ("glass rod", ["Glass rod"], [(Y, 20)], None, []),
    ("nozzle", ["Brass nozzle, 0.6 mm"], [(Y, 20)], None, []),
]
KEEP_AFTER = ""

PRINTED = {"Base": ("SLA", (0, 1, 0)), "Lid": ("SLA", (0, -1, 0)), "Light path cover": ("SLA", (0, -1, 0))}
FITS = [
    ("Laser in its holder", "Base", (X, Z), 0.05), ("Glass rod", "Base", (X, Z), 0.1), ("Brass nozzle, 0.6 mm", "Base", (X, Z), 0.05),
    ("Fan", "Base", (X, Z), 0.2), ("Light path cover", "Base", (X, Z), 0), ("Circuit board", "Base", (X, Z), 0.15), ("Lid", "Base", (X, Z), 0),
]
