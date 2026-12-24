"""What the mechanical checks need to know about OpenOPC Nano."""
import numpy as np

STEP_FILE = "nano/cad/openopc_nano.step"
SKIP = ["Laser light"]
THREADS = ("screw", "insert", "nut")
X, Y, Z = np.eye(3)
SCREWS = ["Countersunk screw M2", "Countersunk screw M2 #2", "Countersunk screw M2 #3", "Countersunk screw M2 #4"]

# In the reverse of building it. The board, as KiCad exports it, carries its switches, the connector and the photodiode.
STEPS = [
    ("lid screws", SCREWS, [(Y, 12)], Y, []),
    ("foam seal", ["Foam seal"], [(Z, 10)], None, []),
    ("lid", ["Lid"], [(Y, 20)], None, []),
    ("circuit board", ["pcb"], [(Y, 20)], None, []),
    ("light path cover, with its foam and silicone", ["Light path cover", "Silicone sealant under the light path cover", "Photodiode foam"], [(Y, 20)], None, []),
    ("black plate in the light trap", ["Black trap plate"], [(Y, 20)], None, []),
    ("fan, with its tape, wires, foam and silicone", ["Fan", "Black tape on the fan", "Wires of the fan", "Fan foam", "Silicone sealant around the fan"], [(Y, 20)], None, []),
    ("laser in its holder", ["Laser in its holder"], [(Y, 20)], None, []),
    ("glass rod, with the silicone around it", ["Glass rod", "Silicone sealant around the glass rod"], [(Y, 20)], None, []),
    ("nozzle, with the silicone behind it", ["Brass nozzle, 0.6 mm", "Silicone sealant behind the nozzle"], [(Y, 20)], None, []),
]
KEEP_AFTER = ""

PRINTED = {"Base": ("SLA", (0, 1, 0)), "Lid": ("SLA", (0, -1, 0)), "Light path cover": ("SLA", (0, -1, 0))}
FITS = [
    ("Laser in its holder", "Base", (X, Z), 0.05), ("Glass rod", "Base", (X, Z), 0.1), ("Brass nozzle, 0.6 mm", "Base", (X, Z), 0.05),
    ("Fan", "Base", (X, Z), 0.2), ("Light path cover", "Base", (X, Z), 0), ("pcb", "Base", (X, Z), 0.15), ("Lid", "Base", (X, Z), 0),
]

# The lid stands on the board with four corner rings and five pegs. The same thumb as for the other instruments, 50 N.
PEGS = [((-31, 4.7, -9.5), (11, 4.9, 23))]
RIM = [((-32, 7.4, -10), (12, 7.7, 24))]
LOADS = [
    dict(name="Thumb, 50 N on the middle of the lid", part="Lid", grid=0.4, held=PEGS, push=[(((-15, 7.4, 2), (-5, 7.7, 12)), (0, -50, 0))], limit=1.0, look=(0.3, -1, 0.4)),
    dict(name="Thumb, 50 N on the lid over the fan", part="Lid", grid=0.4, held=PEGS, push=[(((-22, 7.4, 8), (-12, 7.7, 18)), (0, -50, 0))], limit=1.0, look=(0.3, -1, 0.4)),
    dict(name="Thumb, 50 N on the floor under the fan", part="Base", grid=0.3, held=RIM, push=[(((-22, -4.5, 8), (-12, -4.3, 18)), (0, 50, 0))], limit=1.0, look=(0.3, 1, 0.4)),
]
LOAD_NOTES = ["Where a peg meets the lid, the sharp inner corner makes the calculated stress grow with finer cubes. Read those two as rough",
              "The thumb presses on 10 x 10 mm", "The whole module weighs about 20 g, so a 10 cm fall pushes with about 20 N, less than the thumb"]

# For shaking.py. Materials by name, first match wins.
MATERIALS = [("Laser light|Foam seal|Photodiode foam|Wires|tape", "skip"), ("foam", "foam"), ("Silicone", "silicone"), ("Glass rod|trap plate", "glass"), ("insert|screw", "steel"),
             ("Brass|Laser in", "brass"), ("pcb|switch|Photodiode", "board"), ("Fan", "plastic"), (".*", "resin")]
