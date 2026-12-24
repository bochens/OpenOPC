"""Trio's light, sensors and noise, as the converter sees them. Used to make tables.c and to test scatter.c.

Light and noise come from the shared sizing test (checks/sizing), flight times from trio/analysis.
VIOLET=plain in the environment is the build with a plain violet photodiode and no high voltage.
"""
import pathlib, sys
import numpy as np

HERE = pathlib.Path(__file__).resolve().parent; ROOT = pathlib.Path(__import__("os").environ.get("OPENOPC", HERE.parent.parent))
sys.path[:0] = [str(ROOT/"checks/sizing"), str(ROOT/"checks/sizing/instruments"), str(ROOT/"trio/analysis")]
import common as C                       # noqa: E402  the sizing test's rules
import sizing as Z                       # noqa: E402
import trio as shared                    # noqa: E402
ins = shared.ins
OHM = np.array([d["rf"] for d in ins.detectors])[[1, 2, 3, 4, 5, 0]]; FARAD = (.8e-12, *[.3e-12]*5)
# first amplifier of each sensor board. The ring's capacitor makes it as fast as the 45 degree sensor (75k x 0.8 pF = 200k x 0.3 pF)
STEP = 2*4.096/65536/2.74/OHM            # A at the first amplifier for one converter step
FULL = 1.45*2.74/(2*4.096/65536)         # steps at which the first amplifier is at its limit
FS = ins.sample_hz
ORDER = [1, 2, 3, 4, 5, 0]               # scatter.h order: ring, 45, 90, 135, tilted, violet
op = Z.Optics(ins)
SIGMA = [l["thick_um"]*1e-6/2/ins.speed for l in ins.lasers]          # s, green red violet


def steps(index, sizes):
    """Peak height of a signal, converter steps before any filter: [index][size][colour][sensor][place]"""
    t = op.table(index, sizes); out = np.zeros((*t.shape[:2], 3, 6, t.shape[3]))
    for c, (i, j) in enumerate(op.channels):
        s = ORDER.index(i)
        out[:, :, j, s] = t[:, :, c]*ins.detectors[i].get("gain", 1)/STEP[s]
    return out


def chain(sensor, case="expected", farad=None):
    """filter response, and noise power (steps^2/Hz) at the converter without particles, for one sensor"""
    d = ins.detectors[ORDER[sensor]]; case = C.CASES[case]; i = ORDER[sensor]; g, x = d.get("gain", 1.), d.get("excess", 1.)
    seen = [q for q in ins.lasers if d["amps"].get(q["name"], 0) > 0]; rule = [q["power_w"]*case["stray"]*op.catch[i] for q in seen]
    stray = max(sum(rule), case["traced"]*d["stray_traced_w"]); steady = sum(w*d["amps"][q["name"]] for w, q in zip(rule, seen))*stray/sum(rule) + 1e-9/g
    F, W = Z.F, Z.W; rf, cf, cin = OHM[sensor], farad or FARAD[sensor], d["cin"]
    h = 1/(1 + 1j*W*rf*cf)
    for p in (*d["poles"], d["gbw"]*cf/(cf + cin)): h = h/(1 + 1j*F/p)
    n = (2*C.Q*steady*x*g*g + 10**(case["flicker"]/10)*(steady*g)**2 + 4*C.KB*C.KELVIN/rf + d["en"]**2*(1 + (W*rf*(cin + cf))**2)/rf**2)/STEP[sensor]**2
    return h, n*abs(h)**2, steady*g/STEP[sensor], 2*C.Q*x*g/STEP[sensor]


def pulses(h, sigmas, t):
    """signals of height 1 and these lengths after the filter, at times t (s): [length][time]"""
    F = Z.F; w = np.gradient(F); w[0], w[-1] = (F[1] - F[0])/2, (F[-1] - F[-2])/2; s = np.asarray(sigmas)[:, None]; a = s*np.sqrt(2*np.pi)
    spec = np.exp(-2*(np.pi*F*s)**2)*h*w; out = np.empty((len(s), len(t)))
    for i in range(0, len(t), 64): e = np.exp(2j*np.pi*np.outer(F, t[i:i + 64])); out[:, i:i + 64] = spec.real@e.real - spec.imag@e.imag
    return 2*a*out + 2*F[0]*a*abs(h[0])


def alike(power, lags):
    """noise at the converter: covariance between samples `lags` apart, steps^2, with the converter's own noise"""
    r = np.array([np.trapezoid(power*np.cos(2*np.pi*Z.F*k/FS), Z.F) for k in range(lags)])
    r[0] += (58e-6/(2*4.096/65536))**2; return r                       # 58 uV: 94 dB converter


def arrival():
    """flight-time size (um), and arrival at each sheet after green, in samples"""
    import trio_flight
    return trio_flight.table()
