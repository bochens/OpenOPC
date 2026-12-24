"""OpenOPC Light with the hose fitting in place of the inlet funnel. The rest is the same as in light.py.

There is no full STEP file of this version in the repository, only light/cad/hose_fitting.step. Pass the assembly with --step.
"""
from . import light
from .light import *  # noqa: F401,F403
from .light import Z

HOLD = "Countersunk screw #33", "Countersunk screw #34"
WHERE = {**light.WHERE, HOLD[0]: (-11.8, 0.0, 44.0), HOLD[1]: (11.8, 0.0, 44.0)}
SOFT = [*light.SOFT, "Short hose #9"]
FITTING = [
    ("hose fitting screws", [*HOLD], [(Z, 30)], Z, ["Cover"]),
    ("hose fitting with its tube", ["Hose fitting", "Hose tube, 1/4 inch steel"], [(Z, 40)], None, []),
]
at = next(k for k, step in enumerate(light.STEPS) if step[1] == ["Inlet funnel"])
STEPS = [*light.STEPS[:at], *FITTING, *light.STEPS[at + 1:]]
PRINTED = {name: how for name, how in light.PRINTED.items() if name != "Inlet funnel"}
PRINTED["Hose fitting"] = ("SLA", (0, 0, 1))

# A hose pulled sideways with 20 N at the top of its tube, 75.5 mm above the beam. The tube turns in its 8 mm socket: 67 N at the socket's
# top one way, 47 N at its bottom the other way. The fitting tips over the far edge of its flange and hangs on its screws.
HEADS = [((-14.8, -3, 46), (-8.8, 3, 60)), ((8.8, -3, 46), (14.8, 3, 60))]
TOP, BOTTOM = ((-3.6, -3.6, 57), (3.6, 3.6, 59.6)), ((-3.6, -3.6, 51), (3.6, 3.6, 53.5))
LOADS = [
    *light.LOADS,
    dict(name="Hose pulled 20 N along the box", part="Hose fitting", grid=0.5, held=[*HEADS, ((10.5, -8, 44), (14.9, 8, 46.6))],
         push=[(TOP, (67, 0, 0)), (BOTTOM, (-47, 0, 0))], limit=1.0),
    dict(name="Hose pulled 20 N across the box", part="Hose fitting", grid=0.5, held=[*HEADS, ((-8, 10.5, 44), (8, 14.9, 46.6))],
         push=[(TOP, (0, 67, 0)), (BOTTOM, (0, -47, 0))], limit=1.0),
    dict(name="Cover, hose pulled 20 N across the box", part="Cover", grid=1.0, held=light.RIM, limit=2.0, look=(1, 1, -0.6),
         push=[(((-14.8, -3, 42), (-8.8, 3, 45.1)), (0, 0, 21)), (((8.8, -3, 42), (14.8, 3, 45.1)), (0, 0, 21)), (((-8, 11, 42), (8, 14.9, 45.1)), (0, 0, -42))]),
]
