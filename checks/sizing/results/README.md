# All four instruments in the same sizing test

Calculated, not measured. Rules: SIZING.md. Made by table.py.

**Only Light's column is for the design in this repository.** Nano and Trio are not here yet. Micro's column is for its next
design, with one mirror and a weaker laser, not for the one in `micro/`.

|  | Nano | Micro | Light | Trio |
| --- | --- | --- | --- | --- |
| Required range, um | 0.3 to 10 | 0.3 to 40 | 0.3 to 10 | 0.15 to 10 |
| Smallest outdoor particle, um: good / **expected** / bad case | 0.32 / **0.32** / 0.35 | 0.25 / **0.26** / 0.27 | 0.18 / **0.18** / 0.21 | 0.09 / **0.11** / blind |
| Smallest calibration sphere, um, expected | 0.30 | 0.24 | 0.17 | 0.11 |
| Largest outdoor particle, um | 18 | 40+ | 12 | 40+ |
| Largest size error, outdoor | 8% | 18% | 10% | 15% |
| Two sizes told apart from a ratio of | 1.63 **fails** | 1.51 | 1.44 | 1.47 |
| Missed at 1,000 particles per cm3 | 1% | 6% | 4% | 0% |
| Worst count error in known mixtures | -20% | -6% | 5% | -3% |
| Largest size error, other particles (not a rule) | +61% (calibration spheres, 0.5 um) | +27% (calibration spheres, 2.5 um) | -17% (mineral dust, 5.0 um) | +32% (calibration spheres, 5.0 um) |
| City air of moist particles: count above 0.3 um | -34% | -22% | -21% | -6% |
| City air of sulfate-like particles: count above 0.3 um | -12% | +9% | +10% | -3% |
| Flash over noise at 0.3 um, outdoor | 4 | 11 | 73 | 269 |
| Stray light in the expected case, nW | 67 | 8 | 58 | 197 |
| Stray light traced in the drawn parts, nW | 67 | none yet | 0.15 | 0.6 / 5 |
| Assumed inputs | 2 | 2 | 1 | 4 |
| **Passes** | 4 of 6 | 6 of 6 | 6 of 6 | 6 of 6 |
