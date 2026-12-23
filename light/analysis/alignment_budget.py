#!/usr/bin/env python3
"""Can the adjusting screws make up for printing and assembly errors?

Draws many instruments with random errors, each spread evenly up to the limits below, then sets the
mirror screws the way a builder would and works out how much light reaches the photodiode. The travel
of the screws comes from moving the 3D model (light/cad/tools/mirror_motion.py and laser_aim_motion.py).
The limits are guesses for a normal home printer, not measurements. Sizes in mm.
"""
import numpy as np

from nozzle_shadow import share

# Largest error each way
JET = 0.25          # where the jet crosses the light, from the printed nozzle or the light's height
DIODE = 0.30        # photodiode: board holes, soldering
MIRROR = 0.35       # mirror in its pocket, which leaves room for its diameter of 25.00 +/- 0.50
FLATNESS = 0.20     # height difference across the cell's 31 mm screw spacing
DISTANCE = 0.30     # mirror distance after setting the gap with a feeler gauge
FOCUS = 0.41        # what the mirror's focal length tolerance of 2% does, as an error in distance
BLOCK = 0.20        # laser bore against the jet

IMAGE = 1.92                    # how much larger the mirror's image of the jet is
PER_TURN = 0.366                # sideways move of the mirror's centre for one turn of a pair of screws
MOST_TURNS = 2.0                # both pairs added up; more squeezes a corner's O-rings too far or frees them
STEP = 1 / 8                    # smallest turn a builder can set
LASER_TILT = 1.0                # degrees, tested in the model
PIVOT = 68.0                    # laser pivot to jet
LENS_FOCUS = 50.0


def draw(rng, limit, n):
    return rng.uniform(-limit, limit, (n, 2))


def main(n=2000):
    rng = np.random.default_rng(3)
    # The mirror's centre must sit here so that its image of the jet falls on the photodiode.
    wanted = (draw(rng, DIODE, n) + IMAGE * draw(rng, JET, n)) / (1 + IMAGE)
    starts = draw(rng, MIRROR, n) + draw(rng, FLATNESS, n) / 31 * 22.7
    error = wanted - starts
    turns = np.round(error / PER_TURN / STEP) * STEP
    total = np.abs(turns).sum(1)
    allowed = np.minimum(1, MOST_TURNS / np.maximum(total, 1e-9))[:, None]
    left = error - turns * allowed * PER_TURN
    far = rng.uniform(-DISTANCE, DISTANCE, n) + rng.uniform(-FOCUS, FOCUS, n)

    # Light against sideways error and distance, traced once on a grid and then read off.
    sides, fars = np.linspace(0, 1.2, 13), np.linspace(-DISTANCE - FOCUS, DISTANCE + FOCUS, 7)
    grid = np.array([[share(vertex=14.3 + f, side=s * 0.7071, up=s * 0.7071, n=20_000) for f in fars] for s in sides])

    def light(offset):
        s = np.minimum(np.hypot(*offset.T), sides[-1])
        row = np.array([np.interp(s, sides, grid[:, k]) for k in range(len(fars))])
        k = np.clip(np.searchsorted(fars, far) - 1, 0, len(fars) - 2)
        part = (far - fars[k]) / (fars[k + 1] - fars[k])
        i = np.arange(n)
        return row[k, i] * (1 - part) + row[k + 1, i] * part

    print("Mirror: %d instruments with random errors" % n)
    print("  turns needed on both pairs together: middle %.1f, 95%% need under %.1f, most %.1f" % (
        np.median(total), np.percentile(total, 95), total.max()))
    print("  within the tested travel of %.0f turns: %.1f%%" % (MOST_TURNS, 100 * np.mean(total <= MOST_TURNS)))
    for name, offset in (("before adjusting", error), ("after adjusting", left)):
        value = light(offset)
        print("  light on the photodiode %s: middle %.0f%%, worst 5%% get under %.0f%%" % (
            name, np.median(value), np.percentile(value, 5)))
    side = np.degrees(np.arctan((BLOCK + JET) / PIVOT))
    up = np.degrees(np.arctan((BLOCK + JET) / LENS_FOCUS))
    print("Laser: printing errors use up to %.2f degrees sideways and %.2f up or down of the %.1f degrees" % (side, up, LASER_TILT))
    print("  so the laser's light may lean by up to %.1f degrees from its holder. The seller doesn't state this, so measure it." % (
        LASER_TILT - up))


if __name__ == "__main__":
    main()
