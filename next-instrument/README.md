# Research instrument study: two colours, several angles

Simulations for a possible later instrument, separate from version 1. The
question was whether several laser colours and detector angles help to measure
a particle's size and refractive index. Nothing here has been built.

**Finding:** several angles help most, a second colour removes most large
errors, and a third adds little. This holds for round, uniform particles. Dust,
soot and coated particles fitted as spheres give confident wrong answers, so
the shape has to be checked first.

**Current layout:** an optical counter and aerodynamic sizer in one. A 405 nm
and a 638 nm light sheet sit 0.3 mm apart along a 100 m/s air jet. Six
detectors each use one lens pair, one small window and one sensor for both
sheets, and the flashes arrive about 3 µs apart. The forward ring collects 12
to 18 degrees. `experiments.py` used an earlier 12 to 30 degree ring.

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
python shared_optics.py        # one lens pair and sensor for both laser sheets
python shared_layout.py 18     # sizing with the 12 to 18 degree ring those lenses need
python field_gap.py           # keeping the sheet gap steady outdoors
python field_light.py         # sizing with less laser light
python roundness.py           # how sensitive the left-right shape check is
```

Tables are written to `analysis/results/`. Sizes are in µm and errors in percent.
