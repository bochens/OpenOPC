# All four instruments in the same sizing test

Calculated, not measured. Rules: SIZING.md. Made by table.py.

|  | Nano | Micro | Light | Trio |
| --- | --- | --- | --- | --- |
| Required range, um | 0.3 to 10 | 0.3 to 40 | 0.3 to 10 | 0.15 to 10 |
| Smallest outdoor particle, um: good / **expected** / bad case | 0.29 / **0.29** / 0.29 | 0.21 / **0.22** / 0.23 | 0.18 / **0.18** / 0.21 | 0.09 / **0.11** / blind |
| Smallest calibration sphere, um, expected | 0.27 | 0.21 | 0.17 | 0.11 |
| Largest outdoor particle, um | 19 | 40+ | 12 | 40+ |
| Largest size error, outdoor | 8% | 3% | 10% | 15% |
| Two sizes told apart from a ratio of | 1.63 **fails** | 1.23 | 1.44 | 1.47 |
| Missed at 1,000 particles per cm3 | 1% | 12% **fails** | 4% | 0% |
| Worst count error in known mixtures | 3% | -12% | 5% | -3% |
| Largest size error, other particles (not a rule) | +62% (calibration spheres, 0.5 um) | -23% (mineral dust, 10.0 um) | -17% (mineral dust, 5.0 um) | +32% (calibration spheres, 5.0 um) |
| City air of moist particles: count above 0.3 um | -18% | -18% | -21% | -6% |
| City air of sulfate-like particles: count above 0.3 um | +7% | +7% | +10% | -3% |
| Flash over noise at 0.3 um, outdoor | 7 | 35 | 73 | 269 |
| Stray light in the expected case, nW | 1 | 24 | 58 | 197 |
| Assumed inputs | 2 | 6 | 1 | 4 |
| **Passes** | 5 of 6 | 5 of 6 | 6 of 6 | 6 of 6 |
