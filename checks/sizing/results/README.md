# All four instruments in the same sizing test

Calculated, not measured. Rules: SIZING.md. Made by table.py.

**Only the columns for Nano and Light are for designs in this repository.** Trio's files are not here yet. Micro's column is for its
next design, with one mirror and a weaker laser, not for the one in `micro/`.

|  | Nano | Micro | Light | Trio |
| --- | --- | --- | --- | --- |
| Required range, um | 0.35 to 10 | 0.3 to 40 | 0.3 to 10 | 0.15 to 10 |
| Smallest outdoor particle, um: good / **expected** / bad case | 0.31 / **0.31** / 0.34 | 0.25 / **0.26** / 0.27 | 0.18 / **0.18** / 0.21 | 0.10 / **0.11** / 0.15 |
| Smallest calibration sphere, um, expected | 0.29 | 0.24 | 0.17 | 0.11 |
| Largest outdoor particle, um | 18 | 40+ | 12 | 40+ |
| Largest size error, outdoor | 8% | 18% | 10% | 15% |
| Two sizes told apart from a ratio of | 1.63 **fails** | 1.85 **fails** | 1.40 | 1.47 |
| Missed at 1,000 particles per cm3 | 1% | 5% | 3% | 0% |
| Worst count error in known mixtures | -18% | -6% | 4% | -5% |
| Largest size error, other particles (not a rule) | +61% (calibration spheres, 0.5 um) | +26% (calibration spheres, 2.5 um) | -17% (mineral dust, 5.0 um) | +32% (calibration spheres, 5.0 um) |
| City air of moist particles: count above 0.3 um | -33% | -21% | -21% | -8% |
| City air of sulfate-like particles: count above 0.3 um | -9% | +8% | +9% | -3% |
| Flash over noise at 0.3 um, outdoor | 5 | 11 | 71 | 298 |
| Stray light in the expected case, nW | 48 | 8 | 58 | 197 |
| Stray light traced in the drawn parts, nW | 48 | 1.7 | 0.15 | 0.8 / 41 |
| Assumed inputs | 2 | 2 | 1 | 3 |
| **Passes** | 5 of 6 | 5 of 6 | 6 of 6 | 6 of 6 |
