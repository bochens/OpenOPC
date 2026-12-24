"""What the mechanical checks need to know about OpenOPC Trio: the closed instrument, taken apart down to its optical core, and the core itself.

What stays in the box after the core is out (boards, pump, fan, service frame, panels) is in trio_box.py.
The parts have the short names of trio/cad/source here. openopc_trio.names.json next to this file links them to the names in the
STEP file, where screws are only numbered. Make it again when the drawing gets more parts."""
import numpy as np

STEP_FILE = "trio/cad/openopc_trio.step"
SKIP = ["Violet light (not a part)", "Red light (not a part)", "Green light (not a part)"]
THREADS = ("screw", "nut", "aim_back", "plug_violet", "plug_green", "barb", "vent")
GIVE = ("seal", "gasket", "oring", "pad", "putty", "sleeve", "press", "foot", "aim_ball", "aim_spring", "liner", "grommet")
X, Y, Z = np.eye(3)
D = 2**-.5
COLOURS, ANGLES = ("green", "red", "violet"), ("ring", "45", "90", "135", "tilt")
FEET = [f"foot{k}" for k in (1, 2, 3, 4, 5)]
# Bent or pressed into place by hand: cables with their plugs, hoses, thin tubes, tape, glue, rubber
SOFT = [*[f"cable_{c}" for c in ("antenna", "battery", "bias", "buttons", "ctrl", "fan", "flow", "green", "key", "lamp", "lamp_top", "monitor", "power", "probe", "pump", "radio",
                                 "red", "s135", "s45", "s90", "screen", "sring", "stilt", "supply", "swa", "swb", "swide", "usb", "violet")],
        "card_ribbon", "usb_elbow", "usb_plug", "supply_plug", "lamp_plug", "lamp_laser_top", *[f"sensor_loom{a}" for a in (*ANGLES, "wide")],
        *[f"hose_{h}" for h in ("jet", "pump_in", "pump_out", "clean", "sheath")], "tube_chamber", "tube_flow", "tube_jet", "flow_coil", "coil_sleeve", "tee_clean", *FEET,
        "barb1", "barb2", "barb3", "focus_tape", *[f"glue{g}" for g in ("_sheet", "_wide_lens", "_wide_tube", "ring", "45", "90", "135", "tilt")], "seal_bottom", "seal_monitor",
        "pump_tie", "lead_grommet", "power_pad", "cable_housings"]
# Pairs that are drawn into each other on purpose
MEANT = [("cover", "switch_a"), ("cover", "switch_b"),                 # the closed cover presses the levers, which are drawn released
         ("coil_sleeve", "flow_coil"), ("air_probe", "probe_cap"),     # a sleeve shrunk onto the coil, a cap pushed onto the probe
         ("main_plugs", "cable_housings"), ("main_board", "main_plugs"), ("screen_panel", "screen_window")]     # plugs in their sockets, solder pins, a glued window


def few(name, n):
    return [f"{name}{k}" for k in range(1, n + 1)]


LASERS = [f"{p}_{c}" for c in COLOURS for p in ("laser", "diode", "lens", "focus_ring", "sleeve", "putty", "aim_ball", "aim_spring", "aim_back")]
ARM = ["laser_arm", *LASERS, *[f"aim_screw_{c}{k}" for c in COLOURS for k in (1, 2)], "mirror_green1", "mirror_green2", "mirror_violet1", "mirror_violet2",
       "width_lens", "lens_spacer", "sheet_lens", "arm_seal", "plug_violet", "plug_green", "barb_chamber", "heat_sink", *few("sink_screw", 4)]
TRAY = ["top_tray", *[f"switch_{s}{e}" for s in "ab" for e in ("", "_nut1", "_nut2", "_screw1", "_screw2")]]
STACK = {a: [p + a for p in ("front", "gap", "rear", "tube", "press")] for a in ANGLES}
BOARD = {a: [f"sensor{a}", f"sensor_can{a}", f"sensor_bits{a}", f"sensor_plug{a}"] for a in (*ANGLES, "wide")}
OUT = {"ring": X, "45": (X - Y) * D, "90": -Y, "135": (-X - Y) * D}
OUT["tilt"] = np.array([0, -18.5, -26.4]) / np.hypot(18.5, 26.4)
WIDE = ["wide_tube", "wide_lens", "wide_ring1", "wide_ring2", "wide_ring3", "violet_filter", "focus_lens", "wide_press"]
CORE = ["block", "trap_tube", "trap_mirror", "monitor_frame", "monitor_white", "monitor", *few("monitor_screw", 2), "outlet", "flow_passage", "passage_bush",
        *[p for a in ANGLES for p in (*STACK[a], *BOARD[a], *[f"sensor_screw_{a}{k}" for k in (1, 2)])],
        *WIDE, "wide_cap", *few("cap_screw", 4), *BOARD["wide"], "focus_washers", *few("sensor_screw_wide", 2), "nozzle", "oring", *few("nozzle_screw", 4),
        "needle_holder", "needle", "inlet_tube", *few("arm_screw", 4), *few("tray_screw", 4), *ARM, *TRAY]

# In the reverse of building it: what is outside, the cover, the flow parts on the tray, then the optical core and what it is made of
STEPS = [
    ("key plug", ["key_plug"], [(-X, 40)], None, []),
    ("air probe", ["air_probe", "probe_cap"], [(Z, 40)], None, []),
    ("rain hat", ["rain_hat"], [(Z, 20)], None, []),
    ("card door screw", ["card_door_screw"], [(Y, 20)], Y, ["card_door", "card_door_seal", "card_bracket"]),
    ("card door: down off its hook, then out", ["card_door", "card_door_seal"], [(-Z, 2.5), (Y, 30)], None, []),
    ("battery door screws", few("door_screw", 3), [(-X, 20)], -X, ["battery_door", "door_seal", "service_frame", "cover"]),
    ("battery door: up off its hooks, then out", ["battery_door", "door_seal"], [(Z, 2.3), (-X, 30)], None, []),
    ("battery, through its door opening", ["battery"], [(-X, 90)], None, []),
    ("cover screws, from below", few("cover_screw", 4), [(-Z, 25)], -Z, ["cover", "base"]),
    ("cover with collar, lamp window and probe liner", ["cover", "collar", "collar_seal", "lamp_window", "probe_liner"], [(Z, 110)], None, []),
    ("clean-air filter, out of its clips", ["filter_clean"], [(Z, 35)], None, ["top_tray"]),
    ("plug of the flow sensor", ["flow_plug"], [(-X, 12)], None, []),
    # No key is tried on these two: they take the 50 mm leg of a 2 mm ball-end key, and the 120 mm driver of this check meets the optics block behind them.
    # trio/cad/tools/assembly_steps.py tries that key.
    ("flow sensor screws, 3 mm out of the wall of the tray", few("fs_screw", 2), [(X, 3)], None, ["flow_sensor", "top_tray"]),
    ("flow sensor", ["flow_sensor"], [(X, 5), (Z, 45)], None, []),
    ("core screws, from below", few("block_screw", 3), [(-Z, 35)], -Z, ["block", "base"]),
    ("optical core, straight up", CORE, [(Z, 110)], None, []),
    ("top tray screws", few("tray_screw", 4), [(Z, 20)], Z, ["laser_arm", "top_tray"]),
    ("top tray with the cover switches", TRAY, [(Z, 40)], None, []),
    ("laser arm screws", few("arm_screw", 4), [(-X, 16)], -X, ["block", "laser_arm"]),
    ("laser arm with its lasers and heat sink", ARM, [(-X, 20)], None, []),
    ("nozzle screws", few("nozzle_screw", 4), [(Z, 20)], Z, ["block", "nozzle"]),
    ("nozzle with its O-ring, needle holder, needle and inlet tube glued on", ["nozzle", "oring", "needle_holder", "needle", "inlet_tube"], [(Z, 65)], None, []),
    ("violet detector screws", few("sensor_screw_wide", 2), [(Y, 15)], Y, ["wide_cap", "block", "sensorwide", "focus_washers"]),
    ("violet detector and its washers", [*BOARD["wide"], "focus_washers"], [(Y, 15)], None, []),
    ("cap screws of the violet lens tube", few("cap_screw", 4), [(Y, 20)], Y, ["block", "wide_cap"]),
    ("cap of the violet lens tube", ["wide_cap"], [(Y, 15)], None, []),
    ("violet lens tube", WIDE, [(Y, 40)], None, []),
    *[s for a in ANGLES for s in (
        (f"detector screws, {a}", [f"sensor_screw_{a}{k}" for k in (1, 2)], [(OUT[a], 15)], OUT[a], ["block", f"sensor{a}"]),
        (f"detector board, {a}", BOARD[a], [(OUT[a], 15)], None, []),
        (f"lens stack, {a}", STACK[a], [(OUT[a], 35)], None, []))],
    ("outlet tube", ["outlet"], [(-Z, 45)], None, []),
    ("brightness monitor screws", few("monitor_screw", 2), [(-Z, 20)], -Z, ["block", "monitor_frame", "monitor"]),
    ("brightness monitor", ["monitor"], [(-Z, 12)], None, []),
    ("frame and white patch of the monitor", ["monitor_frame", "monitor_white"], [(-Z, 12)], None, []),
    ("beam trap", ["trap_tube", "trap_mirror"], [(Z, 48)], None, []),
]
KEEP_AFTER = "optical core, straight up"

# ALU parts are milled from 6061-T6. The second entry is the direction that points up on the printer or the mill
# The connector panel is reported for one edge of 41 degrees, where the round relief for the cover's post meets its sealing face.
# The edge stays: the foam cord of the panel seal lies on that face, and a step there would take its seat away.
PRINTED = {
    "cover": ("ALU", (0, 0, -1)), "base": ("ALU", (0, 0, 1)), "block": ("ALU", (0, 0, 1)), "laser_arm": ("ALU", (0, 0, 1)), "board_frame": ("ALU", (0, -1, 0)),
    "battery_door": ("ALU", (-1, 0, 0)), "pump_cradle": ("ALU", (0, 0, 1)),
    "top_tray": ("FDM", (0, 0, 1)), "collar": ("FDM", (0, 0, -1)), "rain_hat": ("FDM", (0, 0, -1)), "service_frame": ("FDM", (0, 0, 1)), "fan_lid": ("FDM", (0, 0, 1)),
    "card_bracket": ("FDM", (0, 0, 1)), "card_door": ("FDM", (0, 1, 0)), "card_hood_lid": ("FDM", (-1, 0, 0)), "port_panel": ("FDM", (0, 0, 1)),
    "screen_panel": ("FDM", (0, 1, 0)), "screen_clamp": ("FDM", (0, 1, 0)), "filter_rest": ("FDM", (0, 0, 1)), "probe_cap": ("FDM", (0, 0, 1)), "probe_liner": ("TPU", (0, 0, -1)),
    **{f"focus_ring_{c}": ("SLA", (-1, 0, 0)) for c in COLOURS},
}

FITS = []          # the design's own test grows every part by its worst error and looks at all pairs, which covers more

# (part, what holds it, what pushes where in N, acceleration in g, most it may bend in mm)
ALL = 1e3
RIM = [((-ALL, -ALL, -45.1), (ALL, ALL, -43.3))]                        # the cover stands on its rim all round
STAND = [((x - 6, y - 6, -49.1), (x + 6, y + 6, -48.9)) for x, y in ((-183, -43), (-183, 56), (30, -43), (30, 56), (-22, 0))]      # the five feet
SEATS = ((-22, -15, -23.5), (-22, 15, -31), (18, -16, -23.5))          # of the optical core, 772 g with its centre of mass at x -49.6, y 0
ON_SEATS = np.linalg.solve(np.array([[1, 1, 1], [p[0] for p in SEATS], [p[1] for p in SEATS]], float), 0.772 * 9.81 * 100 * np.array([1, -49.6, 0.0]))
FLOOR = lambda x0, x1, y0, y1: ((x0, y0, -45.45), (x1, y1, -44.55))
LOADS = [
    dict(name="Thumb, 50 N on the top of the cover", part="cover", grid=1.5, held=RIM, push=[(((-81, -1, 51.5), (-71, 9, 52.8)), (0, 0, -50))], limit=2.0, look=(1, 1, -0.6)),
    dict(name="Thumb, 50 N on the front of the cover", part="cover", grid=1.5, held=RIM, push=[(((-115, -61.3, 5), (-105, -60.2, 15)), (0, 50, 0))], limit=2.0, look=(1, 1, -0.6)),
    dict(name="Base dropped flat, carrying everything", part="base", grid=1.0, held=STAND, g=(0, 0, -100), limit=2.0, look=(1, 1, -0.6),
         push=[*[(((x - 5, y - 5, z - 0.6), (x + 5, y + 5, z + 0.6)), (0, 0, -float(f))) for (x, y, z), f in zip(SEATS, ON_SEATS)],
               (FLOOR(-67, -37, -54, -28), (0, 0, -137)),                # pump in its cradle
               (FLOOR(-198, -161, -20, 54), (0, 0, -414)),               # battery in the service frame
               (FLOOR(-160, -118, -57, 65), (0, 0, -60)), (FLOOR(-200, -172, -50, -22), (0, 0, -98)), (FLOOR(-61, 37, -57, -43), (0, 0, -74)),      # fan, connector panel, screen panel
               (((-116.5, 50.6, -47.1), (2.5, 58, -45.9)), (0, 0, -157)),      # rear plate with the main board, in its pocket
               *[(FLOOR(*w), (0, 0, -883 * part)) for w, part in (((-204.1, 51.1, -61.1, -58), 0.33), ((-204.1, 51.1, 66, 69.1), 0.33),
                                                                 ((-204.1, -201, -58, 66), 0.17), ((48, 51.1, -58, 66), 0.17))]]),      # the cover on the rim
]
LOAD_NOTES = ["The optical core weighs 0.77 kg, the battery 0.36 kg, the pump 0.14 kg and the board with its plate 0.16 kg, from the drawn volumes",
              "The cover is milled aluminium", "The rubber feet are taken as rigid, which makes the drop harder"]

# For shaking.py. Materials by name, first match wins.
MATERIALS = [("not a part|^cable|^hose|^tube_|glue|focus_tape|tape|flow_coil|coil_sleeve|tee_|white|card_ribbon|usb_|_plug$|sensor_loom|pump_tie|lamp_", "skip"),
             ("^pump(_clip|_pad|_washer|_heat_pad|_nut|_screw)?$|^battery$", "skip"), ("foot", "rubber"), ("gasket|door_seal|card_light_seal", "foam"), ("putty|heat_pad|power_pad", "putty"),
             ("press|seal|oring|sleeve_|grommet|liner", "rubber"), ("aim_ball", "nylon"),
             ("wide_lens|focus_lens|sheet_lens|width_lens|mirror|filter$|front|rear|violet_filter|screen_window|lamp_window|^screen$", "glass"),
             ("^laser_(green|red|violet)|^lens_|gap|ring[123]|barb_chamber|power_socket$|data_socket|spacer|passage", "brass"),
             ("focus_ring", "resin"), ("top_tray|collar|rain_hat|service_frame|fan_lid|card_bracket|card_door|card_hood_lid|port_panel|screen_panel|screen_clamp|filter_rest|probe_cap", "petg"),
             ("flow_sensor|filter_|socket|plug|switch|button|antenna|^fan$|dust_screen|probe", "plastic"), ("board|sensor|^monitor$|^main_|screen_tail|light_tail", "board"),
             ("screw|nut|washer|diode|needle$|nozzle|outlet|inlet_tube|barb|vent|aim_|trap_tube|pump_clip", "steel"), (".*", "aluminium")]
