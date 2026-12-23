"""What the mechanical checks need to know about OpenOPC Light."""
import numpy as np

STEP_FILE = "light/cad/openopc_light.step"
SKIP = ["Laser light"]
S = "Socket head screw"
X, Y, Z = np.eye(3)


def screw(n):
    return S if n == 1 else f"{S} #{n}"


BLOCK = ["Optics block", "Laser module, 658 nm", "Laser sleeve", "Cylindrical lens, 50 mm", "Lens tube", "Beam trap",
      "Metal strip in the trap", "Black glass", "Laser monitor photodiode", "Focus wheel", "Outlet elbow", screw(4), screw(5),
      "Set screw", *[f"Set screw #{k}" for k in range(2, 8)]]

# In the reverse of the README's assembly steps.
# (what, parts that move together, [(direction, mm), ...], driver direction or None, parts it may cut)
STEPS = [
    ("cover screws, left", [screw(10), screw(11)], [(-X, 30)], -X, ["Base"]),
    ("cover screws, right", [screw(12), screw(13)], [(X, 30)], X, ["Base"]),
    ("collar", ["Inlet collar"], [(Z, 40)], None, []),
    ("cover, with its plate and pad", ["Cover", "Metal plate on the cover", "Focus slot pad"], [(Z, 100)], None, []),
    ("flow sensor", ["Pressure sensor SDP810"], [(Z, 60)], None, []),
    ("flow tube coil", ["Flow tube, 600 x 1.6 mm bore"], [(Z, 60)], None, []),
    ("upper filter, slid 2 mm right first", ["Inline filter #2"], [(X, 2), (Y, 50)], None, []),
    ("lower filter, slid 2 mm right first", ["Inline filter"], [(X, 2), (Y, 50)], None, []),
    ("manifold screw", [screw(1)], [(-Z, 30)], -Z, ["Air manifold"]),
    ("manifold", ["Air manifold"], [(Z, 60)], None, []),
    ("pump", ["Rotary vane pump"], [(Z, 3), (-X, 60), (Z, 60)], None, []),
    ("cooling strip", ["Laser cooling strip"], [(-X, 60)], None, []),
    ("mirror cell screws", [screw(20), screw(21), screw(22)], [(Y, 40)], Y, ["Optics block"]),
    ("mirror cell, mirror, springs and seal", ["Mirror cell", "Concave mirror, 25 mm", "Spring", "Spring #2", "Spring #3", "Mirror seal"], [(Y, 40)], None, []),
    ("nozzle screws", [screw(2), screw(3)], [(Z, 40)], Z, ["Optics block"]),
    ("nozzle with its tube", ["Inlet nozzle", "Sample tube, 1/8 inch steel"], [(Z, 60)], None, []),
    ("main board screws", [screw(k) for k in (23, 24, 25, 26)], [(Y, 7)], Y, ["Base"]),
    ("main board", ["Main board", "Main board chips", "Main board capacitors", "Main board sockets", "Main board pin headers",
                    "Main board USB-C socket", "Main board cable plugs"], [(Z, 90)], None, []),
    ("detector screws", [screw(k) for k in (27, 28, 29, 30)], [(-Y, 14)], -Y, ["Optics block"]),
    ("detector board", ["Detector board", "Detector board chips", "Detector board capacitors", "Detector board sockets",
                        "Detector board cable plugs"], [(-Y, 5), (Z, 60)], None, []),
    ("block screws", [screw(k) for k in (6, 7, 8, 9)], [(-Z, 30)], -Z, ["Optics block"]),
    ("optics block and what is in it", BLOCK, [(Z, 90)], None, []),
    ("outlet screws", [screw(4), screw(5)], [(-Z, 40)], -Z, ["Optics block"]),
    ("outlet", ["Outlet elbow"], [(-Z, 60)], None, []),
    ("steering and clamp screws, top", ["Set screw #5", "Set screw #6", "Set screw #7"], [(Z, 30)], Z, ["Optics block"]),
    ("steering screw, front", ["Set screw"], [((Z - Y) / 2**.5, 25)], (Z - Y) / 2**.5, ["Optics block"]),
    ("steering screw, back", ["Set screw #2"], [((Z + Y) / 2**.5, 25)], (Z + Y) / 2**.5, ["Optics block"]),
    ("laser, sleeve and focus wheel", ["Laser module, 658 nm", "Laser sleeve", "Focus wheel", "Set screw #3", "Set screw #4"], [(-X, 60)], None, []),
    ("lens tube with lens", ["Lens tube", "Cylindrical lens, 50 mm"], [(-X, 90)], None, []),
    ("beam trap", ["Beam trap", "Metal strip in the trap", "Black glass"], [(X, 40)], None, []),
]
KEEP_AFTER = "optics block and what is in it"        # after this step, go on with these parts only

# printed parts: how they are made, and which way is up on the printer
PRINTED = {
    "Optics block": ("FDM", (-1, 0, 0)), "Base": ("FDM", (0, 0, 1)), "Cover": ("FDM", (0, 0, -1)),
    "Mirror cell": ("FDM", (0, -1, 0)), "Lens tube": ("FDM", (-1, 0, 0)), "Laser sleeve": ("FDM", (1, 0, 0)),
    "Beam trap": ("FDM", (-1, 0, 0)), "Inlet collar": ("TPU", (0, 0, -1)), "Focus wheel": ("SLA", (1, 0, 0)),
    "Inlet nozzle": ("SLA", (0, 0, 1)), "Outlet elbow": ("SLA", (0, 0, -1)), "Air manifold": ("SLA", (0, 0, 1)),
}

# parts that slide into others: (inner, outer, sideways directions to push it, maker's tolerance on the inner part's width)
FITS = [
    ("Laser sleeve", "Optics block", (Y, Z), 0), ("Lens tube", "Optics block", (Y, Z), 0), ("Beam trap", "Optics block", (Y, Z), 0),
    ("Laser module, 658 nm", "Laser sleeve", (Y, Z), 0.05), ("Cylindrical lens, 50 mm", "Lens tube", (Y, Z), 0.1),
    ("Concave mirror, 25 mm", "Mirror cell", (X, Z), 0.5), ("Black glass", "Beam trap", (Y, (X - Z) / 2**.5), 0.5),
    ("Mirror cell", "Optics block", (X, Z), 0), ("Inlet nozzle", "Optics block", (X, Y), 0), ("Outlet elbow", "Optics block", (X, Y), 0),
    ("Sample tube, 1/8 inch steel", "Inlet nozzle", (X, Y), 0.05), ("Base", "Cover", (X, Y), 0),
    ("Rotary vane pump", "Base", (Y,), 0.3), ("Laser monitor photodiode", "Optics block", (X, Y), 0.2),
]

# (part, what holds it, what pushes where in N, acceleration in g, most it may bend in mm)
RIM = [((-116, -36, -38.5), (62, 54, -36))]
FEET = [((-108, 36, -41), (-93, 50, -38)), ((40, 36, -41), (54, 50, -38)), ((-108, -32, -41), (-93, -18, -38)), ((40, -32, -41), (54, -18, -38))]
LOADS = [
    dict(name="Thumb, 50 N on the top", part="Cover", grid=1.0, held=RIM, push=[(((-70, 0, 42), (-55, 15, 45.1)), (0, 0, -50))], limit=2.0, look=(1, 1, -0.6)),
    dict(name="Thumb, 50 N on the front", part="Cover", grid=1.0, held=RIM, push=[(((-60, -35.1, 0), (-45, -32, 15)), (0, 50, 0))], limit=2.0, look=(1, 1, -0.6)),
    dict(name="Thumb, 50 N on the back", part="Cover", grid=1.0, held=RIM, push=[(((-60, 50, 0), (-45, 53.1, 15)), (0, -50, 0))], limit=2.0, look=(1, -1, -0.6)),
    dict(name="Base dropped flat, carrying block and pump", part="Base", grid=1.0, held=FEET, g=(0, 0, -100), limit=1.5, look=(1, 1, -0.6),
         push=[(((-89, -22, -38.1), (-79, 22, -37.9)), (0, 0, -115)), (((36, -22, -38.1), (46, 22, -37.9)), (0, 0, -115)), (((18, 27, -38.1), (52, 45, -37.9)), (0, 0, -40))]),
]
LOAD_NOTES = ["The optics block with its parts weighs 230 g and the pump 40 g"]
