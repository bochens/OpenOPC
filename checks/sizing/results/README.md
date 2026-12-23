# All four instruments in the same sizing test

Calculated, not measured. Rules: SIZING.md. Made by table.py.

**All columns are for the designs in this repository.** With the light traced through the drawing instead of simple shapes, Micro's
largest size error is 19%, and 20% with the mirror 0.3 mm nearer to the air. The limit is 20%, so there is no margin.

|  | Nano | Micro | Light | Trio |
| --- | --- | --- | --- | --- |
| Required range, um | 0.35 to 10 | 0.3 to 40 | 0.2 to 10 | 0.15 to 10 |
| Smallest outdoor particle, um: good / **expected** / bad case | 0.31 / **0.31** / 0.34 | 0.26 / **0.26** / 0.27 | 0.18 / **0.18** / 0.21 | 0.10 / **0.11** / 0.15 |
| Smallest calibration sphere, um, expected | 0.29 | 0.25 | 0.17 | 0.11 |
| Largest outdoor particle, um | 18 | 40+ | 12 | 30 |
| Largest size error, outdoor | 8% | 18% | 10% | 4% |
| Two sizes told apart from a ratio of | 1.63 | 1.51 | 1.40 | 1.33 |
| Missed at 1,000 particles per cm3 | 1% | 4% | 3% | 0% |
| Worst count error in known mixtures | 5% | -5% | -10% | -7% |
| PM10 error: city air / smoke / dust | -23% / -34% / -30% (limit 50%) | -13% / -21% / -16% | -5% / -13% / -18% | +3% / -3% / +1% |
| PM2.5 error: city air / smoke / dust | -45% / -34% / -12% | -34% / -21% / -5% | -16% / -13% / -1% | -5% / -3% / -0% |
| PM10 in city air, chance error of one minute / one hour | 35% / 5% | 12% / 1% | 18% / 2% | 26% / 3% |
| Largest size error, other particles (not a rule) | +61% (calibration spheres, 0.5 um) | +27% (calibration spheres, 2.5 um) | -17% (mineral dust, 5.0 um) | -22% (mineral dust, 10.0 um) |
| City air of moist particles: count from the smallest required size up | -20% | -22% | -11% | -15% |
| City air of sulfate-like particles: count from the smallest required size up | +10% | +8% | +3% | -3% |
| Scatter over noise at 0.3 um, outdoor | 5 | 10 | 71 | 298 |
| Stray light in the expected case, nW | 50 | 8 | 58 | 169 |
| Stray light traced in the drawn parts, nW | 50 | 3.8 | 0.15 | 0.8 / 41 |
| Assumed inputs | 2 | 2 | 1 | 1 |
| **Passes** | 7 of 7 | 6 of 6 | 6 of 6 | 6 of 6 |

Trio with a plain photodiode in place of the avalanche one for violet (cheaper, no high voltage) also passes 6 of 6. Its smallest outdoor
particle is 0.12 / **0.13** / 0.15 um. See trio_plain.txt, made with `VIOLET=plain python sizing.py trio`.

Mixtures are counted from each instrument's own smallest required size up. That is stricter than the earlier count from 0.3 um up for all.
Trio reads sizes below 0.18 um from its violet lens alone, as its counting code does. With all signals in the fit there, it reported 36% too
many particles in city air and failed.

In the bad case Light counts half of the particles at 0.21 um, so there it misses part of those between 0.20 and 0.21 um.

**Nano is judged as a PM10 sensor, not as a fine sizer.** Its size classes are wide on purpose: 0.35, 1, 2.5, 5 and 10 um. Between 89 and 98%
of outdoor particles land in the right one. It tells sizes apart from a ratio of 1.63, which would fail the 1.6 that the others must meet.
Its PM10 reads 14 to 34% too low, or up to 40% in the bad case with much stray light. Wind at the inlet is not included and takes away more
large particles: at 10 um, 90% get in at 0.5 m/s and 62% at 2 m/s. PM2.5 and PM1 are much too low in city air, because most of that mass is
in particles below 0.35 um. Only Nano's numbers include losses in its nozzle; the other three have none yet, so their PM10 is flattering.
