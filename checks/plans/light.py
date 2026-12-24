"""What the mechanical checks need to know about OpenOPC Light."""
import numpy as np

STEP_FILE = "light/cad/openopc_light.step"
SKIP = ["Laser light"]
THREADS = ("screw", "plunger")
GIVE = ("O-ring", "seal", "Status window")   # rubber that is meant to be squeezed, and epoxy that is cast into its hole
X, Y, Z = np.eye(3)

# Screws get new numbers whenever the drawing gains one, so they are found by where they are: number in this plan, centre in mm.
SOCKET = {2: (-14.5, -5.0, 21.0), 3: (14.5, -5.0, 21.0), 4: (-14.5, -7.0, -21.0), 5: (14.5, -7.0, -21.0), 14: (43.7, -20.0, -0.2),
          15: (43.7, -20.0, 6.2), 16: (-89.2, 43.1, 28.8), 17: (-82.8, 43.1, 28.8), 18: (39.7, -19.7, 28.8), 19: (46.2, -19.7, 28.8),
          20: (15.5, 10.5, 15.5), 21: (-15.5, 10.5, 15.5), 22: (15.5, 10.5, -15.5), 23: (-15.5, 10.5, -15.5), 24: (-33.0, -26.4, -25.0),
          26: (-33.0, -26.4, 15.0), 27: (-107.0, -26.4, 15.0), 28: (-12.0, -19.4, -12.0), 29: (12.0, -19.4, -12.0), 30: (-12.0, -19.4, 12.0),
          31: (12.0, -19.4, 12.0), 35: (50.0, 23.6, 15.2), 36: (50.0, 47.0, 15.2), 37: (27.5, 19.9, 15.2)}
FLUSH = {1: (-15.2, 35.0, -36.9), 6: (-84.0, -17.0, -36.9), 7: (-84.0, 17.0, -36.9), 8: (42.0, -8.0, -36.9), 9: (42.0, 8.0, -36.9),
         10: (-110.9, -20.0, -33.0), 11: (-110.9, 8.0, -33.0), 12: (57.4, -21.5, -33.0), 13: (57.4, 10.0, -33.0)}


def screw(n):
    return f"{'Socket head' if n in SOCKET else 'Countersunk'} screw #{n}"


WHERE = {screw(n): at for n, at in {**SOCKET, **FLUSH}.items()}

# Hoses and cables bend, so they are checked where they end up, but not moved. They are joined as the parts go in.
SOFT = ["Outlet hose", "Pump hose", "Short hose", *[f"Short hose #{k}" for k in range(2, 9)], "Pump tie", "Soft foam pads",
        "Monitor cable", "Laser cable", "Pump cable", "Front cover switch cable", "Rear cover switch cable", "Trap switch cable",
        "Flow sensor cable", "Detector cable", "Outside sensor cable", "Ground wire", "Rubber foot", *[f"Rubber foot #{k}" for k in range(2, 7)],
        "Cable tie", *[f"Cable tie #{k}" for k in range(2, 6)]]
MIRROR = ["Mirror cell", "Concave mirror, 25 mm", "Mirror seal", "Corner O-rings", "Corner O-rings #2", "Corner O-rings #3", "Corner O-rings #4"]
DETECTOR = ["Detector board", "Photodiode", "Detector board pads", "Detector board chips", "Detector board capacitors", "Detector board sockets", "Detector board cable plugs", "O-ring #4"]
LASER = ["Laser module, 658 nm", "Laser sleeve", "Focus wheel", "Set screw #3", "Set screw #4"]
BLOCK = ["Optics block", *LASER, "Cylindrical lens, 50 mm", "Lens tube", "Beam trap", "Metal strip in the trap", "Black glass",
         "Laser monitor photodiode", "Monitor cap", *MIRROR, *DETECTOR, "Inlet nozzle", "Sample tube, 1/8 inch steel", "Outlet elbow",
         "Spring plunger, M4 x 15", "Spring plunger, M4 x 15 #2", "O-ring", "O-ring #2", "O-ring #3", *[screw(k) for k in (2, 3, 4, 5, 20, 21, 22, 23, 28, 29, 30, 31)],
         "Set screw", "Set screw #2", "Set screw #5", "Set screw #6", "Set screw #7"]
UP, DOWN = 2**-.5, -(2**-.5)

# In the reverse of building it: everything on the block first, then the block and the rest into the base.
# (what, parts that move together, [(direction, mm), ...], driver direction or None, parts it may cut)
STEPS = [
    ("cover screws, left", [screw(10), screw(11)], [(-X, 30)], -X, ["Base"]),
    ("cover screws, right", [screw(12), screw(13)], [(X, 30)], X, ["Base"]),
    ("inlet funnel, whose soft lip bends past the cover", ["Inlet funnel"], [(Z, 40)], None, ["Cover"]),
    # The memory card stays in on purpose: the cover has to come off when somebody forgot it.
    ("cover, with its plate and pad", ["Cover", "Metal plate on the cover", "Focus slot pad", "Status window"], [(Z, 110)], None, []),
    ("memory card", ["Micro-SD card"], [(-X, 25)], None, []),
    ("flow sensor", ["Pressure sensor SDP810"], [(Z, 60)], None, []),
    ("upper filter", ["Inline filter #2"], [(Y, 50)], None, []),
    ("lower filter", ["Inline filter"], [(Y, 50)], None, []),
    ("pump deck screws", [screw(k) for k in (35, 36, 37)], [(Z, 40)], Z, ["Base"]),
    ("pump deck, out to the right and up", ["Pump deck"], [(X, 13.5), (Z, 60)], None, []),
    ("manifold screw", [screw(1)], [(-Z, 30)], -Z, ["Air manifold"]),
    ("both pumps, joined to the manifold", ["Rotary vane pump", "Rotary vane pump #2", "Pump spacer", "Pump link", "Air manifold", "Air manifold lid",
                                            "Steel tube", *[f"Steel tube #{k}" for k in (2, 3, 4)]], [(Z, 80)], None, []),
    ("temperature sensor on the strip", ["Laser temperature sensor"], [(-X, 3), (Z, 60)], None, []),
    ("cooling strip, straight out to the left", ["Laser cooling strip"], [(-X, 60)], None, []),
    ("upper main board screws", [screw(26), screw(27)], [(Y, 5.2), (Z, 40)], Y, ["Base"]),
    ("lower main board screw", [screw(24)], [(Y, 40)], Y, ["Base"]),
    ("main board", ["Main board", "Main board chips", "Main board capacitors", "Main board sockets", "Main board pin headers",
                    "Main board USB-C socket", "Main board cable plugs", "Main board pads"], [(Y, 1), (Z, 90)], None, []),
    ("block screws", [screw(k) for k in (6, 7, 8, 9)], [(-Z, 30)], -Z, ["Optics block"]),
    ("optics block and what is on it", BLOCK, [(Z, 100)], None, []),
    ("nut of the probe socket", ["Outside sensor socket nut"], [(-X, 30)], None, ["Outside sensor socket"]),
    ("probe socket", ["Outside sensor socket"], [(X, 5), (Z, 70)], None, []),
    ("outlet screws", [screw(4), screw(5)], [(-Z, 40)], -Z, ["Optics block"]),
    ("outlet", ["Outlet elbow", "O-ring #3"], [(-Z, 50)], None, []),
    ("nozzle screws", [screw(2), screw(3)], [(Z, 40)], Z, ["Optics block"]),
    ("nozzle with its tube", ["Inlet nozzle", "Sample tube, 1/8 inch steel", "O-ring #2"], [(Z, 60)], None, []),
    ("detector screws", [screw(k) for k in (28, 29, 30, 31)], [(-Y, 30)], -Y, ["Optics block"]),
    ("detector board", DETECTOR, [(-Y, 40)], None, []),
    ("mirror cell screws", [screw(k) for k in (20, 21, 22, 23)], [(Y, 40)], Y, ["Optics block"]),
    ("mirror cell, mirror, O-rings and seal", MIRROR, [(Y, 40)], None, []),
    ("spring plunger, front", ["Spring plunger, M4 x 15"], [((DOWN * Y + DOWN * Z), 20)], None, ["Optics block"]),
    ("spring plunger, back", ["Spring plunger, M4 x 15 #2"], [((UP * Y + DOWN * Z), 20)], None, ["Optics block"]),
    ("laser monitor and its cap", ["Laser monitor photodiode", "Monitor cap"], [(Z, 30)], None, []),
    ("clamp screws, top", ["Set screw #5", "Set screw #6", "Set screw #7"], [(Z, 30)], Z, ["Optics block"]),
    ("aiming screw, front", ["Set screw"], [((DOWN * Y + UP * Z), 25)], DOWN * Y + UP * Z, ["Optics block"]),
    ("aiming screw, back", ["Set screw #2"], [((UP * Y + UP * Z), 25)], UP * Y + UP * Z, ["Optics block"]),
    ("laser, sleeve and focus wheel", LASER, [(-X, 60)], None, []),
    ("lens tube with lens", ["Lens tube", "Cylindrical lens, 50 mm", "O-ring"], [(-X, 90)], None, []),
    ("beam trap", ["Beam trap", "Metal strip in the trap", "Black glass"], [(X, 45)], None, []),
]
KEEP_AFTER = "optics block and what is on it"        # after this step, go on with these parts only
ON_BASE = ("nut of the probe socket", "probe socket")   # but these two sit in the base

# printed parts: how they are made, and which way is up on the printer
PRINTED = {
    "Pump deck": ("FDM", (0, 0, 1)), "Pump spacer": ("FDM", (0, -1, 0)),
    "Optics block": ("FDM", (-1, 0, 0)), "Base": ("FDM", (0, 0, 1)), "Cover": ("FDM", (0, 0, -1)),
    "Mirror cell": ("FDM", (0, -1, 0)), "Lens tube": ("FDM", (-1, 0, 0)), "Laser sleeve": ("FDM", (1, 0, 0)),
    "Beam trap": ("FDM", (-1, 0, 0)), "Inlet funnel": ("TPU", (0, 0, -1)), "Focus wheel": ("SLA", (1, 0, 0)),
    "Inlet nozzle": ("SLA", (0, 0, 1)), "Outlet elbow": ("SLA", (0, 0, -1)), "Air manifold": ("SLA", (0, 1, 0)), "Air manifold lid": ("SLA", (0, 1, 0)), "Pump link": ("SLA", (0, 0, 1)),
}

# parts that slide into others: (inner, outer, sideways directions to push it, maker's tolerance on the inner part's width,
# and if needed a first move that lifts the part off its seat)
FITS = [
    ("Laser sleeve", "Optics block", (Y, Z), 0), ("Lens tube", "Optics block", (Y, Z), 0), ("Beam trap", "Optics block", (Y, Z), 0),
    ("Laser module, 658 nm", "Laser sleeve", (Y, Z), 0.05), ("Cylindrical lens, 50 mm", "Lens tube", (Y, Z), 0.1),
    ("Concave mirror, 25 mm", "Mirror cell", (X, Z), 0.5, -0.5 * Y),       # half a millimetre forward, off the edge its domed back rests on
    ("Black glass", "Beam trap", (Y, (X - Z) / 2**.5), 0.5),
    ("Mirror cell", "Optics block", (X, Z), 0), ("Inlet nozzle", "Optics block", (X, Y), 0), ("Outlet elbow", "Optics block", (X, Y), 0),
    ("Sample tube, 1/8 inch steel", "Inlet nozzle", (X, Y), 0.05), ("Base", "Cover", (X, Y), 0),
    ("Laser monitor photodiode", "Optics block", (X, Y), 0.2), ("Monitor cap", "Optics block", (X, Y), 0),
]

# (part, what holds it, what pushes where in N, acceleration in g, most it may bend in mm)
MID = [((-91, -7, -41), (-77, 7, -38)), ((23, -7, -41), (37, 7, -38))]          # two more feet under the block's own feet
RIM = [((-116, -36, -38.5), (62, 54, -36))]
FEET = [((-108, 36, -41), (-93, 50, -38)), ((40, 36, -41), (54, 50, -38)), ((-108, -32, -41), (-93, -18, -38)), ((40, -32, -41), (54, -18, -38))]
PUMPS = 65                                             # N, 100 times the weight of both pumps with what moves along
PUMP_CORNER, PUMP_FLOOR = ((0, 13, -42), (63, 55, 20)), [((0, 13, -41.1), (63, 55, -40.4))]
LOADS = [
    dict(name="Thumb, 50 N on the top", part="Cover", grid=1.0, held=RIM, push=[(((-70, 0, 42), (-55, 15, 45.1)), (0, 0, -50))], limit=2.0, look=(1, 1, -0.6)),
    dict(name="Thumb, 50 N on the front", part="Cover", grid=1.0, held=RIM, push=[(((-60, -35.1, 0), (-45, -32, 15)), (0, 50, 0))], limit=2.0, look=(1, 1, -0.6)),
    dict(name="Thumb, 50 N on the back", part="Cover", grid=1.0, held=RIM, push=[(((-60, 50, 0), (-45, 53.1, 15)), (0, -50, 0))], limit=2.0, look=(1, -1, -0.6)),
    dict(name="Base dropped flat, carrying block and pumps", part="Base", grid=1.0, held=FEET + MID, g=(0, 0, -100), limit=1.5, look=(1, 1, -0.6),
         push=[(((-89, -22, -38.1), (-79, 22, -37.9)), (0, 0, -115)), (((36, -22, -38.1), (46, 22, -37.9)), (0, 0, -115)), (((14, 27, -38.1), (51, 45, -35.9)), (0, 0, -80))]),
    # The pumps hang in soft foam. In a drop, the two ears of the spacer between them run into the guides and walls of the base.
    # The deck is screwed on and joins the walls at the top.
    *[dict(name=f"Dropped on the {side} end: the pumps' spacer against its guides", part="Base", grid=0.5, crop=PUMP_CORNER, glued=["Pump deck"], held=PUMP_FLOOR, limit=1.0, look=(1, -1, 0.6),
           push=[(((x, y0, -14.4), (x + 0.6, y1, -3.4)), (f, 0, 0)) for y0, y1 in ((23.5, 24.7), (46.3, 47.5))])
      for side, x, f in (("left", 30.9, -PUMPS / 2), ("right", 38, PUMPS / 2))],
    dict(name="Dropped on the front: the pumps' spacer against the wall", part="Base", grid=0.5, crop=PUMP_CORNER, glued=["Pump deck"], held=PUMP_FLOOR, limit=1.0, look=(1, -1, 0.6),
         push=[(((32.5, 22.2, -14.4), (36.5, 22.9, -3.4)), (0, -PUMPS, 0))]),
    dict(name="Dropped on the back: the pumps' spacer against the wall, with the cover behind it", part="Base", grid=0.5, crop=PUMP_CORNER, glued=["Pump deck"],
         held=PUMP_FLOOR + [((10, 49.2, -35), (45, 50, 14))], limit=1.0, look=(1, -1, 0.6), push=[(((32.5, 48.2, -14.4), (36.5, 48.8, -3.4)), (0, PUMPS, 0))]),
    dict(name="Dropped upside down: both pumps against the deck", part="Pump deck", grid=0.5, held=[((x - 2.7, y - 2.7, 18), (x + 2.7, y + 2.7, 19)) for x, y in ((27.5, 20), (50, 23.7), (50, 47))],
         push=[(((14, 27, 17), (20, 44, 18)), (0, 0, PUMPS / 2)), (((37, 32, 17), (47, 39, 18)), (0, 0, PUMPS / 2))], limit=1.0, look=(1, -1, -0.6)),
    *[dict(name=f"Pump spacer, dropped on the {side} end", part="Pump spacer", grid=0.5, held=[((32.4, 23, -15), (36.6, 24.7, -3)), ((32.4, 46.3, -15), (36.6, 48, -3))], limit=1.0, look=(1, -1, 0.6),
           push=[(((x, y0, z0), (x + 0.6, y1, z1)), (f, 0, 0)) for z0, z1 in ((-15, -10.5), (-7.3, -3))])
      for side, x, y0, y1, f in (("left", 10.3, 31, 40, -PUMPS / 2), ("right", 30.6, 25, 46, PUMPS / 2))],
]
LOAD_NOTES = ["The optics block with its parts weighs 230 g and the two pumps 65 g"]

# For shaking.py. Materials by name, first match wins. Positions and lengths in mm, light along x, air along z, mirror toward +y.
MATERIALS = [("Concave mirror", "glass"), ("Mirror seal|Corner O-rings", "rubber"), (r"cable|wire|hose$|hose #|[Hh]ose \w+ to|Short hose|Outlet hose|Pump hose|O-ring #|Cable tie|not a part|Micro-SD|temperature|slot pad|chips|capacitors|foam|Pump (tie|link|spacer)", "skip"),
             ("foot", "rubber"), ("O-ring|seal", "rubber"), ("funnel", "tpu"), ("manifold|bottle|nozzle|elbow|Focus wheel|fitting", "resin"),
             ("cooling|Metal", "aluminium"), ("glass|lens, ", "glass"), ("[Ss]crew|plunger|[Ss]teel", "steel"), ("Laser module", "brass"),
             ("[Bb]oard|photodiode", "board"), ("switch|sensor|filter|Flow tube", "plastic"), ("Rotary vane pump", "skip"), (".*", "petg")]
