"""OpenOPC Light with the hose fitting in place of the inlet funnel. The rest is the same as in light.py.

There is no full STEP file of this version in the repository, only light/cad/hose_fitting.step. Pass the assembly with --step.
"""
from . import light
from .light import *  # noqa: F401,F403
from .light import Z, screw

WHERE = {**light.WHERE, screw(33): (-11.8, 0.0, 45.6), screw(34): (11.8, 0.0, 45.6)}
SOFT = [*light.SOFT, "Short hose #7"]
FITTING = [
    ("hose fitting screws", [screw(33), screw(34)], [(Z, 30)], Z, ["Cover"]),
    ("hose fitting with its tube", ["Hose fitting", "Hose tube, 1/4 inch steel"], [(Z, 40)], None, []),
]
at = next(k for k, step in enumerate(light.STEPS) if step[1] == ["Inlet funnel"])
STEPS = [*light.STEPS[:at], *FITTING, *light.STEPS[at + 1:]]
PRINTED = {name: how for name, how in light.PRINTED.items() if name != "Inlet funnel"}
PRINTED["Hose fitting"] = ("SLA", (0, 0, 1))
