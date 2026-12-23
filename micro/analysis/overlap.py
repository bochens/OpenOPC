"""How many particles does OpenOPC Micro miss when flashes overlap, and can software repair it?

Simulates the three photodiode signals (1 sample per microsecond, with noise) for smoke of
known concentration, then counts the particles in two ways:
  simple: one particle for every stretch above the threshold
  split:  fits as many pulses as the shape of the signal needs, using all three signals
The remaining loss grows smoothly with concentration, so one constant corrects it.
That constant is set at 1000 particles/cm3 with 0.4 um smoke, then used for every other case.

Run: python overlap.py   (about half a minute, needs numpy)
"""
import math
from concurrent.futures import ProcessPoolExecutor

import numpy as np

import model as M

TAB = M.table(M.PSL)
CUR = M.currents(TAB)
SPREAD = 0.07                                   # air speed differs this much between particles (assumed)
SIGMA = M.WAIST / 2 / M.SPEED * 1.02            # us, usual pulse width


def signals(conc, median, seconds, rng, noise):
    """Three noisy signals, plus the true arrival times and signals of all particles."""
    gx, gz = np.linspace(-2.5, 2.5, 41), np.linspace(-0.4, 0.4, 9)
    M.rng = np.random.default_rng(3)
    share = M.shares(np.array([(x, z) for x in gx for z in gz]), TAB[np.argmin(abs(M.SIZES - 0.5))], 1.0, 1500)
    share = share[:, 6:9].reshape(41, 9, 3)
    n = rng.poisson(conc * M.SLOT_X * M.SLOT_Z * M.SPEED * seconds)
    x, z = rng.uniform(-2.5, 2.5, n), rng.uniform(-0.4, 0.4, n)
    when = np.sort(rng.uniform(0, seconds * 1e6, n))
    size = np.exp(rng.normal(math.log(median), 0.4, 4 * n))
    size = size[size > 0.3][:n]
    height = (M.at(CUR, size) * M.light(x, z))[:, None] * share[np.rint((x + 2.5) / 0.125).astype(int), np.rint((z + 0.4) / 0.1).astype(int)]
    speed = M.SPEED * np.clip(rng.normal(1, SPREAD, n), 0.8, 1.2)
    sigma = M.WAIST / 2 / speed * np.sqrt(1 + (x / M.RAYLEIGH)**2)
    y = np.zeros((int(seconds * 1e6), 3))
    for i in range(n):
        a = max(0, int(when[i]) - 14)
        b = min(len(y), a + 29)
        y[a:b] += np.exp(-0.5 * ((np.arange(a, b) - when[i]) / sigma[i])**2)[:, None] * height[i]
    return y + rng.normal(0, noise, y.shape), when, height


def stretches(on):
    edge = np.flatnonzero(np.diff(on.astype(int)))
    start, stop = edge[~on[edge]], edge[on[edge]]
    return zip(start, stop[stop > start[0]])


def count_simple(y, limit, noise):
    total = np.convolve(y.sum(1), [0.25, 0.5, 0.25], "same")
    found = []
    for a, b in stretches(total > limit):
        k = a + 1 + np.argmax(total[a + 1:b + 1])
        v = y[max(0, k - 1):k + 2].mean(0)
        if b - a >= 3 and v.argmax() == 1:
            found.append((k, v.sum()))
    return np.array(found)


def count_split(y, limit, noise):
    total = np.convolve(y.sum(1), [0.25, 0.5, 0.25], "same")
    found = []
    for a, b in stretches(np.convolve(total > 0.6 * limit, np.ones(5), "same") > 0):
        if b - a < 4:
            continue
        t = np.arange(max(0, a - 3), min(len(y), b + 4))
        part, centre, high = y[t], np.empty(0), np.zeros((0, 3))
        shape = lambda c: np.exp(-0.5 * ((t[:, None] - c[None]) / SIGMA)**2)
        tries = np.arange(a, b + 1, 0.5)
        guess = shape(tries)
        norm = (guess**2).sum(0)
        for _ in range(12):
            rest = part - shape(centre) @ high
            g = np.clip(guess.T @ rest / norm[:, None], 0, None)
            score = (g**2).sum(1) * norm
            k = score.argmax()
            if score[k] < 30 * noise**2:
                break
            gap = abs(tries[k] - centre)
            near = gap < 2.5 * SIGMA                 # a small bump beside a big pulse is a misfit, not a particle
            if near.any() and (gap.min() < 0.8 * SIGMA or g[k].sum() < 0.2 * high[near].sum(1).max()):
                break
            centre = np.append(centre, tries[k])
            for _ in range(6):
                s = shape(centre)
                high = np.clip(np.linalg.lstsq(s, part, rcond=None)[0], 0, None)
                rest = part - s @ high
                slope = s * (t[:, None] - centre[None]) / SIGMA**2
                for q in range(len(centre)):
                    j = np.outer(slope[:, q], high[q])
                    if j.any():
                        centre[q] += np.clip((j * rest).sum() / (j**2).sum(), -0.5, 0.5)
        found += [(c, h.sum()) for c, h in zip(centre, high) if h.sum() > limit and h.argmax() == 1]
    return np.array(sorted(found))


def case(args):
    conc, median, seconds, seed = args
    noise = M.noise_na(75, 2 / 3)
    limit = 5 * noise * math.sqrt(3)
    y, when, height = signals(conc, median, seconds, np.random.default_rng(seed), noise)
    real = (height.sum(1) > limit) & (height.argmax(1) == 1)
    t, h = when[real], height[real].sum(1)
    out = []
    for method in (count_simple, count_split):
        got = method(y, limit, noise)
        k = np.clip(np.searchsorted(t, got[:, 0]), 1, len(t) - 1)
        k -= abs(t[k - 1] - got[:, 0]) < abs(t[k] - got[:, 0])
        ok = abs(t[k] - got[:, 0]) < 2
        out.append((len(got) / real.sum(), np.mean(got[ok, 1] / h[k[ok]] > 1.3)))
    return out


if __name__ == "__main__":
    cases = [(n, m, s, seed) for m in (0.4, 0.3, 0.7) for n, s in ((300, 0.8), (1000, 0.4), (2000, 0.25), (4000, 0.12)) for seed in (1, 2, 3)]
    with ProcessPoolExecutor() as pool:
        got = dict(zip(cases, pool.map(case, cases)))
    mean = lambda n, m, i, j: np.mean([v[i][j] for k, v in got.items() if k[:2] == (n, m)])
    loss = [-math.log(mean(1000, 0.4, i, 0)) / 1000 for i in (0, 1)]
    print("Counted / true number of particles in the zone, smoke above 0.3 um")
    print("median  particles   simple            split pulses                      signal over 30% too high")
    print("  um      /cm3      as counted        as counted   after correction     simple   split")
    for m in (0.4, 0.3, 0.7):
        for n in (300, 1000, 2000, 4000):
            seen = n * mean(n, m, 1, 0)
            true = seen
            for _ in range(200):
                true = seen * math.exp(min(loss[1] * true, 1))
            print("  %.1f    %5d       %.3f             %.3f        %.3f                %4.1f%%    %4.1f%%" % (
                m, n, mean(n, m, 0, 0), mean(n, m, 1, 0), true / n, 100 * mean(n, m, 0, 1), 100 * mean(n, m, 1, 1)))
