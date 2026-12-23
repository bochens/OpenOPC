"""Flight times through the three sheets against size, from trio/analysis/trio.py. Runs as its own program, because
two files in this repository are called trio.py."""
import pathlib, subprocess, sys
import numpy as np
HERE = pathlib.Path(__file__).resolve().parent
SIZES = np.geomspace(.2, 14, 120)


def table():
    out = subprocess.run([sys.executable, str(HERE/"trio_flight.py")], capture_output=True, text=True, check=True).stdout
    a = np.array([[float(x) for x in l.split()] for l in out.splitlines()]); return a[:, 0], a[:, 1:]


if __name__ == "__main__":
    sys.path.insert(0, str(HERE.parent/"analysis"))
    import trio as T
    t = T.fly(SIZES, 80., (.15e-3, .35e-3, .55e-3), np.pi/4*.2e-3**2*80., n=5).mean(1)*3e6
    for d, r in zip(SIZES, t): print(d, *r)
