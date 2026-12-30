# OpenOPC Trio counting code

The part of Trio's program that turns samples into particles. It finds the scatter signals, works out which green, red and violet
signal belong to the same particle, and gives each particle a size from its brightness and a second one from its flight time.

It is tested on simulated particles. The simulation and the tables in the code come from the same calculation, so a real
instrument must first be [calibrated with test spheres](counter/README.md#calibrate-on-the-screen). It is plain C without hardware calls. Reading the
converters and running the lasers and the pump are the job of the programs around it:

| Folder | Program |
| --- | --- |
| [`control/`](control/README.md) | Lasers, cover switches, pump, fan, battery, air sensors and clock |
| [`counter/`](counter/README.md) | Reads the six sensors, counts, saves on the memory card, and runs the screen, the buttons and USB |
| [`radio/`](radio/README.md) | The instrument's own wireless network with a live page and the result files |

| File | What it is |
| --- | --- |
| `scatter.c`, `scatter.h` | The code itself. Plain C, no hardware calls, no memory allocation |
| `tables.c` | Numbers of the drawn instrument, made by `make_tables.py`. `finder_calibrate` corrects them with the numbers from test spheres |
| `design.py`, `trio_flight.py` | Light, noise and flight times of the drawn instrument. Light and noise come from [`checks/sizing`](../../checks/sizing/SIZING.md) |
| `flight.csv` | Flight times against size, from an airflow simulation of the drawn nozzle |
| `simulate.py`, `bench.c` | Makes the samples that the converters would deliver, and runs them through `scatter.c` on a computer |
| `test_scatter.py` | Tests with particles of one size, pairs of particles, made-up outdoor air, no particles, and stray light that swings or jumps |
| `test_outdoor.py`, `grains.csv` | Mixes five kinds of outdoor air, sends it through the whole chain and compares the mass with that of a one-laser counter |
| `test_speed.py`, `speed.c` | Runs the code for the board on an emulated processor and adds up the clock cycles |
| `results/` | What the tests gave |

## How it works

1. **Find.** A short filter shaped like a scatter signal runs over the violet sensor, which sees the smallest particles. A peak above
   6.3 times the noise is a particle.
2. **Measure.** The strongest scatter signal is measured and taken away, then the next one, until nothing is left. The same happens
   with the ring and 45 degree sensors, which see all three colours.
3. **Pair.** The lasers come in a known order, so for each violet signal the code tries every green and red one before it. Both
   flight times and the brightness have to fit one particle. If two answers fit about equally well, it reports no flight time.
4. **Size.** Up to 16 brightness values are compared with a table of 100 sizes and 28 materials. The result is the average of all
   that fit. Above 2 µm several sizes look alike, and the flight time helps to choose between them.
5. **Judge the shape.** `misfit` says how badly the best round ball fits all these brightness values. Dust grains fit badly.

Below about 0.45 µm particles keep up with the air, so they get no flight-time size. The smallest give a violet signal only.

## Is the processor fast enough?

On an emulated Cortex-M55 at 800 MHz, yes. The six converter lines deliver 3 million samples a second each, so there are 267 clock cycles
for one sample. `finder_search` does step 1 in an interrupt. `finder_look` does the rest in the main loop.

| Air | Particles per cm³ above 0.1 µm | Processor busy | Measured only roughly | Stretches of samples lost |
| --- | --- | --- | --- | --- |
| No particles | 0 | 11% | none | none |
| City | 1,200 | 17% | none | none |
| Smoke | 7,100 | 55% | none | none |
| Smoke at the maximum concentration | 9,900 | 76% | none | none |
| Dense smoke | 14,400 | 99% | 0.5% | 210 |
| Very dense smoke | 28,600 | 99% | 40% | 2,400 |

If the main loop falls behind, it first leaves out the table and takes the size from the violet signal alone. Such particles are marked
`rough`. If that isn't enough, stretches of samples are lost, and `missed` and `late` count them. Saving data and talking to a computer
are not included. The cycles are an estimate from the emulated machine code.

## Results

Round outdoor particles, 500 per nominal size with a spread of about ±5% in diameter and the usual noise. The ranges cover about two of three particles. The code knew its instrument
exactly here. Calibrating a real one leaves a few percent more.

| Size | Counted | Size error | Flight-time size error | Density error |
| --- | --- | --- | --- | --- |
| 0.12 µm | 1% | +9 to +15% | none given | none given |
| 0.13 µm | 37% | +2 to +7% | none given | none given |
| 0.15 µm | 99% | 0 to +5% | none given | none given |
| 0.2 µm | 100% | -5 to +3% | none given | none given |
| 0.3 µm | 100% | -3 to +2% | none given | none given |
| 0.5 µm | 100% | -2 to +2% | -4 to +4% | -9 to +9% |
| 0.7 µm | 100% | -2 to +1% | -2 to +2% | -4 to +5% |
| 1 µm | 100% | 0 to +3% | -1 to +1% | -8 to +2% |
| 2 µm | 100% | 0 to +8% | -0.6 to +0.6% | -15 to +1% |
| 3 µm | 100% | 0 to +15% | -0.5 to +0.7% | -27 to -1% |
| 5 µm | 100% | +3 to +9% | -0.5 to +0.5% | -26 to -9% |
| 7 µm | 100% | -2 to +7% | -0.4 to +0.6% | -17 to +4% |
| 10 µm | 100% | -1 to +8% | -0.5 to +0.5% | -20 to +2% |
| 20 µm | 100% | -6 to +3% | -0.4 to +0.5% | -12 to +15% |

In the [shared optical simulation](../../checks/sizing/SIZING.md), half of the particles are counted at 0.128 µm.
Five of six rules pass. The median diameter bias exceeds 20% near 5.7084 µm. That test uses a different optical fit and omits flight time.

The [firmware sweep](results/sweep_expected.csv) compares both estimates from the same pulses, with 500 isolated
spheres at each of 491 exact diameters, refractive index 1.50 and expected noise. Only the simulated particle density
changes between runs. The firmware assumes 1.5 g/cm³ when using flight time.

| Simulated density (g/cm³) | Largest absolute median bias from brightness | Largest absolute median bias reported with flight time when available | Diameters over 20% after combining |
| --- | --- | --- | --- |
| 1.2 | 89.8% | 23.3% | 1 |
| 1.5 | 101.0% | 19.6% | 0 |
| 1.8 | 110.6% | 21.8% | 2 |

The maxima occur at different sizes. At 1.7145 µm and 1.5 g/cm³, flight time reduces the bias from +101.0% to +17.3%.

### Other firmware tests

- **Extra counts.** The sweep gave two extra counts in 245,500 particles at each of 1.2 and 1.8 g/cm³ and none at 1.5 g/cm³.
  No particles were counted in 100 seconds of empty air.
- **Mixed air.** In city air, smoke and dust, the count above 0.3 µm is within 2%, or within 5% with 1 dB more noise and more stray light.
  Clean room air has too few particles for a fair count. The density found is within 2%.
- **Counting efficiency at 0.15 µm** depends on the refractive index: 100% for sulfate and for dust, 99% for the ambient mixture, and 93% for
  water-rich particles, whose index is lowest.
- **Large mineral dust** (refractive index 1.53 + 0.003i, spheres) has a median optical diameter 9% too large at 5 µm, 5% too small at 10 µm and 14% too
  large at 20 µm. Weak absorption changes the brightness of a large particle as much as its size does, so the table holds four values of the
  imaginary part: 0, 0.0015, 0.005 and 0.05. The time-of-flight diameter of the same particles is within 0.1%.
- **Two at once.** When a second particle follows so closely that the signals could be swapped, the code gives up the flight time. A 1 µm particle was
  followed by a second one of four sizes at eight time gaps, 300 times each. It never got a wrong flight-time size.
- **Different boards.** On six simulated boards whose small parts differ a little, every particle from 0.5 to 5 µm was counted. All three signals were
  matched for at least 94% before calibration, and for at least 98.8% after the counter's own calibration with 1 µm PSL spheres. The size moved by less than 2%.
- **Stray light that changes.** Swings of 1 to 3 nA at 20 to 500 Hz changed neither the count nor the size at 0.15, 0.2 and 0.5 µm by more than 1%. After a
  sudden jump of 300 nA no particle was missed, but about 100 false ones were counted in the first 0.7 ms.
- **A plain violet photodiode** (`VIOLET=plain`) counts half of the particles only from 0.145 µm in the sizing test.

### Outdoor air

Five made-up days, each measured by six simulated instruments with their own calibration errors. The one-laser counter is OpenOPC Light's
optics with an assumed density of 1.5 g/cm³. The table gives the typical error of the PM2.5 mass.

| Day | One laser | One laser, corrected once with the best factor for all five days | Trio |
| --- | --- | --- | --- |
| Clean and dry | 22% | 8% | 3% |
| Damp haze | 30% | 3% | 4% |
| City in winter | 23% | 8% | 3% |
| Dust storm | 35% | 10% | 5% |
| Damp sea air | 30% | 4% | 4% |

Trio also tells how much of the fine mass is dust: it calls 74% of it not round on the dust storm day, where 83% is dust, and 1 to 13% on the other days,
where 0 to 12% is. The comparison favours Trio: the round
particles follow the same theory that made the tables, and grains above 1 µm are scaled up from smaller ones. `grains.csv` holds the differences
between 36 calculated grains (and 20 salt cubes) and balls of the same volume. The grains were cut into small cubes for that calculation.

## Run the tests

Needs a C compiler and Python with numpy and scipy, and for the speed test `arm-none-eabi-gcc` with newlib and `qemu-system-arm` 7 or later.

```sh
python make_tables.py                    # only after a change to the design
python test_scatter.py                   # standard tests, about 20 minutes. Or one: sizes, pairs, air, empty, height, spread, swings, jump
python test_scatter.py sweep             # exact diameters at three particle densities
python test_scatter.py air bad           # the same with 1 dB more noise and more stray light
python test_outdoor.py                   # outdoor air, about 15 minutes. "bad" works here too
python test_speed.py                     # about 1 minute
```

`VIOLET=plain` in front of a command does the same for the build with the plain violet photodiode.
