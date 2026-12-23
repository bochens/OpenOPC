"""Keeping the two-sheet gap and the air speed honest in the field.

1. A glass prism splits the two colours by a fixed angle, so one shared lens
   sets the gap. How much does the gap move, compared with a tilting mirror?
2. Particles near 0.3 um follow the air, so their flight time measures
   gap / air speed directly. What error is left after using them?
"""
import numpy as np
from flight_time import flight_time, TIME_ERR

F, GAP = 50., 0.3                 # shared lens focal length and sheet gap, mm
B, C = [1.34533359, .209073176, .937357162], [.00997743871, .0470450767, 111.886764]  # Schott F2 glass


def index(um): return np.sqrt(1 + sum(b*um**2/(um**2 - c) for b, c in zip(B, C)))


def gap(apex, inc, violet=.405, red=.638):
    dev = lambda n: inc + np.arcsin(n*np.sin(apex - np.arcsin(np.sin(inc)/n)))
    return F*(dev(index(violet)) - dev(index(red)))


if __name__ == "__main__":
    lo, hi = .01, .5; face = lambda a: np.arcsin(index(.51)*np.sin(a/2))
    for _ in range(60):
        a = (lo + hi)/2; lo, hi = (a, hi) if gap(a, face(a)) < GAP else (lo, a)
    i = face(a); pct = lambda g: 100*(g/GAP - 1)
    print(f"prism apex {np.rad2deg(a):.1f} deg")
    print(f"gap change, prism turned 1 mrad       {pct(gap(a, i + 1e-3)):7.3f} %")
    print(f"gap change, mirror turned 0.1 mrad    {200e-4*F/GAP:7.3f} %")
    print(f"gap change, both lasers 10 C warmer   {pct(gap(a, i, .4056, .640)):7.3f} %  (0.06 and 0.2 nm per C)")
    print(f"gap change, violet laser 5 nm off     {pct(gap(a, i, .410)):7.3f} %")

    D = np.array([.5, .7, 1., 2.]); t = flight_time(D, 1000, 100)
    slope = np.log(flight_time(D*1.02, 1000, 100)/t)/np.log(1.02)
    print("\naerodynamic size", *[f"{d:6.1f}" for d in D], "um")
    for name, drift in (("0.5% drift, not corrected", .005), ("2% drift, not corrected", .02)):
        print(f"{name:32s}", *[f"{100*drift/s:6.1f}" for s in slope], "% size error")
    ref = np.array([flight_time(np.array([.3]), r, 100)[0] for r in (1000, 1400, 1800)])
    ref_err = np.hypot(TIME_ERR/ref[1]/10, (ref[2] - ref[0])/2/ref[1])  # 100 particles, unknown density
    print(f"{'corrected with 100 small ones':32s}", *[f"{100*ref_err/s:6.1f}" for s in slope], "% size error")
    print(f"lag of 0.3 um particles at 1.0, 1.4 and 1.8 g/cm3: {np.round(100*(1 - GAP*1e-5/ref), 3)} %")
