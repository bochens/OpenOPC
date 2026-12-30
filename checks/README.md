# Independent checks

Tests that try to prove a design wrong. They read the drawn parts (STEP),
the circuits (KiCad netlists) and the firmware's own C code, not the numbers that the design notes
state. They calculate and simulate.

## Set up

```sh
python3 -m venv venv
venv/bin/pip install numpy scipy matplotlib pillow "cadquery-ocp<8" trimesh manifold3d embreex miepython pyamg pymeshfix pytest
```

The circuit checks also need `ngspice` and a C compiler. Export a netlist with
`kicad-cli sch export netlist --format kicadsexpr -o board.net board.kicad_sch`.

## Board clearances

Run `python drc.py` from this directory with KiCad 9's Python and the matching `kicad-cli` on PATH.
It checks saved and refilled copper zones, unconnected pads and schematic parity in temporary copies.
KiCad 9.0.9, used for the Gerbers, reported no clearance errors on any of the ten boards in either check.
The script reports Nano's documented SW2/D2 courtyard overlap separately. Recheck zone errors from
[KiCad 9.0.5](https://gitlab.com/kicad/code/kicad/-/issues/21946) with the export version before modifying copper.

## Figures

`python figures/figures.py size`, `air` and `strength` draw the figures on the README pages. The airflow figures use the solved air of the 3D flow
model, saved in `figures/data/`.

## Mechanical, for any instrument

```sh
python mechanical.py light                 # every test below on light/cad/openopc_light.step
python mechanical.py light fits --step new.step --save results
```

| Test | What it does |
| --- | --- |
| `collide` | intersects every pair of parts |
| `apart` | takes the instrument apart in the reverse of its assembly steps, 0.5 mm at a time, and checks that a straight key reaches every screw |
| `fits` | pushes each sliding part sideways until it touches, and compares the room with the worst printing error |
| `print` | closed solids, thin walls, flat ceilings |
| `strong` | bending and stress when pressed by hand or dropped (`strength.py`, checked against a simple beam) |

`plans/` holds what the tests need to know about each instrument: the assembly steps, which parts
are printed and how, and which parts slide. `findpath.py` searches for any way out for a part that
the written step can't move. Trio has two plans: `trio` takes the closed instrument apart down to its optical core and
the core itself, and `trio_box` takes apart what stays in the box (`python mechanical.py trio_box apart`).

A test with nothing to test says "not done", and a part that the plan names but the drawing lacks fails by name.
`--step` also takes a folder with one STL file per part.

## Size range and counting, for every instrument

`sizing/` holds one sizing test with the same rules for all four. Every size range, size error or counting claim comes from it.
See [sizing/SIZING.md](sizing/SIZING.md) and the [table of results](sizing/results/README.md).

`particle_light.py nano|micro|light|trio` follows a particle's light through the drawn parts, because the sizing test itself only knows
simple shapes. A result of the sizing test counts for a drawing only if at least 90% of the assumed light arrives. For Trio it ends at
the first lens of each sensor.

## Shaking by the pump or fan

`shaking.py nano|micro|light|trio` cuts the whole drawing into elastic bricks, shakes the pump or fan from 20 to 1000 Hz and gives the
movement of laser, lenses, mirror and sensor against each other. It needs `pypardiso` too.

## Light

| Script | Question |
| --- | --- |
| `light_signal.py` | How much of a particle's scattered light reaches the photodiode, also with parts out of place? |
| `light_image.py` | Where does the light land on the photodiode's chip, and how far out of place may the photodiode sit? |
| `light_stray.py` | How much laser light reaches the photodiode without a particle? |
| `amplifier.py DET.net MAIN.net` | Does the amplifier keep a pulse's height, stay stable and stay quiet? |
| `end_to_end.py DET.net MAIN.net` | Known particles in: what does the real firmware report? |
| `laser_faults.py MAIN.net` | One part broken at a time: does the laser stay dark with a cover open? |
| `heat.py`, `air_light.py` | How warm does the laser get, and how hard does the pump work? |

## Nano

`end_to_end_nano.py` sends known air through the drawn optics and inlet and the real firmware, and compares its PM values with the truth.

## Micro

`amplifier_micro.py DETECTOR.net` runs its detector board, from 4 nA to 65 uA.

## Three-laser instrument

`trio_numbers.py` checks what the third laser adds to aerodynamic sizing, whether a 0.10 um particle
can be seen, and how often two particles overlap.

`test_rays.py` checks the ray tracer against cases with known answers (`pytest`).
