# All four instruments in the same sizing test

Calculated, not measured. Rules: SIZING.md. Made by table.py.

**The columns for Nano, Light and Trio are for the designs in this repository.** Micro's column is for its next design, with one mirror
and a weaker laser, not for the one in `micro/`. With the light traced through the new drawing instead of simple shapes, Micro's largest
size error is 19%, and 20% with the mirror 0.3 mm nearer to the air. The limit is 20%, so there is no margin.

|  | Nano | Micro | Light | Trio |
| --- | --- | --- | --- | --- |
| Required range, um | 0.35 to 10 | 0.3 to 40 | 0.2 to 10 | 0.15 to 10 |
| Smallest outdoor particle, um: good / **expected** / bad case | 0.31 / **0.31** / 0.34 | 0.26 / **0.26** / 0.27 | 0.18 / **0.18** / 0.21 | 0.10 / **0.11** / 0.15 |
| Smallest calibration sphere, um, expected | 0.29 | 0.25 | 0.17 | 0.11 |
| Largest outdoor particle, um | 18 | 40+ | 12 | 30 |
| Largest size error, outdoor | 8% | 18% | 10% | 4% |
| Two sizes told apart from a ratio of | 1.63 **fails** | 1.51 | 1.40 | 1.33 |
| Missed at 1,000 particles per cm3 | 1% | 4% | 3% | 0% |
| Worst count error in known mixtures | 5% | -5% | -10% | -7% |
| Largest size error, other particles (not a rule) | +61% (calibration spheres, 0.5 um) | +27% (calibration spheres, 2.5 um) | -17% (mineral dust, 5.0 um) | -22% (mineral dust, 10.0 um) |
| City air of moist particles: count from the smallest required size up | -20% | -22% | -11% | -15% |
| City air of sulfate-like particles: count from the smallest required size up | +10% | +8% | +3% | -3% |
| Flash over noise at 0.3 um, outdoor | 5 | 10 | 71 | 298 |
| Stray light in the expected case, nW | 50 | 8 | 58 | 169 |
| Stray light traced in the drawn parts, nW | 50 | 3.8 | 0.15 | 0.8 / 41 |
| Assumed inputs | 2 | 2 | 1 | 1 |
| **Passes** | 5 of 6 | 6 of 6 | 6 of 6 | 6 of 6 |

Trio with a plain photodiode in place of the avalanche one for violet (cheaper, no high voltage) also passes 6 of 6. Its smallest outdoor
particle is 0.12 / **0.13** / 0.15 um. See trio_plain.txt, made with `VIOLET=plain python sizing.py trio`.

Mixtures are counted from each instrument's own smallest required size up. That is stricter than the earlier count from 0.3 um up for all.
Trio reads sizes below 0.18 um from its violet lens alone, as its counting code does. With all signals in the fit there, it reported 36% too
many particles in city air and failed.

In the bad case Light counts half of the particles at 0.21 um, so there it misses part of those between 0.20 and 0.21 um.
