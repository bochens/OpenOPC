"""One sizing test for every OpenOPC instrument. The rules are in SIZING.md and common.py.

    python sizing.py nano|micro|light|trio|my_version.py [--save DIR] [--file VERSION] [--quick]

Axes for every instrument: the laser runs along +x, the air along z, y is across both, and the
crossing is the origin.
"""
import argparse
import importlib.util
import json
import math
import pathlib
import sys

import numpy as np
from scipy.special import ndtr

import common as C
import scatter as S

DIRS = S.sphere(60000)
F = np.geomspace(1e3, 2e8, 6000)                       # Hz
W = 2 * np.pi * F


# ---- light ---------------------------------------------------------------------------------------
class Optics:
    """Current in amperes from every detector and laser, for any particle and place in the air."""

    def __init__(self, ins):
        self.ins = ins
        self.at = C.places(ins.stream_mm, getattr(ins, "stream_along_mm", None))
        self.w, self.catch = [], []
        for d in ins.detectors:
            if "map" in d:
                z = np.load(pathlib.Path(__file__).parent / "instruments" / d["map"])
                if len(z["at"]) != len(self.at) or abs(z["at"] - self.at).max() > 1e-6:
                    raise SystemExit("the light map was made for other places")
                w = z["w1"], z["w2"]
            else:
                w = S.weights(DIRS, [d["sees"](DIRS, p) for p in self.at], (0, 0, 1))
            self.w.append(w)
            self.catch.append((w[0] + w[1]).sum(1).mean() / (4 * math.pi))
        self.channels = [(i, j) for i, d in enumerate(ins.detectors) for j, l in enumerate(ins.lasers) if d["amps"].get(l["name"], 0) > 0]
        self.names = [f"{ins.detectors[i]['name']}, {ins.lasers[j]['name']}" if len(self.channels) > 1 else ins.detectors[i]["name"] for i, j in self.channels]

    def bright(self, j):
        """W/um2 at every place for laser j."""
        l = self.ins.lasers[j]
        w = l["thick_um"]
        peak = 2 * l["power_w"] / (math.pi * l["across_mm"] * 1e3 * w)
        far = math.pi * w**2 / (l["nm"] * 1e-3) * 1e-3
        return peak * np.exp(-2 * (self.at[:, 1] / l["across_mm"])**2) / np.sqrt(1 + (self.at[:, 0] / far)**2)

    def table(self, index, sizes):
        """Peak photocurrent before any gain or filter, A, [index][size][channel][place]. index(nm) gives an array."""
        out = None
        for j in sorted({j for _, j in self.channels}):
            l = self.ins.lasers[j]
            m = np.atleast_1d(index(l["nm"]))
            if out is None:
                out = np.zeros((len(m), len(sizes), len(self.channels), len(self.at)))
            b = self.bright(j)
            mine = [(c, i) for c, (i, jj) in enumerate(self.channels) if jj == j]
            w1, w2 = (np.concatenate([self.w[i][k] for _, i in mine]) for k in (0, 1))
            for s, d in enumerate(sizes):
                x = S.cross_section(d, m, l["nm"], w1, w2).reshape(len(m), len(mine), len(self.at))
                for q, (c, i) in enumerate(mine):
                    out[:, s, c] = x[:, q] * b * self.ins.detectors[i]["amps"][l["name"]]
        return out


# ---- noise ----------------------------------------------------------------------------------------
class Chain:
    """What one filter does to the noise and to a scatter signal of height 1."""

    def __init__(self, h, parts, sigma_t):
        flash = np.exp(-2 * (math.pi * F * sigma_t)**2)            # a scatter signal of height 1, divided by its area
        area = sigma_t * math.sqrt(2 * math.pi)
        t = np.linspace(-8, 16, 1500) * sigma_t
        out = 2 * area * np.array([np.trapezoid((h * flash * np.exp(1j * W * u)).real, F) for u in t]) + 2 * F[0] * area * abs(h[0])
        self.h, self.parts, self.kept = h, parts, out.max()
        self.wide = (out > out.max() / 2).sum() * (t[1] - t[0]) / 2.355         # width of the filtered scatter signal, as a sigma
        p = sum(parts.values()) * abs(h)**2
        self.power = p
        self.noise = math.sqrt(np.trapezoid(p, F)) / self.kept                  # A, as a scatter height
        self.share = {k: float(np.trapezoid(v * abs(h)**2, F) / np.trapezoid(p, F)) for k, v in parts.items()}
        self.ups = math.sqrt(np.trapezoid(F**2 * p, F) / np.trapezoid(p, F))    # times per second that the noise crosses zero upwards


class Speeds:
    """How much of a scatter signal's height a filter keeps, and how wide it gets, for particles slower or faster than the mean."""

    def __init__(self, ins, sigma_t, chain):
        low, high = getattr(ins, "speed_range", (ins.speed, ins.speed))
        self.v = np.geomspace(low, high, 9) if high > low else np.array([low, low * 1.001])
        c = [Chain(chain.h, chain.parts, sigma_t * ins.speed / v) for v in self.v]
        self.kept, self.wide = np.array([x.kept for x in c]) / chain.kept, np.array([x.wide for x in c])

    def __call__(self, v):
        return np.interp(v, self.v, self.kept), np.interp(v, self.v, self.wide)


def draw_speeds(ins, u):
    """Speeds between the slowest and the fastest place in the stream, with the right mean. u are random numbers from 0 to 1."""
    low, high = getattr(ins, "speed_range", (ins.speed, ins.speed))
    if high <= low:
        return np.full(len(u), float(ins.speed))
    top = min(max((3 * ins.speed - low - high - low) / (high - low), 0.0), 1.0)             # where a triangle has its peak
    return low + (high - low) * np.where(u < top, np.sqrt(u * top), 1 - np.sqrt((1 - u) * (1 - top)))


class Channel:
    """One detector looking at one laser's scatter signal: noise, threshold, and one filter for finding and one for measuring."""

    def __init__(self, op, c, case):
        ins, (i, j) = op.ins, op.channels[c]
        d, l = ins.detectors[i], ins.lasers[j]
        self.sigma_t = l["thick_um"] * 1e-6 / 2 / ins.speed
        seen = [q for q in ins.lasers if d["amps"].get(q["name"], 0) > 0]
        self.alone = len(seen) == 1
        rule = [q["power_w"] * case["stray"] * op.catch[i] for q in seen]
        self.stray_w = max(sum(rule), case["traced"] * d.get("stray_traced_w", 0))
        gain, self.excess = d.get("gain", 1.0), d.get("excess", 1.0)
        steady = sum(w * d["amps"][q["name"]] for w, q in zip(rule, seen)) * self.stray_w / sum(rule) + d.get("dark_a", 1e-9) / gain
        rf, cf, cin = d["rf"], d["cf"], d["cin"]
        parts = {"light": 2 * C.Q * steady * self.excess + 0 * F, "flicker": 10**(case["flicker"] / 10) * steady**2 + 0 * F,
                 "amplifier": (4 * C.KB * C.KELVIN / rf + d["en"]**2 * (1 + (W * rf * (cin + cf))**2) / rf**2) / gain**2}
        h = 1 / (1 + 1j * W * rf * cf)
        for p in (*d["poles"], d["gbw"] * cf / (cf + cin)):         # the last one is the amplifier's own speed limit
            h = h / (1 + 1j * F / p)
        parts["converter"] = 2 * (d.get("adc_a", 0) / gain)**2 / ins.sample_hz / np.maximum(abs(h)**2, 1e-6)
        box = lambda n: np.sinc(F * n / ins.sample_hz) * (F < ins.sample_hz)          # running average of n samples
        if ins.find == "matched":
            best = np.exp(-2 * (math.pi * F * self.sigma_t)**2) * np.conj(h) / (abs(h)**2 * sum(parts.values())) * h
            self.find = self.measure = Chain(best / abs(best).max(), parts, self.sigma_t)
        else:
            self.find = Chain(h * np.prod([box(n) for n in ins.find], axis=0), parts, self.sigma_t)
            self.measure = Chain(h * np.prod([box(n) for n in ins.measure], axis=0), parts, self.sigma_t)
        self.find_at, self.measure_at = (Speeds(ins, self.sigma_t, x) for x in (self.find, self.measure))
        self.widths = math.sqrt(2 * math.log(min(self.find.ups, ins.sample_hz / 2) * C.FALSE_SECONDS))
        self.trigger = max(self.widths * self.find.noise, getattr(ins, "floor_a", 0) / self.find.kept)       # A, as a scatter height
        # steady stray light uses up part of the range. Nothing left means that the detector is blind
        self.room = 1 - steady * gain / d["full_a"]
        self.full = max(self.room, 1e-9) * d["full_a"] / gain


# ---- from height to size ----------------------------------------------------------------------------
def rising(y):
    """Closest curve that never falls (pool neighbours that go the wrong way)."""
    v, w = [], []
    for q in y:
        v.append(q), w.append(1)
        while len(v) > 1 and v[-2] > v[-1]:
            a, b = v.pop(), w.pop()
            v[-1], w[-1] = (v[-1] * w[-1] + a * b) / (w[-1] + b), w[-1] + b
    return np.repeat(v, w) + 1e-4 * np.arange(len(y))


class TableSizer:
    """One signal. Size is read from the average height of an outdoor particle."""

    def __init__(self, op, chans, outdoor):
        self.c = op.ins.size_channel
        self.y = rising(np.log(outdoor[:, self.c].mean(1)))

    def __call__(self, heights, noise, full):
        return np.exp(np.interp(np.log(np.clip(heights[:, self.c], 1e-30, full[self.c])), self.y, np.log(C.GRID)))


class FitSizer:
    """Several signals. Finds every size and index that could give them, and takes the average size.

    Below the instrument's fit_from the size is read from one signal, as TableSizer does: with only one signal above the
    noise the index is unknown, and the average over all of them comes out too large."""
    FLOOR = 0.08                                       # each signal is trusted to 8% at best

    def __init__(self, op, chans, outdoor):
        self.one, self.fit_from = TableSizer(op, chans, outdoor), op.ins.fit_from
        self.d = C.GRID
        n, k = np.meshgrid(np.arange(1.37, 1.64, 0.02), (0, 0.005, 0.05))       # outdoor particles fall between two steps
        m = (n + 1j * k).ravel()
        self.model = np.log(op.table(lambda nm: m, self.d).mean(3)).transpose(2, 1, 0).reshape(len(op.channels), -1)
        # a signal at its limit fits every size that would also reach the limit
        self.model = np.minimum(self.model, np.log([c.full for c in chans])[:, None]).astype(np.float32)

    def __call__(self, heights, noise, full):
        out = np.zeros(len(heights))
        one = self.one(heights, noise, full)
        ld = np.repeat(np.log(self.d), self.model.shape[1] // len(self.d)).astype(np.float32)
        for a in range(0, len(heights), 500):
            h = np.minimum(heights[a:a + 500], full)
            y = np.log(np.maximum(h, noise))
            v = self.FLOOR**2 + (noise / np.maximum(h, noise))**2
            y, w = y.astype(np.float32), (1 / v).astype(np.float32)
            chi = (y**2 * w).sum(1)[:, None] - 2 * (y * w) @ self.model + w @ self.model**2
            p = np.exp(-(chi - chi.min(1)[:, None]) / 2)
            out[a:a + 500] = np.exp((p @ ld) / p.sum(1))
        return np.where(one < self.fit_from, one, out)


# ---- the tests ----------------------------------------------------------------------------------------
class Run:
    def __init__(self, op, tables, case, rng):
        self.op, self.tables, self.rng = op, tables, rng
        self.ch = [Channel(op, c, case) for c in range(len(op.channels))]
        self.noise = np.array([c.measure.noise for c in self.ch])
        self.full = np.array([c.full for c in self.ch])
        self.sizer = {"table": TableSizer, "fit": FitSizer}[op.ins.size_rule](op, self.ch, tables[C.TABLE])
        # the detector that sees the smallest outdoor particle starts a count. It must see one scatter signal per particle, so one laser
        can = [c for c in range(len(self.ch)) if self.ch[c].alone]
        s = [np.interp(math.log(self.ch[c].trigger), rising(np.log(tables[C.TABLE][:, c].mean(1))), C.GRID) for c in can]
        self.t = can[int(np.argmin(s))]

    def found(self, kind):
        """Share of particles counted at every size."""
        c = self.ch[self.t]
        keep = c.find_at(draw_speeds(self.op.ins, (np.arange(12) + 0.5) / 12))[0]
        return ndtr((self.tables[kind][:, self.t][..., None] * keep - c.trigger) / c.find.noise).mean((1, 2))

    def smallest(self, kind):
        """Size where half are counted. Above it at least half must be counted at every size up to 1 um."""
        e, g = self.found(kind), C.GRID
        bad = np.flatnonzero((e < 0.5) & (g < 1))
        if not len(bad):
            return float(g[0])
        i = bad[-1]
        return float(np.exp(np.interp(0.5, [e[i], e[i + 1]], np.log([g[i], g[i + 1]]))))

    def largest(self, kind):
        """Largest size whose scatter signals the electronics can still measure: 95 of 100 stay inside the range, on the one signal
        that gives the size, or on at least three signals if the size comes from a fit."""
        over = np.array([np.percentile(self.tables[kind][:, c], 95, axis=1) > self.full[c] for c in range(len(self.ch))])
        bad = over[self.op.ins.size_channel] if self.op.ins.size_rule == "table" else (~over).sum(0) < 3
        return float(C.GRID[np.argmax(bad)] if bad.any() else C.GRID[-1])

    def heights(self, kind, sizes):
        """Scatter heights for particles of these sizes at random places in the air. [particle][channel], A."""
        g = np.log(sizes / C.GRID[0]) / math.log(C.GRID[1] / C.GRID[0])
        i = np.clip(g.astype(int), 0, len(C.GRID) - 2)
        f = np.clip(g - i, 0, 1)[:, None]
        at = self.rng.integers(0, len(self.op.at), len(sizes))
        t = self.tables[kind]
        return np.exp((1 - f) * np.log(t[i, :, at]) + f * np.log(t[i + 1, :, at]))

    def measured(self, clean):
        """Heights with the steady noise and the scatter signal's own light noise."""
        shot = np.array([C.Q * c.excess / (c.sigma_t * 2 * math.sqrt(math.pi)) for c in self.ch])
        return clean + np.sqrt(self.noise**2 + shot * clean) * self.rng.standard_normal(clean.shape)

    def observe(self, x, minimum=1):
        """Apply the trigger, speed response and noise to one pulse per particle."""
        c, v = self.ch[self.t], draw_speeds(self.op.ins, self.rng.random(len(x)))
        hit = x[:, self.t] * c.find_at(v)[0] + c.find.noise * self.rng.standard_normal(len(x)) > c.trigger
        x, v = x[hit], v[hit]
        if len(x) < minimum:
            return x[:0]
        x = x * np.column_stack([q.measure_at(v)[0] for q in self.ch])
        return self.measured(x)

    def pulses(self, current, n):
        """Sample positions from the optical calculation at the requested diameter."""
        return self.observe(current[:, self.rng.integers(0, len(self.op.at), n)].T)

    def sizes(self, kind, d, n=1500):
        """Reported sizes of n equal particles that were counted."""
        x = self.observe(self.heights(kind, np.full(n, float(d))), minimum=31)
        return self.sizer(x, self.noise, self.full) if len(x) else np.zeros(0)

    @staticmethod
    def bias(r, d):
        if not len(r):
            return None
        a, b, c = np.percentile(r, [16, 50, 84]) / d - 1
        return [float(x) for x in (b, a, c)]

    def error(self, kind, d):
        return self.bias(self.sizes(kind, d), d)

    def sweep(self):
        """Direct scatter calculations between lookup points, including both range limits."""
        grid = C.sweep_grid(self.op.ins)
        for d, current in zip(grid, self.op.table(C.PARTICLES[C.TABLE], grid)[0]):
            h = self.pulses(current, 1500)
            err = self.bias(self.sizer(h, self.noise, self.full), d) if len(h) > 30 else None
            yield d, len(h), err

    def sweep_summary(self):
        self.rng = np.random.default_rng(7)
        sweep = list(self.sweep())
        worst = max((row for row in sweep if row[2]), key=lambda row: abs(row[2][0]), default=None)
        bias = np.abs([e[0] for _, _, e in sweep if e])
        return dict(tested=len(sweep), missing=[d for d, _, e in sweep if e is None], worst=worst,
                    typical=np.median(bias) if len(bias) else None,
                    over_limit=np.mean(bias > C.LIMITS["size_error"]) if len(bias) else None)

    def apart(self, d):
        """Smallest ratio of two sphere sizes that a line between them sorts 90% right on both sides."""
        lo = self.sizes("calibration spheres", d, 700)
        if not len(lo):
            return None
        top = np.percentile(lo, 90)
        ok = 0
        for r in np.geomspace(1.03, 6, 70):
            hi = self.sizes("calibration spheres", d * r, 300)
            good = len(hi) and np.percentile(hi, 10) > top
            ok = ok + 1 if good else 0
            if ok == 3:
                return float(r / (6 / 1.03)**(2 / 69))
        return None

    def air(self, groups, kind, volume, big=False):
        """Particles through the light in the order they come, scatter signal by scatter signal, with overlaps. True and reported sizes.

        big: large particles also get lost on the way in and cross at another speed, where the instrument says so."""
        ins, c = self.op.ins, self.ch[self.t]
        true = d = C.draw(groups, volume, self.rng, max(0.05, self.smallest(C.TABLE) / 3))
        if big:
            d = d[self.rng.random(len(d)) < curve(ins.gets_in, d)]
        n, s = len(d), c.find_at.wide.max()
        clean, v = self.heights(kind, d), draw_speeds(ins, self.rng.random(n)) * (curve(ins.faster, d) if big else 1)
        keep, wide = c.find_at(v)
        seen, seen_wide = zip(*(q.measure_at(v) for q in self.ch))
        delay = np.array([ins.lasers[j].get("down_mm", 0) * 1e-3 / ins.speed for _, j in self.op.channels])
        rest = 24 * s + 2 * (delay.max() - delay.min())                         # long empty stretches are cut, nothing happens in them
        time = np.cumsum(np.minimum(self.rng.exponential(volume / ins.flow / n, n), rest))
        # the finding filter's output, sampled as the converter does
        dt = 1 / ins.sample_hz
        m = int((time[-1] + rest) / dt) + 2
        k = np.arange(-int(5 * s / dt) - 1, int(5 * s / dt) + 2)
        i = np.rint((time + rest / 2) / dt).astype(int)[:, None] + k
        ok = (i >= 0) & (i < m)
        y = np.bincount(i[ok], ((clean[:, self.t] * keep)[:, None] * np.exp(-0.5 * ((i * dt - time[:, None] - rest / 2) / wide[:, None])**2))[ok], m)
        e = np.fft.rfft(self.rng.standard_normal(m)) * np.interp(np.fft.rfftfreq(m, dt), F, np.sqrt(c.find.power))
        e = np.fft.irfft(e, m)
        y += e * c.find.noise / e.std()
        on = np.concatenate([[False], y > c.trigger / 2, [False]])              # a count ends at half the threshold
        start, stop = np.flatnonzero(on[1:] & ~on[:-1]), np.flatnonzero(~on[1:] & on[:-1])
        peaks = [(a + int(np.argmax(y[a:b]))) for a, b in zip(start, stop)]
        where = np.array([p * dt - rest / 2 for p in peaks if y[p] > c.trigger])
        if not len(where):
            return true, np.zeros(0)
        # every detector's height at that moment, with whatever else is in the light
        near, h = np.searchsorted(time, where), np.zeros((len(where), len(self.ch)))
        for q, (det, _) in enumerate(self.op.channels):
            for p in [p for p, (other, _) in enumerate(self.op.channels) if other == det]:
                for z in range(-12, 12):
                    o = np.clip(near + z, 0, n - 1)
                    good = (near + z >= 0) & (near + z < n)
                    h[:, q] += good * clean[o, p] * seen[p][o] * np.exp(-0.5 * ((where + delay[q] - time[o] - delay[p]) / seen_wide[p][o])**2)
        return true, self.sizer(self.measured(h), self.noise, self.full)

    def mass(self, air, seconds=3600):
        """PM1, PM2.5 and PM10 in made-up air: true, reported, and the chance error of one minute and of one hour."""
        groups, kind = C.AIR[air]
        volume = {"clean room": 3000.0, "smoke": 4.0}.get(air, 30.0)
        runs = [self.air(groups, kind, volume, big=True) for _ in range(2 if air == "clean room" else 12)]
        many = C.draw(groups, 300.0, np.random.default_rng(9), 0.05)            # only for the chance error
        many = many[self.rng.random(len(many)) < curve(self.op.ins.gets_in, many)]
        out = {}
        for cut in C.PM:
            t, g = (sum(C.pm(x[i], cut).sum() for x in runs) / (len(runs) * volume) for i in (0, 1))
            m = C.pm(many[many > self.smallest(C.TABLE)], cut)
            one = math.sqrt((m**2).sum() * 300 / (self.op.ins.flow * 60)) / m.sum() if len(m) else None
            out[str(cut)] = dict(true=float(t), reported=float(g), error=float(g / t - 1), chance_minute=one, chance_hour=one and one / math.sqrt(60))
        return out


def curve(points, d):
    """Value at size d from (sizes, values), or 1 if the instrument gives none."""
    return np.interp(np.log(d), np.log(points[0]), points[1]) if points else np.ones(len(d))


def counts(d, edges):
    return np.histogram(d, edges)[0]


def right_class(r, classes):
    """Share of outdoor particles that land in their own class, for each class, evenly spread over the class."""
    out = []
    for a, b in zip(classes, classes[1:]):
        got = [r.sizes(C.TABLE, d, 300) for d in np.geomspace(a, b, 26)[:-1] * (b / a)**0.02]
        out.append(float(np.mean([((g >= a) & (g < b)).mean() for g in got if len(g)])))
    return out


def test(ins, quick=False):
    op = Optics(ins)
    tables = {k: op.table(f, C.GRID)[0] for k, f in C.PARTICLES.items()}
    narrow = min(b / a for a, b in zip(ins.classes, ins.classes[1:])) if ins.classes else None
    out = dict(instrument=ins.name, claimed=ins.claimed, own_classes=ins.classes, narrowest_class=narrow, claims_pm=ins.claims_pm,
               traced_nw={d["name"]: d["stray_traced_w"] * 1e9 if "stray_traced_w" in d else None for d in ins.detectors}, collected={d["name"]: float(c) for d, c in zip(ins.detectors, op.catch)}, cases={})
    for name, case in C.CASES.items():
        r = Run(op, tables, case, np.random.default_rng(1))
        c = r.ch[r.t]
        o = out["cases"][name] = {}
        o["trigger"] = dict(channel=op.names[r.t], threshold_na=c.trigger * 1e9, noise_widths=c.trigger / c.find.noise, false_count_widths=c.widths,
                            stray_nw=c.stray_w * 1e9, noise_na=c.find.noise * 1e9, noise_from=c.find.share, flash_us=c.sigma_t * 4e6,
                            blinded=[op.names[q] for q, x in enumerate(r.ch) if x.room <= 0.05])
        o["smallest"] = {k: r.smallest(k) for k in C.PARTICLES}
        o["largest"] = {k: r.largest(k) for k in ("calibration spheres", "outdoor")}
        o["flash_over_noise"] = {k: {str(d): float(np.interp(d, C.GRID, tables[k][:, r.t].mean(1)) / c.find.noise) for d in C.SIZES} for k in ("calibration spheres", "outdoor")}
        o["counted"] = [[float(d), float(100 * e)] for d, e in zip(C.GRID, r.found(C.TABLE)) if 0.06 < d < 1][::3]
        if name == "good" or (quick and name == "bad"):
            continue
        o["size_error"] = {k: {str(d): r.error(k, d) for d in C.SIZES} for k in C.PARTICLES}
        o["apart"] = {str(d): r.apart(d) for d in C.SIZES}
        o["dense"] = {}
        low = r.smallest("outdoor") * 1.3
        for n in (100, 1000, 3000, 10000):
            one = [(n, max(0.5, low), 1.05)]
            d, got = r.air(one, "outdoor", max(5.0, 15000 / n))
            o["dense"][str(n)] = float(1 - len(got) / len(d))
        x = np.array(list(o["dense"].values()))
        o["dense_10pct_per_cm3"] = float(np.interp(0.1, x, [100, 1000, 3000, 10000])) if x[-1] > 0.1 else None
        o["mixture"] = {}
        edges = [ins.claimed[0], *(e for e in C.CLASSES if e > ins.claimed[0])]
        o["classes"] = edges
        for a, (groups, kind) in C.AIR.items():
            vol = {"clean room": 3000.0, "smoke": 4.0}.get(a, 30.0)
            d, got = r.air(groups, kind, vol)
            t, g = counts(d, (*edges, 99)), counts(got, (*edges, 99))
            o["mixture"][a] = dict(true=t.tolist(), reported=g.tolist(), total=float(g.sum() / t.sum() - 1),
                                   random=float(1 / math.sqrt(max(t.sum(), 1))))
        o["pm"] = {a: r.mass(a) for a in C.AIR}
        if ins.classes:
            o["right_class"] = right_class(r, ins.classes)
        if name == "expected":
            o["sweep"] = r.sweep_summary()
    out["verdict"] = verdict(out)
    return out


def verdict(o):
    """[(test, result, limit, passed)] for the expected case, as SIZING.md says."""
    c, (low, high), rows = o["cases"]["expected"], o["claimed"], []
    v = c["smallest"][C.TABLE]
    rows.append(("smallest size, um", v, f"at most {low}", v <= low))
    v = c["largest"][C.TABLE]
    rows.append(("largest size, um", v, f"at least {high}", v >= high))
    sweep = c["sweep"]
    v = abs(sweep["worst"][2][0]) if sweep["worst"] else 1.0
    rows.append(("largest absolute median bias, %", 100 * v, "at most 20", v <= C.LIMITS["size_error"] and not sweep["missing"]))
    a = [c["apart"][str(d)] for d in C.SIZES if low <= d <= high / 1.6]
    v = max(x or 9.99 for x in a)
    limit = max(C.LIMITS["apart"], o.get("narrowest_class") or 0)
    rows.append(("sizes told apart from a ratio of", v, f"at most {limit:.3g}" + (", its narrowest class" if limit > C.LIMITS["apart"] else ""), v <= limit))
    v = c["dense"]["1000"]
    rows.append(("missed at 1,000 per cm3, %", 100 * v, "at most 10", v <= C.LIMITS["dense_loss"]))
    v = max((abs(c["mixture"][k]["total"]), c["mixture"][k]["total"]) for k in ("clean room", "city air", "smoke", "dust"))[1]
    rows.append(("worst count error in known mixtures, %", 100 * v, "within 20", abs(v) <= C.LIMITS["count_error"]))
    if o.get("claims_pm"):
        v = max((c["pm"][k][str(o["claims_pm"])]["error"] for k in ("clean room", "city air", "smoke", "dust")), key=abs)
        rows.append((f"worst PM{o['claims_pm']:g} error in known mixtures, %", 100 * v, f"within {100 * C.LIMITS['pm']:.0f}", abs(v) <= C.LIMITS["pm"]))
    return [(n, float(v), t, bool(p)) for n, v, t, p in rows]


def show(o, ins):
    p = lambda x: "  -  " if x is None else f"{100 * x:+5.0f}"
    print(f"{o['instrument']}\nInputs that are guesses:")
    for w, v, u, k, why in ins.inputs:
        if k == "assumed":
            print(f"  {w}: {v} {u} ({why})")
    print("Light collected from all directions: " + ", ".join(f"{k} {100 * v:.1f}%" for k, v in o["collected"].items()))
    print("Stray light traced in the drawn parts, nW: " + ", ".join(f"{k} " + ("not traced" if v is None else f"{v:.3g}") for k, v in o["traced_nw"].items()))
    for name, c in o["cases"].items():
        t = c["trigger"]
        print(f"\n{name} case: {t['channel']}, stray {t['stray_nw']:.3g} nW, noise {t['noise_na']:.3g} nA (" + ", ".join(f"{k} {100 * v:.0f}%" for k, v in t["noise_from"].items())
              + f"), threshold {t['threshold_na']:.3g} nA or {t['noise_widths']:.1f} noise widths ({t['false_count_widths']:.1f} would do), scatter signal {t['flash_us']:.2g} us")
        if t["blinded"]:
            print("  STRAY LIGHT ALONE FILLS THE RANGE OF: " + ", ".join(t["blinded"]))
        print("  smallest size, um: " + ", ".join(f"{k} {v:.3f}" for k, v in c["smallest"].items()))
        print("  largest size, um: " + ", ".join(f"{k} {v:.1f}" for k, v in c["largest"].items()))
        print("  scatter over noise, outdoor: " + ", ".join(f"{d} um {v:.1f}" for d, v in c["flash_over_noise"]["outdoor"].items()))
        if "size_error" not in c:
            continue
        print("  size error %, middle (16 to 84 of 100 particles)")
        for k, row in c["size_error"].items():
            print(f"    {k:20s} " + "  ".join(f"{d}:{p(v and v[0])} ({p(v and v[1]).strip()} to {p(v and v[2]).strip()})" for d, v in row.items()))
        print("  two sizes told apart from this ratio: " + ", ".join(f"{d} um {v:.2f}" if v else f"{d} um -" for d, v in c["apart"].items()))
        print("  missed in dense air: " + ", ".join(f"{n}/cm3 {100 * v:.1f}%" for n, v in c["dense"].items()))
        print(f"  known mixtures, reported against true from {o['claimed'][0]} um up")
        for a, m in c["mixture"].items():
            print(f"    {a:24s} all {100 * m['total']:+4.0f}% (chance {100 * m['random']:.0f}%)   per class " + " ".join(f"{g}/{t}" for g, t in zip(m["reported"], m["true"])))
        print("  particle mass, reported against true (chance error of one hour, of one minute)")
        for a, m in c["pm"].items():
            print(f"    {a:24s} " + "   ".join(f"PM{k} {100 * x['error']:+4.0f}% of {x['true']:6.1f} ug/m3 ({100 * (x['chance_hour'] or 0):.0f}%, {100 * (x['chance_minute'] or 0):.0f}%)" for k, x in m.items()))
        if "right_class" in c:
            print("  outdoor particles in the right class: " + ", ".join(f"{a} to {b} um {100 * v:.0f}%" for a, b, v in zip(o["own_classes"], o["own_classes"][1:], c["right_class"])))
    sweep = o["cases"]["expected"]["sweep"]
    if sweep["worst"]:
        d, found, (bias, lo, hi) = sweep["worst"]
        print(f"\nOutdoor sweep, {sweep['tested']} diameters: largest median bias {bias:+.1%} at {d:.7g} um "
              f"(16th to 84th percentiles {lo:+.1%} to {hi:+.1%}, {found}/1500 detected)")
        print(f"  typical (median) absolute bias {sweep['typical']:.1%}, above {C.LIMITS['size_error']:.0%} at {sweep['over_limit']:.1%} of the diameters")
    if sweep["missing"]:
        print("Too few detections at", sweep["missing"])
    print(f"\nPass or fail, expected case, required {o['claimed'][0]} to {o['claimed'][1]} um")
    for n, v, t, good in o["verdict"]:
        print(f"  {'pass' if good else 'FAIL'}  {n:40s} {v:8.3g}   {t}")


def file(o, name, version, note=None):
    """Put the result where the test pages read it."""
    sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
    import evidence as E
    c, here = o["cases"]["expected"], pathlib.Path(__file__).resolve().parent
    s = {k: v["smallest"][C.TABLE] for k, v in o["cases"].items()}
    fails = [v[0] for v in o["verdict"] if not v[3]]
    E.file(name, "size-test", {
        "title": "Smallest size, size errors and counting, same test for all four", "group": "signal", "status": "failed" if fails else "passed",
        "summary": f"Half of outdoor particles are counted at {s['expected']:.2f} um ({s['good']:.2f} in the good case, {s['bad']:.2f} in the bad case). "
                   + ("Misses the rule for: " + ", ".join(fails) + "." if fails else "Every rule is met."),
        "what_was_done": "Calculated the scatter signal of single particles of six kinds, added the amplifier's noise, light noise, flicker and stray light, and read sizes "
                         "and counts back. Then ran made-up city, smoke, dust and clean air through it with overlapping scatter signals.",
        "numbers": [E.number(n[0].upper() + n[1:], round(v, 3), "", t, good) for n, v, t, good in o["verdict"]],
        "series": [{"title": "Outdoor particles counted, expected case", "x": "Size (um)", "y": "Counted (%)", "points": c["counted"], "limit": 50},
                   {"title": "Median error at reference diameters, outdoor particles, expected case", "x": "True size (um)", "y": "Error of the middle result (%)",
                    "points": [[float(d), 100 * x[0]] for d, x in c["size_error"][C.TABLE].items() if x], "limit": 20}],
        "assumptions": [f"{i['what']}: {i['value']} {i['unit']}".strip() + f" ({i['why']})" for i in o["inputs"] if i["kind"] == "assumed"]
                       + ["Stray light and flicker are the same three guessed cases for every instrument. Traced stray light replaces the guess if it is more"]
                       + [f"Stray light not traced for: {k}" for k, v in o["traced_nw"].items() if v is None],
        "cannot_tell": ["The real stray light and laser flicker. A run with clean air shows them", "Whether real sizes come out right. That needs calibration spheres",
                        "What particles that are not round do"],
        "evidence": [f"{name}.json", f"{name}.py", "SIZING.md", "common.py", "scatter.py", "sizing.py"], "design_version": version, **({"change": note} if note else {})},
        [here / "results" / f"{name}.json", here / "instruments" / f"{name}.py", *(here / f for f in ("SIZING.md", "common.py", "scatter.py", "sizing.py"))])


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("instrument")
    ap.add_argument("--save")
    ap.add_argument("--quick", action="store_true")
    ap.add_argument("--file", metavar="VERSION", help="file the saved result as test evidence, for this design version")
    ap.add_argument("--note", help="what changed since the last filed result")
    a = ap.parse_args()
    if a.instrument.endswith(".py"):
        spec = importlib.util.spec_from_file_location("variant", a.instrument)
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        ins, a.instrument = mod.ins, pathlib.Path(a.instrument).stem
    else:
        ins = importlib.import_module(f"instruments.{a.instrument}").ins
    o = test(ins, a.quick)
    show(o, ins)
    if a.save:
        o["inputs"] = [dict(zip(("what", "value", "unit", "kind", "why"), map(str, i))) for i in ins.inputs]
        q = pathlib.Path(a.save)
        q.mkdir(parents=True, exist_ok=True)
        (q / f"{a.instrument}.json").write_text(json.dumps(o, indent=1, default=float))
    if a.file:
        file(json.loads((pathlib.Path(a.save or "results") / f"{a.instrument}.json").read_text()), a.instrument, a.file, a.note)
