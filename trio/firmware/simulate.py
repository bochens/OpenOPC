"""Make the converter's samples for particles of known size, and run them through scatter.c.

Every particle crosses at a random place of the air stream, at its own air speed, with photon noise, the noise of the
sensors and amplifiers, stray light, converter steps and the limits of the sensors.
"""
import ctypes as ct, pathlib, subprocess, tempfile
import numpy as np
import design as D

KIND = ("small", "full", "unclear", "damaged"); FS = D.FS
lib = None


class Particle(ct.Structure):
    _fields_ = [("kind", ct.c_int), ("clipped", ct.c_bool), ("rough", ct.c_bool), ("time", ct.c_uint64), ("flight", ct.c_float*2), ("height", (ct.c_float*6)*3), ("um", ct.c_float), ("optical", ct.c_float), ("flight_um", ct.c_float), ("misfit", ct.c_float)]


def build():
    global lib
    so = pathlib.Path(tempfile.mkdtemp())/"scatter.so"
    subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-shared", "-fPIC", *(q for f in (".", "counter/core", "common") for q in ("-I", D.HERE/f)), *(D.HERE/f for f in ("scatter.c", "tables.c", "bench.c", "counter/core/spheres.c", "common/link.c")), "-lm", "-o", so], check=True)
    lib = ct.CDLL(str(so)); lib.bench_run.restype = ct.c_int
    lib.bench_use.restype = None; lib.bench_use.argtypes = [ct.c_void_p, ct.c_bool]; lib.bench_spheres.restype = ct.c_bool; lib.bench_spheres.argtypes = [ct.c_void_p, ct.c_int, ct.c_float, ct.c_int, ct.c_void_p]
    lib.bench_run.argtypes = [ct.c_void_p, ct.c_long, ct.c_float, ct.c_void_p, ct.c_int, ct.c_uint32*2]


def calibrate(samples, size):
    """calibration with test spheres (row `size` of trio_spheres), by the counter's own code. All later runs use it. Returns gap[2] and gain[3][6]"""
    use = np.ones(20, np.float32); lib.bench_use(use.ctypes.data, True)
    a = np.ascontiguousarray(samples.T, np.int16); out = (Particle*400000)(); lost = (ct.c_uint32*2)(); n = lib.bench_run(a.ctypes.data, a.shape[1], 1., ct.addressof(out), len(out), lost)
    assert lib.bench_spheres(ct.addressof(out), n, 1., size, use.ctypes.data), "the counter does not store this calibration"
    lib.bench_use(use.ctypes.data, False); return use


def count(samples, speed=1., most=400000):
    """all particles that scatter.c reports, as a structured array"""
    a = np.ascontiguousarray(samples.T, np.int16); out = (Particle*most)(); lost = (ct.c_uint32*2)()
    n = lib.bench_run(a.ctypes.data, a.shape[1], speed, ct.addressof(out), most, lost); assert n < most and lost[1] == 0
    dt = np.dtype([("kind", "i4"), ("clipped", "?"), ("rough", "?"), ("time", "u8"), ("flight", "f4", 2), ("height", "f4", (3, 6)), ("um", "f4"), ("optical", "f4"), ("flight_um", "f4"), ("misfit", "f4")], align=True)
    p = np.frombuffer(out, dt, n); p = p.astype([(k, "f8" if k == "time" else dt[k]) for k in dt.names]); p["time"] /= 256
    return p, lost[0]


class Air:
    """Light and noise of one case: good, expected or bad (see checks/sizing/common.py)."""

    def __init__(self, case="expected", index=lambda nm: 1.50 + 0j, density=1.5, farad=D.FARAD, grid=None):
        ch = [D.chain(s, case, f) for s, f in enumerate(farad)]; self.h = [c[0] for c in ch]; self.steady = np.array([c[2] for c in ch]); self.density = density
        self.cov = [D.alike(c[1], 64) for c in ch]
        self.shot = np.array([c[3]*np.trapezoid(abs(h)**2, D.Z.F) for c, h in zip(ch, self.h)])        # noise of a signal: variance per step of height
        self.um = np.geomspace(.05, 45, 500) if grid is None else grid
        self.light = np.log(np.maximum(D.steps(index, self.um)[0], 1e-9))      # size, colour, sensor, place
        self.size, self.arrive = D.arrival(); self.vary = None; self.tilt = np.deg2rad((.05, 0, -.05)); self.x = D.op.at[:, 0]        # vary(rng, particles): factor on each signal, [particle][colour][sensor]
        self.wide = np.geomspace(60e-9, 2200e-9, 200); self.fine = np.arange(-8e-6, 10e-6, FS**-1/24)
        self.shape = np.array([D.pulses(h, self.wide, self.fine) for h in self.h]); self.delay = self.fine[self.shape[1, np.searchsorted(self.wide, np.mean(D.SIGMA[:2]))].argmax()]*FS

    def noise(self, rng, n, c):
        """noise with the right likeness between neighbouring samples"""
        m = 1 << 18; r = np.zeros(m); r[:64] = self.cov[c]; r[-63:] = self.cov[c][:0:-1]; p = np.sqrt(np.maximum(np.fft.rfft(r).real, 0)); out = []
        for _ in range(-(-n//m)): out.append(np.fft.irfft(np.fft.rfft(rng.standard_normal(m))*p, m))
        return np.concatenate(out)[:n]

    def samples(self, rng, d, t, n, speed_spread=.003, bias=None):
        """d: sizes (um), t: time at the green sheet (samples). Returns samples and the true violet crossing"""
        da = np.clip(d*np.sqrt(self.density), self.size[0], self.size[-1]); lg = np.log(self.size); arr = np.array([np.interp(np.log(da), lg, self.arrive[:, j]) for j in range(3)]).T
        v = 1 + speed_spread*rng.standard_normal(len(d)); cross = t[:, None] + arr/v[:, None]
        place = rng.integers(self.light.shape[-1], size=len(d)); cross = cross + self.x[place][:, None]*1e-3*self.tilt/D.ins.speed*FS
        gap = np.diff(arr, axis=1); slow = np.stack([gap[:, 0]*1.02, (gap[:, 0] + gap[:, 1])/2, gap[:, 1]], 1)/7.5       # signal length: slower particles take longer
        width = np.hypot(np.array(D.SIGMA), (d*1e-6/4/D.ins.speed)[:, None])*slow      # a large particle also needs longer because of its own size
        grid, size = np.log(self.um), np.log(d)
        i = np.clip(np.searchsorted(grid, size) - 1, 0, len(grid) - 2)
        f = ((size - grid[i]) / (grid[i + 1] - grid[i]))[:, None, None]
        top = np.exp(self.light[i, :, :, place]*(1 - f) + self.light[i + 1, :, :, place]*f)
        if self.vary: top *= self.vary(rng, len(d))
        x = np.zeros((n, 6)); reach = np.arange(-23, 30)
        for j in range(3):
            w = np.clip(np.searchsorted(self.wide, width[:, j]), 0, len(self.wide) - 1); k = np.round(cross[:, j]).astype(int)[:, None] + reach
            tm = (k - cross[:, j][:, None])/FS; q = np.clip(np.round((tm - self.fine[0])*FS*24).astype(int), 0, len(self.fine) - 1); 
            ok = (k >= 0) & (k < n)
            for c in range(6): np.add.at(x[:, c], k[ok], (self.shape[c, w[:, None], q]*top[:, j, c][:, None])[ok])
        for c in range(6): x[:, c] += self.noise(rng, n, c) + np.sqrt(np.maximum(x[:, c], 0)*self.shot[c])*rng.standard_normal(n)
        x += self.steady + (0 if bias is None else bias)
        return np.clip(np.round(x), -32768, D.FULL).astype(np.int16), cross + self.delay


def pair_up(true_time, d, found, near=1.6):
    """index of the reported particle for every true one, or -1. Larger particles choose first"""
    order = np.argsort(found["time"]); ft = found["time"][order]; free = np.ones(len(ft), bool); out = np.full(len(d), -1)
    for i in np.argsort(-d):
        a, b = np.searchsorted(ft, (true_time[i] - near, true_time[i] + near)); j = [q for q in range(a, b) if free[q]]
        if j: k = min(j, key=lambda q: abs(ft[q] - true_time[i])); free[k] = False; out[i] = order[k]
    return out
