# Research instrument study: two colours, several angles

Simulations for a possible later instrument, separate from version 1. The
question was whether several laser colours and detector angles help to measure
a particle's size and refractive index. Nothing here has been built.

**Finding:** several angles help most, a second colour removes most large
errors, and a third adds little. This holds for round, uniform particles. Dust,
soot and coated particles fitted as spheres give confident wrong answers, so
the shape has to be checked first.

## Run it

Needs the `sizedistmerge` package (see the main README), scipy and numba.

```sh
cd next-instrument/analysis
python scattering.py           # check against sizedistmerge
python shapes.py               # odd-shaped particles, needed by experiments.py
python experiments.py          # all tests, about 30 minutes on 4 cores
python sensors.py              # photodiodes against photomultipliers
python signal_levels.py
python flight_time.py         # aerodynamic sizing with fast air
python fast_air.py            # what fast air costs in signal
python roundness.py           # how sensitive the left-right shape check is
```

Tables are written to `analysis/results/`. Sizes are in µm and errors in percent.
