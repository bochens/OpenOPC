"""How different are the flight times of identical particles?

The earlier estimate guessed that air speed differs by 0.3 to 1 % between
particles. Here particles are followed along their own paths instead: air
flows into a cone towards its point, reaches full speed at the exit and then
turns straight. Particles away from the middle come in at an angle and fly
slightly slower downwards. Simplified flow: no friction at the walls, no
compression, air turning within a short distance of the exit.
"""
import numpy as np
from flight_time import MU, RHO_AIR, MFP

SIZES = (.3, .5, .7, 1., 2., 5.)


def fly(d_um, speed=100., flow=5e-6, cone=30., sample=.2, first=.2e-3, gap=.3e-3, rho=1000., n=21, step=.02):
    """Flight times (s) of n identical particles spread evenly over the sample air."""
    d = np.atleast_1d(np.asarray(d_um, float))[:, None]*1e-6
    c = np.cos(np.deg2rad(cone)); rj = np.sqrt(flow/np.pi/speed); re = rj/np.sqrt(2*(1 - c))
    hole = 1.07*rj; apex = hole/np.tan(np.deg2rad(cone)); turn = np.log(1.07)*apex      # exit hole, cone point, turning length
    part = (np.arange(n) + .5)/n*sample; th = np.arccos(1 - part*(1 - c))[None]
    r0 = 6*re; z = np.broadcast_to(apex - r0*np.cos(th), (d.size, n)).copy(); y = np.broadcast_to(r0*np.sin(th), z.shape).copy()
    tau = rho*d**2*(1 + MFP/d*(2.34 + 1.05*np.exp(-.39*d/MFP)))/18/MU

    def air(z, y):
        r = np.hypot(apex - z, y); inside = (r > re) & (z < apex)
        u = np.where(inside, speed*(re/r)**2, speed)
        slope = np.where(inside, y/np.maximum(apex - z, 1e-9), y/apex*np.exp(-np.maximum(z - (apex - re), 0)/turn))
        cz = 1/np.sqrt(1 + slope**2)
        return u*cz, -u*slope*cz
    vz, vy = air(z, y); t = np.zeros(z.shape); t1 = np.full(z.shape, np.nan); t2 = t1.copy()
    while np.isnan(t2).any():
        r = np.hypot(apex - z, y); v = np.hypot(vz, vy)
        h = step*np.where(z < apex - 1.3*re, r, .5*rj)/v
        uz, uy = air(z + vz*h/2, y + vy*h/2); re_p = RHO_AIR*np.hypot(uz - vz, uy - vy)*d/MU
        k = np.exp(-h*(1 + .15*re_p**.687)/tau); nz, ny = uz + (vz - uz)*k, uy + (vy - uy)*k
        dz = h*(vz + nz)/2; z2 = z + dz
        for goal, store in ((first, t1), (first + gap, t2)):
            hit = (z < goal) & (z2 >= goal); store[hit] = (t + h*(goal - z)/dz)[hit]
        y = y + h*(vy + ny)/2; z, vz, vy, t = z2, nz, ny, t + h
    return t2 - t1


def errors(timing_ns, unsteady, **kw):
    """Flight time (us), path spread (%), dlnT/dlnD and size error (%) for each unsteadiness of the air."""
    t = fly(SIZES, **kw); up = fly([1.03*d for d in SIZES], **kw); m = t.mean(1); slope = np.log(up.mean(1)/m)/np.log(1.03)
    path = t.std(1)/m; clock = np.asarray(timing_ns)*1e-9/m
    return m*1e6, 100*path, slope, [100*np.sqrt(path**2 + clock**2 + x**2)/slope for x in unsteady]


CLOCK = np.array([6.7, 1.2, .6, .4, .3, .2])      # ns, at 100 m/s, new light sheet and sensors
UNSTEADY = (0., .001, .003, .01)                  # guesses: how evenly the pump pulls
CASES = [(v, hole, f, first, gap, cone) for v, hole, f, first, gap, cone in (
    (100, .25, .2, .2, .3, 30), (100, .25, .1, .2, .3, 30), (100, .25, .1, .15, .3, 30), (100, .25, .1, .1, .3, 30), (100, .25, .1, .1, .2, 30),
    (100, .25, .1, .15, .2, 30), (100, .25, .1, .15, .2, 45), (100, .20, .1, .15, .2, 30), (130, .20, .1, .15, .2, 30), (150, .20, .1, .15, .2, 30),
    (150, .20, .1, .1, .2, 30), (150, .20, .1, .15, .3, 30), (150, .25, .1, .15, .2, 30), (150, .20, .05, .15, .2, 30), (100, .20, .2, .15, .2, 30), (150, .20, .2, .15, .2, 30))]


def one(case):
    v, hole, f, first, gap, cone = case; flow = np.pi/4*(hole*1e-3)**2*v
    return errors(CLOCK*np.sqrt(v/100), UNSTEADY, speed=float(v), flow=flow, cone=float(cone), sample=f, first=first*1e-3, gap=gap*1e-3)


if __name__ == "__main__":
    from multiprocessing import Pool
    from common import write
    rows = []
    with Pool(4) as p:
        for case, (m, path, slope, total) in zip(CASES, p.map(one, CASES, chunksize=1)):
            v, hole, f, first, gap, cone = case; flow = np.pi/4*hole**2*v
            print(f"\n{v} m/s, hole {hole} mm, cone {cone}, sheets at {first} and {first+gap:.2f} mm: flow {flow:.1f}, sample {f*flow:.2f} cm3/s, {.5*RHO_AIR*v**2/1e3:.1f} kPa")
            print("  size", SIZES, "\n  flight us", m.round(3), "path spread %", path.round(3), "slope", slope.round(3))
            for x, e in zip(UNSTEADY, total): print(f"  size error %, air unsteady by {100*x:.1f} %:", e.round(1))
            rows += [[*case, d, float(m[i]), float(path[i]), float(slope[i]), *[float(e[i]) for e in total]] for i, d in enumerate(SIZES)]
    write("air_paths", ["m_per_s", "hole_mm", "sample_share", "first_sheet_mm", "gap_mm", "cone_deg", "d_um", "flight_us", "path_spread_pct", "slope",
                        *[f"size_err_pct_air_{100*x:.1f}pct" for x in UNSTEADY]], rows)
