# All four instruments in the same sizing test

Calculated, not measured. Rules: SIZING.md. Made by table.py.

**The columns for Nano, Light and Trio are for the designs in this repository.** Micro's column is for its next design, with one mirror
and a weaker laser, not for the one in `micro/`. **It does not hold for any drawing yet:** `particle_light.py` found a plastic wall in front
of the mirror, which takes away three quarters of the light. The column shows what the design gives once that wall is open.

|  | Nano | Micro | Light | Trio |
| --- | --- | --- | --- | --- |
| Required range, um | 0.35 to 10 | 0.3 to 40 | 0.3 to 10 | 0.15 to 10 |
| Smallest outdoor particle, um: good / **expected** / bad case | 0.31 / **0.31** / 0.34 | 0.26 / **0.26** / 0.27 | 0.18 / **0.18** / 0.21 | 0.10 / **0.11** / 0.14 |
| Smallest calibration sphere, um, expected | 0.29 | 0.25 | 0.17 | 0.10 |
| Largest outdoor particle, um | 18 | 40+ | 12 | 30 |
| Largest size error, outdoor | 8% | 18% | 10% | 17% |
| Two sizes told apart from a ratio of | 1.63 **fails** | 1.51 | 1.40 | 1.33 |
| Missed at 1,000 particles per cm3 | 1% | 4% | 3% | 0% |
| Worst count error in known mixtures | -17% | -5% | 4% | -6% |
| Largest size error, other particles (not a rule) | +61% (calibration spheres, 0.5 um) | +27% (calibration spheres, 2.5 um) | -17% (mineral dust, 5.0 um) | +24% (calibration spheres, 0.15 um) |
| City air of moist particles: count above 0.3 um | -30% | -22% | -21% | -8% |
| City air of sulfate-like particles: count above 0.3 um | -7% | +8% | +9% | -6% |
| Flash over noise at 0.3 um, outdoor | 5 | 10 | 71 | 326 |
| Stray light in the expected case, nW | 50 | 8 | 58 | 197 |
| Stray light traced in the drawn parts, nW | 50 | 2.1 | 0.15 | 0.8 / 41 |
| Assumed inputs | 2 | 2 | 1 | 1 |
| **Passes** | 5 of 6 | 6 of 6 | 6 of 6 | 6 of 6 |

Trio with a plain photodiode in place of the avalanche one for violet (cheaper, no high voltage) also passes 6 of 6. Its smallest outdoor
particle is 0.12 / **0.12** / 0.15 um. See trio_plain.txt, made with `VIOLET=plain python sizing.py trio`.
