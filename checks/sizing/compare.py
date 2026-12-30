"""Compare single-channel sizing methods on independent simulated pulse histograms.

    python compare.py nano micro light

Uses the shared expected case and isolated pulses. The matrix
estimates counts per diameter interval, never an individual particle diameter.
"""
import argparse
import importlib

import numpy as np
from scipy.special import ndtri
from sizedistmerge.optical_diameter import make_monotone_sigma_interpolator

import common as C
import sizing as Z


def invert(response, observed, iterations=40):
    """Poisson expectation maximization. Stop early to limit noise amplification."""
    efficiency = response.sum(axis=0)
    if np.any(efficiency <= 0):
        raise ValueError("Unobservable diameter interval")
    estimate = np.full(len(efficiency), observed.sum() / efficiency.sum())
    for _ in range(iterations):
        predicted = response @ estimate
        if np.any((predicted == 0) & (observed > 0)):
            raise ValueError("Observed pulse outside the modeled response")
        ratio = np.divide(observed, predicted, out=np.zeros_like(predicted), where=predicted > 0)
        estimate *= (response.T @ ratio) / efficiency
    return estimate


def samples(run, current, counts):
    return [run.pulses(h, n)[:, 0].clip(0, run.full[0]) for h, n in zip(current, counts)]


def compare(name):
    ins = importlib.import_module(f"instruments.{name}").ins
    op = Z.Optics(ins)
    outdoor = op.table(C.PARTICLES[C.TABLE], C.GRID)[0]
    run = Z.Run(op, {C.TABLE: outdoor}, C.CASES["expected"], np.random.default_rng(1))
    _, inverse = make_monotone_sigma_interpolator(C.GRID * 1000, outdoor[:, 0].mean(1), response_bins=40)

    low, high = ins.claimed
    edges = np.array(C.firmware_edges(name))
    # Include underflow and overflow in the error for the lookup methods.
    bins = np.r_[0, edges, np.inf]
    # Keep every reporting boundary. Subdivide wide classes to similar log widths.
    boundaries = np.unique(np.r_[edges, high])
    width = np.log(high / low) / 80
    grid = np.r_[np.concatenate([np.geomspace(a, b, max(1, round(np.log(b / a) / width)), endpoint=False)
                                 for a, b in zip(boundaries, boundaries[1:])]), high]
    centers = np.sqrt(grid[1:] * grid[:-1])
    # Average over each interval. Keep the missing triggers in the denominator.
    train = (grid[:-1, None] * (grid[1:] / grid[:-1])[:, None] ** ((np.arange(20) + 0.5) / 20)).ravel()
    pulses = samples(run, op.table(C.PARTICLES[C.TABLE], train)[0], np.full(len(train), 500))
    channels = np.r_[-np.inf, np.geomspace(run.ch[0].trigger, run.full[0], 100), np.inf]
    hist = np.array([Z.counts(h, channels) for h in pulses])
    response = hist.reshape(len(centers), -1, len(channels) - 1).mean(1).T / 500

    # Test at fresh diameters and particle positions, without interpolating the Mie curve.
    broad = [(0.6, 1.6, 19), (2.5, 1.5, 1)]
    models = [("broad", broad, C.TABLE), ("narrow", [(2.16, 1.015, 20)], C.TABLE),
              ("moist", broad, "moist")]
    print(name, "   mixture  method    number error %   volume error %")
    z = ndtri((np.arange(1000) + 0.5) / 1000)
    for label, modes, kind in models:
        test = np.concatenate([d * s**z for d, s, n in modes])
        counts = np.repeat([n for d, s, n in modes], len(z))
        use = (test >= low) & (test <= high)
        test, counts = test[use], counts[use]
        current = op.table(C.PARTICLES[kind], test)[0]
        truth = spectrum(test, counts, bins)
        errors = []
        for _ in range(5):
            h = np.concatenate(samples(run, current, counts))
            lookup = run.sizer(h[:, None], run.noise, run.full)
            smooth = inverse(h) * 1e-3
            if not np.isfinite(smooth).all():
                raise ValueError("Pulse outside the SizeDistMerge curve")
            restored = invert(response, Z.counts(h, channels))
            results = [spectrum(lookup, 1, bins), spectrum(smooth, 1, bins), spectrum(centers, restored, bins)]
            errors.append(np.abs(results - truth).sum(axis=-1) / truth.sum(axis=-1))
        for method, (number, volume) in zip(("lookup", "smooth", "matrix"), np.mean(errors, axis=0)):
            print(f"{label:>12} {method:>8} {100 * number:14.2f} {100 * volume:16.2f}")


def spectrum(sizes, counts, bins):
    """Number and volume in each reported class. The common sphere factor cancels."""
    return np.array([np.histogram(sizes, bins, weights=counts * sizes**power)[0] for power in (0, 3)])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("instruments", nargs="+", choices=("nano", "micro", "light"))
    for instrument in parser.parse_args().instruments:
        compare(instrument)
