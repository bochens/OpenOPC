# Size test of Nano, Micro, Light and Trio

Design specifications, calculated with the same test for all four. The rules are in [SIZING.md](../SIZING.md). `table.py` makes the table.

|  | Nano | Micro | Light | Trio |
| --- | --- | --- | --- | --- |
| Required range, um | 0.35 to 10 | 0.3 to 40 | 0.2 to 10 | 0.15 to 20 |
| Smallest outdoor particle, um: good / **expected** / bad case | 0.31 / **0.31** / 0.34 | 0.26 / **0.26** / 0.27 | 0.18 / **0.18** / 0.21 | 0.11 / **0.13** / 0.17 |
| Smallest calibration sphere, um, expected | 0.29 | 0.25 | 0.17 | 0.12 |
| Largest outdoor particle, um | 18 | 40+ | 12 | 30 |
| Median diameter bias, outdoor: typical / largest | 3.8% / 36% | 5.0% / 82% | 0.8% / 49% | 0.6% / 53% |
| Diameter with the largest bias, um | 0.78 | 2.80 | 3.25 | 5.71 |
| Diameters with a bias above 20% | 10.7% | 12.3% | 5.5% | 0.2% |
| Two sizes told apart from a ratio of | 1.63 | 1.51 | 1.40 | 1.44 |
| Missed at 1,000 particles per cm3 | 1% | 4% | 3% | 0% |
| Worst count error in known mixtures | 5% | -5% | -10% | -8% |
| Largest median bias at reference sizes, other particles | +61% (calibration spheres, 0.5 um) | +27% (calibration spheres, 2.5 um) | -17% (mineral dust, 5.0 um) | +25% (calibration spheres, 5.0 um) |
| City air of moist particles: count from the smallest required size up | -20% | -22% | -11% | -15% |
| City air of sulfate-like particles: count from the smallest required size up | +10% | +8% | +3% | -4% |
| Scatter over noise at 0.3 um, outdoor | 5 | 10 | 71 | 145 |
| Stray light in the expected case, nW | 50 | 8 | 58 | 169 |
| Stray light traced in the drawn parts, nW | 50 | 3.8 | 0.15 | 3.5 / 2.6 / 7.7 / 54 / 160 / 130 |

The three cases differ in stray light and laser flicker. Sizes are for ordinary outdoor particles unless the row says otherwise, and counts
start at the smallest size of each instrument's range.

The bias is evaluated at about 490 diameters across each range. Typical is the median of its absolute value. The largest values belong to
narrow diameter intervals, where the Mie response of a perfect sphere with a refractive index of exactly 1.50 is not monotonic.

- **Nano** has wide size classes, made for PM10: 0.35, 1, 2.5, 5 and 10 um. Between 89 and 98% of outdoor particles land in the right one.
  Its openings face sideways. The losses on the way in are counted here, and its firmware adds them back afterwards.
- **Trio** reads sizes below 0.18 um from its violet lens alone, and larger ones from all its sensors. The shared test
  omits flight time. With it, the [firmware](../../../trio/firmware/README.md#results) keeps the largest bias to 20% at the assumed density of 1.5 g/cm³.

The [single-channel comparison](comparison.txt) uses the same simulated pulses for three [methods](../SIZING.md#comparing-single-channel-retrievals).
For the broad mixture, fitting the pulse histogram gave the smallest number error on all three instruments and the
smallest volume error on Micro and Light. SizeDistMerge smoothing gave the smallest volume error on Nano.
The narrow mode at 2.16 µm remained difficult for all three methods.
