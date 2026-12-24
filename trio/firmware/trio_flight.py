"""Flight times through the three sheets against size: airflow simulation of the round 0.45 mm nozzle (flight.csv, density 1)."""
import pathlib
import numpy as np


def table():
    """size (um), and arrival at green, red and violet in samples"""
    a = np.genfromtxt(pathlib.Path(__file__).parent/"flight.csv", delimiter=",", names=True); a = a[np.isfinite(a["red_ns"])]
    um = np.geomspace(a["um"][0], a["um"][-1], 130); lg = np.log(a["um"])
    return um, np.stack([0*um, *(np.interp(np.log(um), lg, a[c])*3e-3 for c in ("red_ns", "violet_ns"))], 1)
