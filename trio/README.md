# OpenOPC Trio

A research instrument that sizes and characterizes single particles from 0.15 to 10 µm. Each particle crosses three lasers in a row, green, red and
violet, 0.2 mm apart, in fast air. Trio measures a particle in two ways: by how much light it scatters at five angles and in three colours, and by how long it
takes from the first laser to the last. Heavy or large particles lag behind the air, so from about 0.5 µm up the flight time gives a second,
independent size. The scatter also holds clues about what the particle is made of. The numbers on this page come from calculation and simulation.

[![Computer rendering of the closed black box with the inlet on top and a laser warning on the front](images/closed.png)](https://claude.ai/artifact/YYovkTvBVShBkPWUU4fkpD)

**[Open the 3D model of Trio](https://claude.ai/artifact/YYovkTvBVShBkPWUU4fkpD)**

| | |
| --- | --- |
| Size | 184 x 104 mm, 101 mm tall without the inlet and the feet, 108 mm with the feet |
| Weight | about 1.9 kg, calculated |
| Air | 0.41 cm³ a second through the lasers, inside 1.7 cm³ a second of filtered air |
| Power | 12 V, waterproof socket. USB-C for data |
| Where | meant for a bench or outdoors in the shade, up to 40 °C |

## How it works

![Cut through the optics seen from above: three lasers, four mirrors, two lenses, the crossing point and six light sensors](images/light-path.png)

1. **Three lasers side by side.** Four flat mirrors bring the green and violet beams next to the red one. All three pass the same two
   lenses, which press them into thin sheets: green on top, red in the middle, violet below. No coloured mirrors are needed.
2. **Fast air.** A pump pulls air through a 0.2 mm hole at 80 m/s. The sampled air runs in the middle, with filtered air around it, so
   that every particle crosses the middle of the lasers.
3. **Five plain sensors** look from different angles. Together with three colours they show how the brightness changes with
   angle and wavelength, which depends on the size and on what the particle is made of.
4. **One very sensitive sensor** with a wide lens sees only violet. It sizes the particles below about 0.2 µm, whose scatter is weak.
5. **Three time stamps.** Two would mix up "slow because heavy" with "slow because this air was slow". The third tells them apart.
6. **Beam trap.** The light that hits no particle falls into a black tube, closed by a small chip of silicon. A photodiode beside it is
   meant to check each laser about once a minute, so that the firmware can keep the brightness steady.

The raw scatter signals are kept for every particle, so that a machine learning program can be trained on them.

![Inside the instrument with the main parts labelled](images/inside.png)

## Calculated performance

| | Value | From |
| --- | --- | --- |
| Size range | 0.15 to 10 µm | the [sizing test](../checks/sizing/SIZING.md) shared by all four instruments, and air flow simulation |
| Size error (simulated) | within 4% for ordinary outdoor particles | the sizing test |
| Two sizes told apart | if one is 1.33 times the other | the sizing test |
| Size from flight time, error for spheres | 3.0% at 0.5 µm, 1.3% at 0.7 µm, 1.0% at 1 µm | `analysis/versions.py` |
| Below 0.5 µm | flight time gives no useful size, because small particles keep up with the air. Brightness is used | `analysis/trio.py` |
| Particles that lose their flight time in ordinary air (3,000 per cm³) | about 1% | `analysis/pairing.py` |
| PM2.5 mass on five made-up outdoor days | typically within 2 to 5%. A one-laser counter: 22 to 35%, or 3 to 10% after one correction | [`firmware/test_outdoor.py`](firmware/README.md#outdoor-air) |
| Air speed that swings by 2.4% with the pump | error at 0.5 µm stays near 1% from this cause with three lasers. With two it would be over 60% | `analysis/trio.py` |

The flight-time error needs the heights of the three sheets to be known to 0.2 µm and the sheets to be parallel within 0.25 degrees.
Both have to be measured with test particles of known size.

## What has been tested on the drawing

| Test | Result |
| --- | --- |
| 231 parts, no two in the same place, also with the worst making errors | passed |
| Putting it together, 104 steps, a straight or ball-end key reaches all 63 screws | passed |
| Aiming and focusing each laser through its full travel | passed, smallest gap 0.05 mm |
| Light followed through the drawn lenses and mirrors | passed for the beams: 98 to 99% of each reaches the crossing, and all of that goes into the trap. The ring sensor gets only about 40% of its ring of light, because the trap stands in the way. The other four get 89% |
| The violet sensor's own two lenses | passed. 79% of the light in their cone reaches the sensor. The rear lens had to move 2 mm to get there, and three washers under each screw set the distance |
| O-rings squeezed enough and not too much | passed |
| Pressed by hand, dropped 10 cm | passed with a metal cover, the rear plate at 84% of what is allowed. A printed cover is too weak |
| Air: pump, filters, hoses and needle together | passed. The pump runs at 36% of its speed |
| Laser temperature at 40 °C in the shade | passed. The green laser reaches 55 °C, or 59.4 °C in a bad case. Its limit is 60 °C |
| Laser light that reaches the sensors without a particle | passed, at most 0.8 nW on the violet sensor |
| Laser light that gets out of the closed housing | passed on paper: under 2 µW, where 20 µW of violet is our limit |
| Camera holder for aiming and focusing, and its cover switches | passed on paper |
| Simulated particles through the real counting code | passed. In mixed air, counts above 0.3 µm are right within about 5%. See [`firmware/`](firmware/README.md) |
| Processor time for the counting code | passed on an emulated processor: 20% busy in city air, 67% with 14,500 particles per cm³ |

**Measure before you have parts machined:** where the pump's ports are, how deep the diode sits in its holder, and the space behind the USB
socket. The drawing assumes these three.

## Limits to know about

- **Cost.** One instrument comes to about $3,300 to $4,200 before shipping and tax. The bought parts are about $1,800, and the pump alone is
  $416. The boards and the machined aluminium parts make up the rest, and their prices are estimates. See [parts.csv](parts.csv).
- **Heat.** Only 0.6 °C is left for the green laser in the bad case. Never put the instrument in the sun.
- **Knocks.** A laser sheet that shifts by 10 µm already matters, so check the aim after every hard knock.
- **Odd shapes.** All sizes are for spheres. Real dust is not round, and both methods then give a wrong size, each in its own way. The code
  marks particles that fit no sphere. It notices about nine of ten calculated dust grains, but it can't say what they look like.
- **Small leaks.** The light chamber is about 4 kPa below the room. A hole of 0.02 mm already lets in 5% false air, so the leak check in the
  [building steps](cad/README.md) comes before every calibration.

## What is here

- `cad/`: the whole instrument as [STEP](cad/openopc_trio.step) and editable source, with [building, aiming and focusing steps](cad/README.md)
- `firmware/`: the [counting code](firmware/README.md) with its tests. It turns the sensor signals into particles with sizes
- `analysis/`: calculations with their results in `analysis/results/`
- `parts.csv`: what to buy and make, with prices from December 2026

The three lasers are class 3B. Their [safety rules](cad/README.md#rules-for-the-lasers) are in the building steps, and the
[laser safety checklist](../SAFETY.md) has general advice and free courses.

The scripts need Python 3.12 or newer with numpy and scipy. Those that calculate scattered light also need the `sizedistmerge`
package, and `stray_light.py` needs `trimesh` with `embreex` and a folder of STL files, one for each part.
