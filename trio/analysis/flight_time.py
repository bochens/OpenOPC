"""Aerodynamic sizing: how much does a particle lag behind speeding-up air?

Air is squeezed through a small cone and then crosses two laser sheets. Heavy
or large particles arrive slower. The flight time between the sheets gives
aerodynamic diameter; with the optical diameter that gives density.
One-dimensional flow, spheres, drag from Schiller-Naumann with slip correction.
"""
import numpy as np

MU, RHO_AIR, MFP = 1.81e-5, 1.2, 0.066e-6
FLOW = 5e-6                 # m3/s through the nozzle: 1 sample + 4 clean air
FIRST, GAP = 0.2e-3, 0.3e-3 # first sheet after the exit, distance between sheets
TIME_ERR = 5e-9             # assumed error of one flight time, s
OPTICAL_ERR = 0.03          # assumed error of the optical diameter


def flight_time(d_um, rho, exit_speed, half_angle=30.):
    dn = np.sqrt(4*FLOW/(np.pi*exit_speed)); d = np.asarray(d_um, float)*1e-6
    slope = np.tan(np.deg2rad(half_angle)); length = (3e-3 - dn)/2/slope
    cc = 1 + MFP/d*(2.34 + 1.05*np.exp(-0.39*d/MFP)); tau = rho*d**2*cc/(18*MU)
    air = lambda x: 4*FLOW/np.pi/(dn + 2*slope*np.maximum(-x, 0))**2
    # equal steps in log distance to the exit resolve the fast part
    x = np.concatenate([-np.geomspace(length, dn/400, 4000), np.linspace(-dn/400, FIRST + GAP, 1200)[1:]])
    v = np.full(d.shape, air(x[0])); t = np.zeros(d.shape); t1 = None
    for a, b in zip(x[:-1], x[1:]):
        h = b - a; u = air((a + b)/2)
        re = RHO_AIR*abs(u - v)*d/MU; k = (1 + .15*re**.687)/tau
        dt = h/v
        for _ in range(3):
            new = u + (v - u)*np.exp(-k*dt); dt = h/((v + new)/2)
        if a < FIRST <= b: t1 = t + dt*(FIRST - a)/h
        v = new; t = t + dt
    return t - t1


if __name__ == "__main__":
    D = np.array([.2, .3, .5, .7, 1., 1.5, 2., 3., 5., 8.])
    print("size um      ", *[f"{d:6.1f}" for d in D])
    for speed in (3.5, 25, 50, 100, 150):
        t = flight_time(D, 1000, speed); e = .02
        dt_dd = np.log(flight_time(D*(1 + e), 1000, speed)/t)/np.log(1 + e)
        dt_dr = np.log(flight_time(D, 1000*(1 + e), speed)/t)/np.log(1 + e)
        size = 100*TIME_ERR/t/dt_dd
        dens = 100*np.hypot(TIME_ERR/t, OPTICAL_ERR*dt_dd)/dt_dr
        dn = np.sqrt(4*FLOW/(np.pi*speed))*1e3
        print(f"\n{speed} m/s, nozzle {dn:.2f} mm, scatter signal {40/speed:.2f} us, pressure drop {.5*RHO_AIR*speed**2/1000:.2f} kPa")
        print("slower than air %", *[f"{100*(1 - GAP/speed/a):6.1f}" for a in t])
        print("aero size err % ", *[f"{v:6.1f}" for v in size])
        print("density err %   ", *[f"{v:6.0f}" for v in dens])
