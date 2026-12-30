# One sizing test for Nano, Micro, Light and Trio

This test compares all four optical designs using the same particles and rules. It simulates the path from laser
brightness to size classes. Firmware tests run separately. A physical instrument needs calibration with spheres of known size.

    pip install numpy scipy miepython
    python scatter.py                 # checks the light scattering code against known values
    python sizing.py light            # or nano, micro, trio, or a file of your own
    python table.py                   # side-by-side table of the saved results

## What each instrument supplies

One file in `instruments/`. Copy one and change the numbers. Each number goes through `put()`, which records
where it comes from: **drawn, calculated, data sheet, assumed** or **measured**. The result lists every assumed number.

- each laser: colour, power that reaches the air, half width and half thickness of its light sheet (1/e2)
- the air: mean speed, slowest and fastest place in the stream, sampled flow, size of the stream that carries particles
- each detector: which directions it sees (a cone, a bare chip or a ray trace), sensitivity, amplifier, filter and largest signal
- how the counting code finds and measures a scatter signal
- the claimed smallest and largest size

Change nothing in `common.py`, `scatter.py` or `sizing.py` for one instrument. If a rule is wrong, change it for all.

The shapes that a detector sees are simple ones, not the drawing. So run `python ../particle_light.py` on the drawing too. A result
counts for a drawing only if at least 90% of the assumed light gets through the drawn parts.

## The same particles

| Particle | Refractive index | Used for |
| --- | --- | --- |
| Calibration spheres | formula of Ma et al. 2003: 1.604 at 405 nm, 1.589 at 520, 1.582 at 638 and 658 | comparison with other counters |
| Outdoor | 1.50 | the size table of every instrument, and pass or fail |
| Sulfate-like | 1.53 | how wrong sizes get when particles differ |
| Moist | 1.45 | the same |
| Mineral dust | 1.53 + 0.003i | the same |
| Soot-like | 1.95 + 0.79i (Bond and Bergstrom 2006) | hard test only. Real soot is a loose cluster, not a ball |

Dry outdoor particles range from about 1.45 to 1.60 (Moore et al. 2021), so 1.50 is a middle value.
The calculation treats every particle as a ball.

## The same noise

Four sources: the amplifier, light noise, laser flicker and stray light. The last two differ from one laser and one housing to
the next, so each test runs three cases:

| Case | Stray light | Flicker |
| --- | --- | --- |
| Good | 1 millionth of the laser power | -140 dB/Hz |
| **Expected** | 10 millionths | -130 dB/Hz |
| Bad | 100 millionths | -117 dB/Hz, or 0.1% over 500 kHz |

The stray light share is what something near the beam scatters evenly in all directions. Each detector gets it in proportion
to how much of the sphere it sees, just as it does for particle light. So a stronger laser or a wider lens also brings more stray
light. For scale, a 0.05 mm speck at the faint edge of a 2 mm wide beam scatters roughly 10 millionths.

**A ray trace can make this worse, never better.** Each design traces the stray light in its drawn parts and gives the result as
`stray_traced_w`. The test then uses the larger of the share above and the trace (three times the trace in the bad case). For a
photodiode behind lenses or a mirror the trace is usually far lower, because clean drawn parts have no dust. A bare photodiode that
looks at the light trap can get more than the share.

Steady stray light also uses up part of each amplifier's range. The result says so if a detector goes blind.

## What is tested

| Test | Rule | Passes if |
| --- | --- | --- |
| Smallest size | half of the particles are counted, and at least half at every larger size. The threshold allows one false count in 5 minutes, about 6 times the noise | outdoor particles, expected case: at or below the required size |
| Largest size | 95 of 100 scatter signals stay within what the electronics can measure, on the signal used for size (Trio: on three signals) | outdoor particles: at or above the required size |
| Size error | 1,500 particles per diameter, with random positions and noise | outdoor particles in the expected case, more than 30 detected and median diameter within 20% at each tested size |
| Sizes told apart | smallest ratio between two sphere sizes that can be sorted 90% right | 1.6 or less, so that neighbouring size classes stay separate. An instrument with wider classes of its own (`classes`) only has to tell those apart |
| Dense air | scatter signals in random order, with overlaps, at 100 to 10,000 particles per cm3 | at most 10% missed at 1,000 per cm3 |
| Known mixtures | made-up clean, city, smoky and dusty air, from scatter signal to size classes | the count from the smallest required size up is within 20% |
| Particle mass | PM1, PM2.5 and PM10 in the same air, added up particle by particle | reported for all four. Only an instrument made for PM10 (`claims_pm`) must pass: PM10 within 50% |

**Diameter sweep.** The pass criterion uses 481 logarithmically spaced diameters including the two range limits,
plus the in-range reference sizes and 0.6, 2 and 2.16 µm. Scattering is calculated directly at each diameter so the
lookup grid cannot smooth away a resonance in the simulated input. The summary gives the largest absolute median
bias among these tests, its typical (median) value and the share of diameters above 20%. At the largest bias it also gives the detected count and the 16th and 84th percentiles of
relative diameter error. The shorter table by material is a separate check at nine reference sizes.

**How mass is counted.** Every particle weighs 1.65 g/cm3. PM10 counts half of the mass at 10 um of air-equivalent size, which is a real
size of 7.8 um at that density, and the edge is soft. Nothing is added for particles that are too small to see, and no factor is fitted.
So all four read low, and most of all in smoke. Losses of large particles on the way in, and their higher speed, are included where the
instrument gives them (`gets_in`, `faster`). The result also says how much chance alone changes it in one minute and in one hour,
because PM10 comes from few large particles. The 50% limit is the uncertainty that EU rules allow for an indicative PM measurement.

**How a size is read.** One signal: from its average height for outdoor particles. Several signals: every size and index that could give
them is weighed, and the average size is taken. An instrument can set `fit_from`: below that size only one signal is used, because the
index can't be known from one signal and guessing it makes small particles look too large. Set it only as the instrument's own counting
code does.

The other particle types are reported next to these results and do not decide pass or fail. The mixture test uses a simple counting
rule in Python. Where an instrument's firmware exists, its own code is also run (`../end_to_end.py` for Light).

## What the calculation assumes

- Every particle that enters reaches the laser. The mass test also counts losses of large particles, from the numbers in `gets_in`.
- The air has a spread of speeds, the same everywhere in the stream, and particles move with the air.
- The optics are clean, in focus and in place.
- The instrument is calibrated with particles of known size.

The shared test fits Trio's optical signals on the full diameter grid. The [firmware tests](../../trio/firmware/README.md#results)
also use flight time. The firmware keeps the brightness-only diameter (`optical_um`) and flight-time diameter (`flight_um`)
separate. Its reported diameter (`um`) can use both, assuming a density of 1.5 g/cm³.

## Comparing single-channel retrievals

With [SizeDistMerge](https://github.com/bochens/SizeDistMerge/tree/e31722daeabe68c0cf4a6df2dae2caae60917105) installed, run
`python compare.py nano micro light` from this directory. The [results](results/comparison.txt) compare
three ways of estimating a distribution from the same isolated pulses in the expected noise case.

- `lookup` applies the shared test's monotone curve.
- `smooth` uses SizeDistMerge's `make_monotone_sigma_interpolator` with 40 log-diameter groups, as in [Light](../../light/analysis/instrument_model.py).
  It fits a nondecreasing response to the group medians, pools flat sections and inverts a shape-preserving cubic curve.
- `matrix` fits the pulse-height histogram. Each column gives the probability of a trigger in each amplitude interval
  for one diameter interval, averaged over 20 sizes with 500 particles each. Missing triggers reduce the column sum.
  The fit starts with equal counts and stops after 40 Poisson expectation-maximization iterations.

All three assume refractive index 1.50. The broad mixture has 95% of its particles in a 0.6 µm mode and 5% in a
2.5 µm mode (geometric standard deviations 1.6 and 1.5). The narrow mode is centred at 2.16 µm with geometric
standard deviation 1.015. The moist case repeats the broad mixture at index 1.45. Test diameters are separate
lognormal quantiles, restricted to each instrument's range. The matrix assumes all particles lie in that range.
The two lookup methods can return diameters outside it.

For each of five noise and position draws, sum the absolute count discrepancies across the firmware bins, including
underflow and overflow, then divide by the total true count. Repeat with particle volume using diameter cubed.
The table reports the mean of each error in percent. Moving a particle between bins contributes twice, so the
error can exceed 100%. These are simulations using the same optical model for training and testing.
The matrix estimates a distribution. It cannot assign a unique size to an ambiguous pulse. Trio fits multiple
signals and is evaluated separately in the diameter sweep.
