"""What the mechanical checks need to know about OpenOPC Micro, the version with one curved mirror."""
import numpy as np

STEP_FILE = "micro/cad/openopc_micro.step"
SKIP = []
THREADS = ("screw", "insert")
GIVE = ("gasket", "seal", "Foam", "Silicone", "pad", "Pad", "Clean air filter")      # soft parts that are meant to be squeezed
S, L, N, T = "Socket head screw", "Low head screw", "Nylon set screw", "Threaded insert"
X, Y, Z = np.eye(3)


def n(name, k):
    return name if k == 1 else f"{name} #{k}"


SOFT = ["Laser cable", "Sensor cable", "Laser monitor cable", "Fan cable"]
MAIN = ["Main board", *[f"Main board {k}" for k in ("capacitors", "chips and resistors", "sockets", "USB socket, card socket and clock battery", "jumper")]]
SENSOR = ["Detector board", *[f"Detector board {k}" for k in ("capacitors", "chips and resistors", "socket", "photodiode")]]
MIRROR = ["Mirror lid", "Foam ring behind the mirror", "Curved mirror, 25 mm", n(L, 1), n(L, 2)]
LASER = ["Laser holder with diode and lens", "Laser sleeve", "Focus wheel"]
TRAP = ["Beam trap", "Metal plate in the trap", "Black glass", "Switch pad on the trap"]
FAN = ["Blower, 5 V", "Fan gasket", "Fan outlet seal"]
DUCT = ["Catch cup and fan duct", "Silicone bead"]
BLOCK = ["Optics block", *MIRROR, *LASER, *TRAP, *FAN, *DUCT, "Inlet slot", "Clean air filter", "Filter cap", "Laser monitor photodiode",
         "Silicone over the laser monitor", "Cylindrical lens, 40 mm", "Spring", "Spring cap", *SENSOR, "Photodiode gasket",
         *[n(S, k) for k in range(1, 7)], *[n(N, k) for k in (1, 2, 3)]]

# In the reverse of building it: (what, parts that move together, [(direction, mm), ...], driver direction or None, parts it may cut)
STEPS = [
    ("cover screw, front", ["Countersunk screw"], [(-Y, 30)], -Y, [n(T, 1)]),
    ("cover screws, back", ["Countersunk screw #2", "Countersunk screw #3"], [(Y, 30)], Y, [n(T, 2), n(T, 3)]),
    ("cover, with its plate and pads", ["Cover", "Metal plate on the cover", "Switch pads in the cover"], [(Z, 60)], None, []),
    ("memory card, pulled out of its socket", ["Memory card"], [(-Y, 40)], None, []),
    ("main board screws", [n(L, k) for k in (3, 4, 5, 6, 7)], [(Z, 30)], Z, ["Optics block", "Base"]),
    ("main board with its switches and pad", [*MAIN, "Cover switch", "Cover switch #2", "Trap switch", "Pad under the board"], [(Z, 60)], None, []),
    ("block screws, from below", [n(L, k) for k in (8, 9, 10)], [(-Z, 30)], -Z, ["Optics block"]),
    ("optics block and what is on it", BLOCK, [(Z, 70)], None, []),
    ("fan with its seals", FAN, [(-Y, 40)], None, []),
    ("catch cup and duct", DUCT, [(-Z, 40)], None, []),
    ("sensor board screws", [n(S, k) for k in (3, 4, 5, 6)], [(Y, 30)], Y, ["Optics block"]),
    ("sensor board and gasket", [*SENSOR, "Photodiode gasket"], [(Y, 30)], None, []),
    ("inlet screws", [n(S, 1), n(S, 2)], [(Z, 30)], Z, ["Optics block"]),
    ("inlet slot", ["Inlet slot"], [(Z, 40)], None, []),
    ("mirror lid screws", [n(L, 1), n(L, 2)], [(-Y, 30)], -Y, ["Optics block"]),
    ("mirror lid and foam", ["Mirror lid", "Foam ring behind the mirror"], [(-Y, 30)], None, []),
    ("curved mirror", ["Curved mirror, 25 mm"], [(-Y, 30)], None, []),
    ("beam trap", TRAP, [(X, 40)], None, []),
    ("laser monitor and its silicone", ["Silicone over the laser monitor", "Laser monitor photodiode"], [(Z, 30)], None, []),
    ("filter and cap", ["Filter cap", "Clean air filter"], [(Z, 30)], None, []),
    ("laser screws, side", [n(N, 1), n(N, 2)], [(Y, 30)], Y, ["Optics block"]),
    ("laser screw, top", [n(N, 3)], [(Z, 30)], Z, ["Optics block"]),
    ("laser with sleeve and focus wheel", LASER, [(-X, 60)], None, ["Spring", "Spring cap"]),      # the sprung cap gives way by 0.4 mm
    ("spring and its cap", ["Spring", "Spring cap"], [((0.5 * Y + 0.86603 * Z), 6), (-X, 30)], None, []),
    ("cylindrical lens", ["Cylindrical lens, 40 mm"], [(-X, 60)], None, []),
]
KEEP_AFTER = "optics block and what is on it"

# printed parts: how they are made, and which way is up on the printer
PRINTED = {
    "Optics block": ("FDM", (0, 0, 1)), "Base": ("FDM", (0, 0, 1)), "Cover": ("FDM", (0, 0, -1)), "Mirror lid": ("FDM", (0, 1, 0)),
    "Beam trap": ("FDM", (-1, 0, 0)), "Laser sleeve": ("FDM", (1, 0, 0)), "Focus wheel": ("SLA", (1, 0, 0)), "Spring cap": ("FDM", (0, 0.5, 0.86603)),
    "Filter cap": ("FDM", (0, 0, -1)), "Inlet slot": ("SLA", (0, 0, 1)), "Catch cup and fan duct": ("SLA", (0, 0, 1)),
}

# (inner, outer, sideways directions to push it, maker's tolerance on the inner part's width, first move off its seat)
FITS = [
    ("Laser sleeve", "Optics block", (Y, Z), 0), ("Laser holder with diode and lens", "Laser sleeve", (Y, Z), 0.05), ("Beam trap", "Optics block", (Y, Z), 0),
    ("Cylindrical lens, 40 mm", "Optics block", (Y, Z), 0.1), ("Curved mirror, 25 mm", "Optics block", (X, Z), 0.25, -0.5 * Y),
    ("Inlet slot", "Optics block", (X, Y), 0), ("Catch cup and fan duct", "Optics block", (X, Y), 0), ("Black glass", "Beam trap", (Y,), 0.2),
    ("Laser monitor photodiode", "Optics block", (X, Y), 0.2), ("Filter cap", "Optics block", (X, Y), 0), ("Spring cap", "Optics block", (X,), 0),
    ("Inlet slot", "Cover", (X, Y), 0), ("Inlet slot", "Main board", (X, Y), 0.1), ("Base", "Cover", (X, Y), 0),
]

# (part, what holds it, what pushes where in N, acceleration in g, most it may bend in mm)
RIM = [((-75.1, -28.2, -15.1), (30, 15, -12.5))]
FEET = [((-72, -1, -17.7), (-64, 7, -15.2)), ((20, 5, -17.7), (27, 12, -15.2)), ((19.5, -22.5, -17.7), (26.5, -15.5, -15.2))]
LOADS = [
    dict(name="Thumb, 50 N on the top", part="Cover", grid=0.8, held=RIM, push=[(((-32, -14, 24.5), (-17, 1, 27.1)), (0, 0, -50))], limit=2.0, look=(1, 1, -0.6)),
    dict(name="Thumb, 50 N on the front", part="Cover", grid=0.8, held=RIM, push=[(((-20, -28.2, 0), (-5, -25.6, 15)), (0, 50, 0))], limit=2.0, look=(1, 1, -0.6)),
    dict(name="Thumb, 50 N on the back", part="Cover", grid=0.8, held=RIM, push=[(((-20, 12.4, 0), (-5, 15, 15)), (0, -50, 0))], limit=2.0, look=(1, -1, -0.6)),
    dict(name="Rubber switch pad on the trap's arm, tightest build, 6 N", part="Beam trap", grid=0.4, held=[((14.5, -7, -7), (23.7, 7, 5))], push=[(((24.6, -7.2, 18.4), (25.3, -0.8, 21.8)), (6, 0, 0))], limit=0.6, look=(-1, 0.8, -0.4)),
    dict(name="Base dropped flat, carrying the block", part="Base", grid=0.8, held=FEET, g=(0, 0, -100), limit=1.5, look=(1, 1, -0.6),
         push=[(((-61, -4.6, -14.9), (-53.3, 4.6, -13.9)), (0, 0, -35)), (((-45, -4.6, -14.9), (-38.3, 4.6, -13.9)), (0, 0, -35)), (((14.3, -4.6, -14.9), (22.9, 4.6, -13.9)), (0, 0, -35))]),
]
LOAD_NOTES = ["The optics block with its parts is taken as 105 g", "The base stands on its three panel screws"]

# For shaking.py. Materials by name, first match wins.
MATERIALS = [("[Cc]able|Silicone|Spring$|Switch pad|Pad under|gasket|seal|Metal plate", "skip"), ("[Ff]oam", "foam"), ("Curved mirror|Black glass|Cylindrical", "glass"),
             ("insert|screw$|screw #|Spring cap", "steel"), ("Laser holder", "brass"), ("[Bb]oard|photodiode", "board"), ("Blower|switch|filter", "plastic"), (".*", "resin")]
