# One sizing test for Nano, Micro, Light and Trio

Every size range, size error or counting claim for an OpenOPC instrument comes from this test. The rules are the
same for all four. Only the instrument's own numbers differ. Everything here is calculated.
A real instrument must be checked with calibration spheres.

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

Dry outdoor particles range from about 1.45 to 1.60 (Moore et al. 2021), so 1.50 is a middle value, not the truth.
All particles are balls. Real dust is not, and this test cannot show what that does.

## The same noise

Four sources: the amplifier, light noise, laser flicker and stray light. Nobody has measured the last two in any of the
four instruments, so each test runs three cases:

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
looks at the light trap can get more than the share. Without a trace, the result says so.

Steady stray light also uses up part of each amplifier's range. The result says so if a detector goes blind.

## What is tested

| Test | Rule | Passes if |
| --- | --- | --- |
| Smallest size | half of the particles are counted, and at least half at every larger size. The threshold allows one false count in 5 minutes, about 6 times the noise | outdoor particles, expected case: at or below the required size |
| Largest size | 95 of 100 scatter signals stay within what the electronics can measure, on the signal used for size (Trio: on three signals) | outdoor particles: at or above the required size |
| Size error | 1,500 equal particles at random places in the air stream, with noise | outdoor particles: the middle result is within 20% at every tested size in the range |
| Sizes told apart | smallest ratio between two sphere sizes that can be sorted 90% right | 1.6 or less, so that neighbouring size classes stay separate. An instrument with wider classes of its own (`classes`) only has to tell those apart |
| Dense air | scatter signals in random order, with overlaps, at 100 to 10,000 particles per cm3 | at most 10% missed at 1,000 per cm3 |
| Known mixtures | made-up clean, city, smoky and dusty air, from scatter signal to size classes | the count from the smallest required size up is within 20% |
| Particle mass | PM1, PM2.5 and PM10 in the same air, added up particle by particle | reported for all four. Only an instrument made for PM10 (`claims_pm`) must pass: PM10 within 50% |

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

## What this does not test

- particles lost in the inlet and tubes, except in the mass test and only where the instrument gives numbers. A spread of air speeds is included, but not that the slow edge of a stream is also the dim
  edge of the light, or that large particles lag behind fast air (Trio)
- real laser spots, dirt, wrong focus and parts out of place
- a real instrument's calibration. Sizes here assume that it was set perfectly with known particles
- Trio's second size, from flight time between the sheets (`../trio_numbers.py`)
