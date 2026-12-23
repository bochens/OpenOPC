# OpenOPC Trio counting code

The part of Trio's program that turns samples into particles. It finds the flashes, works out which green, red and violet
flash belong to the same particle, and gives each particle a size from its brightness and a second one from its flight time.

> **Tested on simulated particles only.** It has never run on a real board, and the simulation and the tables in the code
> come from the same calculation. Real light, sensors and amplifiers will differ, so a real instrument must first be
> calibrated with test particles of known size.
>
> There is no program yet that reads the converters, runs the lasers and the pump or saves data.

| File | What it is |
| --- | --- |
| `flashes.c`, `flashes.h` | The code itself. Plain C, no hardware calls, no memory allocation |
| `tables.c` | Numbers of the drawn instrument, made by `make_tables.py`. Calibration will replace them |
| `design.py`, `trio_flight.py` | Light, noise and flight times of the drawn instrument, from [`checks/sizing`](../../checks/sizing/SIZING.md) and [`../analysis`](../analysis) |
| `simulate.py`, `bench.c` | Makes the samples that the converters would deliver, and runs them through `flashes.c` on a computer |
| `test_flashes.py` | Tests with particles of one size, pairs of particles, made-up outdoor air, and no particles |
| `test_outdoor.py`, `grains.csv` | Mixes five kinds of outdoor air, sends it through the whole chain and compares the mass with that of a one-laser counter |
| `test_speed.py` | Runs the code for the board on an emulated processor and adds up the clock cycles |
| `results/` | What the tests gave |

## How it works

1. **Find.** A short filter shaped like a flash runs over the violet sensor, which sees the smallest particles. A peak above
   6.3 times the noise is a flash.
2. **Measure.** The brightest flash is measured and taken away, then the next one, until nothing is left. The same happens
   with the ring and 45 degree sensors, which see all three colours.
3. **Pair.** The lasers come in a known order, so for each violet flash the code tries every green and red one before it. Both
   flight times and the brightness have to fit one particle. If two answers fit about equally well, it reports no flight time.
4. **Size.** Up to 16 brightness values are compared with a table of 84 sizes and 21 materials. The result is the average of all
   that fit. Above 2 µm several sizes look alike, and the flight time helps to choose between them.
5. **Judge the shape.** `misfit` says how badly the best round ball fits all these brightness values. Dust grains fit badly.

Below about 0.45 µm particles keep up with the air, so they get no flight-time size. The smallest give a violet flash only.

## Is the processor fast enough?

On an emulated processor, yes. The main board is being redrawn around an STM32H7R3, one Cortex-M7 core at 480 MHz. The six converter lines
deliver 3 million samples a second each, so there are 160 clock cycles for one sample. `finder_search` does step 1 in an interrupt.
`finder_look` does the rest in the main loop.

| Air | Particles per cm³ above 0.1 µm | Processor busy | Measured only roughly | Stretches of samples lost |
| --- | --- | --- | --- | --- |
| No particles | 0 | 17% | none | none |
| City | 1,200 | 20% | none | none |
| Smoke | 7,200 | 42% | none | none |
| Dense smoke | 14,500 | 67% | none | none |
| Very dense smoke | 28,600 | 98% | 20% | 2 of about 1,400 |

If the main loop falls behind, it first leaves out the table and takes the size from the violet flash alone. Such particles are marked
`rough`. If that isn't enough, stretches of samples are lost, and `missed` and `late` count them. Saving data and talking to a computer
are not included. The cycles are an estimate from the emulated machine code. They have to be measured on a board.

## Results

Round outdoor particles, 500 of each size, with the usual noise. The ranges cover about two of three particles. The code knew its instrument
exactly here. Calibrating a real one leaves a few percent more.

| Size | Counted | Size error | Flight-time size error | Density error |
| --- | --- | --- | --- | --- |
| 0.11 µm | 11% | +3 to +9% | none given | none given |
| 0.12 µm | 71% | 0 to +5% | none given | none given |
| 0.13 µm | 99% | 0 to +4% | none given | none given |
| 0.15 µm | 100% | 0 to +4% | none given | none given |
| 0.2 µm | 100% | -6 to +2% | none given | none given |
| 0.3 µm | 100% | -3 to +2% | none given | none given |
| 0.5 µm | 100% | -2 to +1% | -4 to +4% | -9 to +8% |
| 0.7 µm | 100% | -2 to +1% | -2 to +2% | -3 to +6% |
| 1 µm | 100% | -2 to +2% | -1 to +1% | -6 to +5% |
| 2 µm | 100% | -2 to +2% | -1 to +1% | -5 to +5% |
| 3 µm | 100% | -2 to +11% | -0.5 to +0.6% | -21 to +3% |
| 4 µm | 100% | -5 to +21% | -0.5 to +0.5% | -34 to +10% |
| 5 µm | 100% | -2 to +7% | -0.4 to +0.5% | -31 to -1% |
| 9 µm | 100% | -6 to 0% | -0.5 to +0.5% | -1 to +13% |

The size to quote for Trio is the one from the [sizing test](../../checks/sizing/SIZING.md) shared by all four instruments: half of the
particles are counted at 0.113 µm.

- **No particle is counted twice,** and none was counted in 100 seconds without particles.
- **Mixed air.** In city air, smoke and dust, the count above 0.3 µm is within 4%, or within 3% with 1 dB more noise and more stray light.
  Clean room air has too few particles for a fair count. The density found is within 1%.
- **Large mineral dust** comes out 7% too large at 5 µm and 14% at 7 µm, even when the grains are perfect balls.
- **Two at once.** When a second particle follows so closely that the flashes could be swapped, the code gives up the flight time. A 1 µm particle was
  followed by a second one of four sizes at eight time gaps, 300 times each. It never got a wrong flight-time size.
- **Different boards.** On six simulated boards whose small parts differ a little, every particle from 0.5 to 5 µm was counted. All three flashes were
  matched for at least 95% at 0.5 µm and 99% from 1 µm. The size moved by less than 2%.
- **A plain violet photodiode** (`VIOLET=plain`) works as well, but it counts half of the particles only from 0.13 µm.

### Outdoor air

Five made-up days, each measured by six simulated instruments with their own calibration errors. The one-laser counter is OpenOPC Light's
optics with an assumed density of 1.5 g/cm³. The table gives the typical error of the PM2.5 mass.

| Day | One laser | One laser, corrected once with the best factor for all five days | Trio |
| --- | --- | --- | --- |
| Clean and dry | 22% | 8% | 4% |
| Damp haze | 30% | 3% | 3% |
| City in winter | 23% | 8% | 5% |
| Dust storm | 35% | 10% | 2% |
| Damp sea air | 30% | 4% | 3% |

With 1 dB more noise and more stray light, Trio's error stays between 2 and 5%. Each run draws its own six instruments, so small differences
between the two runs mean nothing.

Between 87 and 97% of the calculated dust grains are called not round, and 0 to 5% of the round particles. The comparison favours Trio: the round
particles follow the same theory that made the tables, and grains above 1 µm are scaled up from smaller ones. `grains.csv` holds the differences
between 36 calculated grains (and 20 salt cubes) and balls of the same volume. The grains were cut into small cubes for that calculation, and
the script is not in this folder.

## Run the tests

Needs a C compiler and Python with numpy and scipy, and for the speed test `arm-none-eabi-gcc` with newlib, unicorn, capstone and pyelftools.

```sh
python make_tables.py                    # only after a change to the design
python test_flashes.py                   # all tests, about 20 minutes. Or one: sizes, pairs, air, empty, height, spread
python test_flashes.py air bad           # the same with 1 dB more noise and more stray light
python test_outdoor.py                   # outdoor air, about 15 minutes. "bad" works here too
python test_speed.py                     # about 1 minute
```

`VIOLET=plain` in front of a command does the same for the build with the plain violet photodiode.
