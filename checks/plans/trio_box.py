"""What the mechanical checks need to know about the box of OpenOPC Trio, once the cover and the optical core are out (see trio.py):
boards, pump, fan, service frame and panels, taken apart down to the base."""
import numpy as np

from plans import trio

STEP_FILE = trio.STEP_FILE
SKIP = [*trio.SKIP, *[n for _, names, *_ in trio.STEPS for n in names]]          # what trio.py has taken out already
THREADS, GIVE, SOFT, MEANT = trio.THREADS, trio.GIVE, trio.SOFT, trio.MEANT
X, Y, Z = np.eye(3)
few = trio.few

SCREEN = ["screen_panel", "antenna", "button1", "button2", "button3", "screen_seal", "screen_window", "screen_board", "screen_board_parts", "screen_board_plugs",
          "screen_tail", "light_tail", "screen", "screen_clamp", *few("clamp_screw", 2)]
CARD = ["card_bracket", "card_board", "card_board_parts", "card_board_plugs", *few("card_screw", 3), "card_hood_lid", *few("hood_screw", 2), "card_light_seal"]
REAR = ["board_frame", "heat_pad", "main_board", "main_capacitors", "main_chips", "main_dark_plugs", "main_metal", "main_plugs", "main_resistors", *few("board_screw", 4)]
FRAME = ["service_frame", "dust_screen", "power_plate", "power_fins", "port_panel", "power_socket", "data_socket", "lamp_laser", "lamp_power", "main_switch",
         "panel_seal", "probe_seal", "probe_socket"]

# In the reverse of building it
STEPS = [
    ("rear plate screws, from below", few("frame_screw", 5), [(-Z, 25)], -Z, ["board_frame", "base"]),
    ("rear plate with the main board", REAR, [(Z, 110)], None, []),
    ("card holder screws, from below", few("card_base_screw", 2), [(-Z, 25)], -Z, ["card_bracket", "base"]),
    ("card holder with the card and radio board", CARD, [(Z, 110)], None, []),
    ("screen panel screws, from below", few("screen_screw", 2), [(-Z, 25)], -Z, ["screen_panel", "base"]),
    ("screen panel with screen, buttons and antenna", SCREEN, [(Z, 110)], None, []),
    ("jet filter, out of its rest", ["filter_jet"], [(Z, 60)], None, ["filter_rest"]),
    ("screws of the filter rest, from below", few("rest_screw", 2), [(-Z, 25)], -Z, ["filter_rest", "base"]),
    ("rest of the jet filter", ["filter_rest"], [(Z, 60)], None, []),
    ("screw of the pump clip, from below", ["pump_screw"], [(-Z, 25)], -Z, ["pump_clip", "pump_nut", "pump_washer", "pump_cradle", "base"]),
    ("clip over the pump", ["pump_clip", "pump_nut", "pump_washer"], [(Z, 70)], None, ["pump"]),
    ("pump: up, towards the screen end, up", ["pump"], [(Z, 10), (X, 10), (Z, 70)], None, []),
    ("screws of cradle and stop, from below", [*few("cradle_screw", 2), "stop_screw"], [(-Z, 25)], -Z, ["pump_cradle", "pump_stop", "base"]),
    ("pump cradle, stop and pads", ["pump_cradle", "pump_heat_pad", "pump_pad", "pump_stop"], [(Z, 25), (X, 20), (Z, 60)], None, []),
    ("power board screws", few("power_screw", 4), [(Y, 20)], Y, ["power_board", "power_plate", "power_pad"]),
    ("power board: off its plate, then up", ["power_board", "power_board_parts", "power_board_plugs", "power_sockets"], [(Y, 8), (Z, 90)], None, []),
    ("fan lid screws", few("lid_screw", 2), [(Z, 20)], Z, ["fan_lid", "service_frame"]),
    ("lid over the fan", ["fan_lid"], [(Z, 60)], None, []),
    ("fan", ["fan"], [(Z, 60)], None, []),
    ("service frame screws, from below", few("frame_base_screw", 6), [(-Z, 25)], -Z, ["service_frame", "base"]),
    ("connector panel screws, from below", few("panel_screw", 3), [(-Z, 25)], -Z, ["port_panel", "base"]),
    ("service frame with the connector panel", FRAME, [(Z, 110)], None, []),
    ("cover seal", ["gasket"], [(Z, 20)], None, []),
]
KEEP_AFTER = ""

PRINTED, FITS, LOADS = {}, [], []          # printing and loads are in trio.py
