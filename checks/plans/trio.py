"""What the mechanical checks need to know about OpenOPC Trio.

The parts have the short names of trio/cad/source here. openopc_trio.names.json next to this file links them to the names in the
STEP file, where screws are only numbered. Make it again when the drawing gets more parts."""
import numpy as np

STEP_FILE = "trio/cad/openopc_trio.step"
SKIP = ["Violet light (not a part)", "Red light (not a part)", "Green light (not a part)"]
THREADS = ("screw", "nut", "aim_back", "plug_violet", "plug_green", "barb", "vent")
GIVE = ("seal", "gasket", "oring", "pad", "putty", "sleeve", "press", "foot", "aim_ball", "aim_spring")
X, Y, Z = np.eye(3)
D = 2**-.5
COLOURS, ANGLES = ("green", "red", "violet"), ("ring", "45", "90", "135", "tilt")
FEET4 = [f"foot{k}" for k in (1, 2, 3, 4)]
SOFT = [*[f"cable_{c}" for c in ("bias", "flow", "green", "monitor", "power", "pump", "red", "s135", "s45", "s90", "sring", "stilt", "swa", "swb", "swide", "usb", "violet")],
        *[f"hose_{h}" for h in ("jet", "pump_in", "pump_out", "clean", "sheath")], "tube_chamber", "tube_flow", "tube_jet", "flow_coil", "coil_sleeve", "tee_clean", *FEET4,
        "barb1", "barb2", "barb3", "focus_tape", *[f"glue{g}" for g in ("_sheet", "_wide_lens", "_wide_tube", "ring", "45", "90", "135", "tilt")], "seal_bottom", "seal_monitor"]
MEANT = [("cover", "switch_a"), ("cover", "switch_b")]          # the closed cover presses the buttons, which are drawn released


def few(name, n):
    return [f"{name}{k}" for k in range(1, n + 1)]


LASERS = [f"{p}_{c}" for c in COLOURS for p in ("laser", "diode", "lens", "focus_ring", "sleeve", "putty", "aim_ball", "aim_spring", "aim_back")]
ARM = ["laser_arm", *LASERS, *[f"aim_screw_{c}{k}" for c in COLOURS for k in (1, 2)], "mirror_green1", "mirror_green2", "mirror_violet1", "mirror_violet2",
       "width_lens", "lens_spacer", "sheet_lens", "arm_seal", "plug_violet", "plug_green", "barb_chamber"]
TRAY = ["top_tray", "flow_sensor", "flow_plug", "fs_screw1", "fs_screw2", "filter_clean", *[f"switch_{s}{e}" for s in "ab" for e in ("", "_nut1", "_nut2", "_screw1", "_screw2")]]
STACK = {a: [p + a for p in ("front", "gap", "rear", "tube", "press")] for a in ANGLES}
OUT = {"ring": X, "45": (X - Y) * D, "90": -Y, "135": (-X - Y) * D}
OUT["tilt"] = np.array([0, -18.5, -26.4]) / np.hypot(18.5, 26.4)
WIDE = ["wide_tube", "wide_lens", "wide_ring1", "wide_ring2", "wide_ring3", "violet_filter", "focus_lens", "wide_press"]
CORE = ["block", "trap_tube", "trap_mirror", "monitor_frame", "monitor_white", "monitor", *few("monitor_screw", 2), "outlet",
        *[p for a in ANGLES for p in (*STACK[a], f"sensor{a}", *[f"sensor_screw_{a}{k}" for k in (1, 2)])],
        *WIDE, "wide_cap", *few("cap_screw", 4), "sensorwide", "focus_washers", *few("sensor_screw_wide", 2), "nozzle", "oring", *few("nozzle_screw", 4),
        "needle_holder", "needle", "needle_sleeve", "inlet_tube", *few("arm_screw", 4), *few("tray_screw", 4), *ARM, *TRAY]

# In the reverse of building it: the box first, then the optical core that came out of it
STEPS = [
    ("rain hat", ["rain_hat"], [(Z, 20)], None, []),
    ("cover screws, from below", few("cover_screw", 4), [(-Z, 25)], -Z, ["cover"]),
    ("cover with its sockets and collar", ["cover", "collar", "collar_seal", "power_socket", "data_socket", "data_seal"], [(Z, 110)], None, []),
    ("board plate screws, from below", few("frame_screw", 5), [(-Z, 25)], -Z, ["board_frame"]),
    ("board plate with the main board", ["board_frame", "main_board", "heat_pad", "usb_plug", *few("board_screw", 4)], [(Z, 3.5), (Y, 60)], None, []),
    ("core screws, from below", few("block_screw", 3), [(-Z, 35)], -Z, ["block"]),
    ("optical core, straight up", CORE, [(Z, 110)], None, []),
    ("clean-air filter, out of its clips", ["filter_clean"], [(Z, 35)], None, ["top_tray"]),
    ("top tray screws", few("tray_screw", 4), [(Z, 20)], Z, ["laser_arm"]),
    ("top tray with flow sensor and switches", [n for n in TRAY if n != "filter_clean"], [(Z, 40)], None, []),
    ("laser arm screws", few("arm_screw", 4), [(-X, 16)], -X, ["block"]),
    ("laser arm with its lasers", ARM, [(-X, 20)], None, []),
    ("needle and inlet tube", ["needle_holder", "needle", "needle_sleeve", "inlet_tube"], [(Z, 65)], None, []),
    ("nozzle screws", few("nozzle_screw", 4), [(Z, 20)], Z, ["block"]),
    ("nozzle with its O-ring", ["nozzle", "oring"], [(Z, 45)], None, []),
    ("violet sensor screws", few("sensor_screw_wide", 2), [(Y, 15)], Y, ["wide_cap", "block"]),
    ("violet sensor and its washers", ["sensorwide", "focus_washers"], [(Y, 15)], None, []),
    ("cap screws of the violet lens tube", few("cap_screw", 4), [(Y, 20)], Y, ["block"]),
    ("cap of the violet lens tube", ["wide_cap"], [(Y, 15)], None, []),
    ("violet lens tube", WIDE, [(Y, 40)], None, []),
    *[s for a in ANGLES for s in (
        (f"sensor screws, {a}", [f"sensor_screw_{a}{k}" for k in (1, 2)], [(OUT[a], 15)], OUT[a], ["block"]),
        (f"light sensor, {a}", [f"sensor{a}"], [(OUT[a], 15)], None, []),
        (f"lens stack, {a}", STACK[a], [(OUT[a], 35)], None, []))],
    ("brightness monitor screws", few("monitor_screw", 2), [(-Z, 20)], -Z, ["block", "monitor_frame"]),
    ("brightness monitor", ["monitor"], [(-Z, 12)], None, []),
    ("beam trap", ["trap_tube", "trap_mirror"], [(Z, 48)], None, []),
]
KEEP_AFTER = "optical core, straight up"

# ALU parts are milled from 6061-T6. The cover may also be printed for indoor use, so it is tested as a print too
PRINTED = {
    "cover": ("ALU", (0, 0, -1)), "top_tray": ("FDM", (0, 0, 1)), "collar": ("FDM", (0, 0, -1)), "rain_hat": ("FDM", (0, 0, -1)),
    "base": ("ALU", (0, 0, 1)), "block": ("ALU", (0, 0, 1)), "laser_arm": ("ALU", (0, 0, 1)), "board_frame": ("ALU", (0, -1, 0)), "pump_cradle": ("ALU", (0, 0, 1)), "heat_bridge": ("ALU", (0, 0, 1)),
}

FITS = []          # the design's own test grows every part by its worst error and looks at all pairs, which covers more

# (part, what holds it, what pushes where in N, acceleration in g, most it may bend in mm)
RIM = [((-179.1, -61.1, -45), (51.1, 69.1, -43.5))]
STAND = [((x - 6, y - 6, -49.1), (x + 6, y + 6, -48.6)) for x in (-158, 30) for y in (-43, 56)]
FLOOR = lambda x, y, r: ((x - r, y - r, -45.4), (x + r, y + r, -44.6))
PUMP_G, CRADLE_G = 130, 18
LOADS = [
    dict(name="Thumb, 50 N on the top of the cover", part="cover", grid=1.0, held=RIM, push=[(((-88, -4, 51.4), (-73, 11, 52.1)), (0, 0, -50))], limit=2.0, look=(1, 1, -0.6)),
    dict(name="Thumb, 50 N on the front of the cover", part="cover", grid=1.0, held=RIM, push=[(((-71, -61.1, 0), (-56, -60.4, 15)), (0, 50, 0))], limit=2.0, look=(1, 1, -0.6)),
    dict(name="Base dropped flat, carrying everything", part="base", grid=1.0, held=STAND, g=(0, 0, -100), limit=1.5, look=(1, 1, -0.6),
         push=[(((-25.5, -18.5, -23.9), (-18.5, -11.5, -23.0)), (0, 0, -210)), (((-25.5, 11.5, -31.4), (-18.5, 18.5, -30.5)), (0, 0, -210)),
               (((14.5, -19.5, -23.9), (21.5, -12.5, -23.0)), (0, 0, -210)), (((-71, -54, -45.4), (-41, -28, -44.6)), (0, 0, -PUMP_G - CRADLE_G)),
               *[(FLOOR(x, 54, 5), (0, 0, -27)) for x in (-92, -72, -50, -29, -9)], *[(FLOOR(x, y, 4), (0, 0, -25)) for x, y in ((-168, -40), (-168, -22), (-153, -31))]]),
    dict(name="Pump cradle, dropped flat", part="pump_cradle", grid=0.5, held=[((-71.1, -54.1, -45.1), (-40.9, -27.9, -44.9))], push=[(((-71, -46, -38.3), (-41, -36, -37.5)), (0, 0, -PUMP_G))], limit=0.2, look=(1, 1, 0.8)),
    dict(name="Pump cradle, dropped on the side: the pump leans on its edge", part="pump_cradle", grid=0.5, held=[((-69, -44, -45.1), (-63, -38, -44.9)), ((-49, -44, -45.1), (-43, -38, -44.9))],
         push=[(((-71, -31.5, -36.5), (-41, -28.5, -32.5)), (0, PUMP_G, -110))], limit=0.2, look=(1, 1, 0.8)),
]
LOAD_NOTES = ["The optical core weighs 0.63 kg, the pump 0.13 kg (maker's figure) and the board with its plate 0.13 kg", "The rubber feet are taken as rigid, which makes the drop harder"]

# For shaking.py. Materials by name, first match wins.
MATERIALS = [("not a part|^cable|^hose|^tube_|glue|focus_tape|tape|flow_coil|coil_sleeve|tee_|white|data_seal", "skip"), ("^pump(_clip|_pad|_heat_pad|_tie|_washer|_screw|_nut|$)|loom", "skip"), ("foot", "rubber"),
             ("gasket", "foam"), ("putty|heat_pad", "putty"), ("^main_(board|chips|metal|plugs|dark|cap|res)|^sensor", "board"), ("passage", "steel"), ("panel|lamp|plug$|elbow|main_switch|filter_", "plastic"), ("press|seal|oring|sleeve_", "rubber"), ("aim_ball", "nylon"), ("needle_sleeve", "plastic"),
             ("wide_lens|focus_lens|sheet_lens|width_lens|mirror|filter$|front|rear|violet_filter", "glass"), ("^laser_(green|red|violet)|^lens_|gap|ring[123]|barb_chamber|power_socket|spacer", "brass"),
             ("focus_ring", "resin"), ("top_tray|collar|rain_hat", "petg"), ("flow_sensor|filter_|socket|plug|switch", "plastic"), ("board$|sensor|^monitor$", "board"),
             ("screw|nut|diode|needle$|nozzle|outlet|inlet_tube|barb|vent|aim_|trap_tube", "steel"), (".*", "aluminium")]
