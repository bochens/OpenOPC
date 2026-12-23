# OpenOPC Trio

A particle counter with three lasers in a row, green, red and violet. Each particle crosses all three, 0.2 mm apart, in
fast air. Trio measures a particle in two ways: by how bright its flashes are at five angles and three colours, and by how long it
takes from the first laser to the last. Heavy or large particles lag behind the air, so the flight time gives a second,
independent size.

> **Warning: this is an unbuilt design. Do not build or power it yet.**
>
> - Nothing here has been built or tested. Every number comes from calculation or simulation.
> - It has three class 3B lasers. Each can injure an eye instantly, and the violet one (up to 200 mW) looks
>   much dimmer than it is. The [safety checklist](../SAFETY.md) was written for OpenOPC Light. It does **not** cover Trio.
> - The housing passed our own laser safety check on paper. The board, the firmware and the aiming steps have not been checked, and no
>   independent specialist has looked at any of it.
> - Both circuit boards are drawn and pass their rule checks and simulations, but they still wait for the laser safety check. There is no
>   firmware for Trio.

![Computer rendering of the closed black box with the inlet on top and a laser warning on the front](images/closed.png)

| | |
| --- | --- |
| Size | 184 x 104 mm, 101 mm tall without the inlet |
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
4. **One very sensitive sensor** with a wide lens sees only violet. It finds the smallest particles.
5. **Three time stamps.** Two would mix up "slow because heavy" with "slow because this air was slow". The third tells them apart.
6. **Beam trap.** The light that hits no particle falls into a black tube, closed by a small chip of silicon. A photodiode beside it is
   meant to check each laser about once a minute, so that the firmware can keep the brightness steady.

The raw flashes are kept for every particle, so that a machine learning program can be trained later. None has been trained.

![Inside the instrument with the main parts labelled](images/inside.png)

## Calculated performance

| | Value | From |
| --- | --- | --- |
| Smallest outdoor particle, half of them counted | 0.11 µm. 0.10 in a good case, 0.15 in a bad one | the [sizing test](../checks/sizing/SIZING.md) shared by all four instruments |
| Largest | 10 µm. Nothing larger is claimed, because 20 µm particles touch the nozzle | the same, and air flow simulation |
| Size from flight time, error for spheres | 3.0% at 0.5 µm, 1.3% at 0.7 µm, 1.0% at 1 µm | `analysis/versions.py` |
| Below 0.5 µm | flight time gives no useful size, because small particles keep up with the air. Brightness is used | `analysis/trio.py` |
| Particles that lose their flight time in ordinary air (3,000 per cm³) | about 1% | `analysis/pairing.py` |
| Air speed that swings by 2.4% with the pump | error at 0.5 µm stays near 1% from this cause with three lasers. With two it would be over 60% | `analysis/trio.py` |

The flight-time error needs the heights of the three sheets to be known to 0.2 µm and the sheets to be parallel within 0.25 degrees.
Both have to be measured with test particles of known size.

## What has been tested on the drawing

| Test | Result |
| --- | --- |
| 227 parts, no two in the same place, also with the worst making errors | passed |
| Putting it together, 104 steps, a straight or ball-end key reaches all 63 screws | passed |
| Aiming and focusing each laser through its full travel | passed, smallest gap 0.05 mm |
| Light followed through the drawn lenses and mirrors | passed for the beams: 98 to 99% of each reaches the crossing, and all of that goes into the trap. The ring sensor gets only about 40% of its ring of light, because the trap stands in the way. The other four get 89% |
| The violet sensor's own two lenses | not traced. The exact curves of these lenses are not in the drawing |
| O-rings squeezed enough and not too much | passed |
| Pressed by hand, dropped 10 cm | passed, the rear plate at 95% of what is allowed. A printed cover failed, so the cover must be metal |
| Air: pump, filters, hoses and needle together | passed. The pump runs at 36% of its speed |
| Laser temperature at 40 °C in the shade | passed. The green laser reaches 55 °C, or 59.4 °C in a bad case. Its limit is 60 °C |
| Laser light that reaches the sensors without a particle | passed, at most 0.8 nW on the violet sensor |
| Real parts | not finished. The pump's ports, the depth of the diode in its holder and the space behind the USB socket are guesses |
| Laser light that gets out of the closed housing | passed on paper: under 2 µW, where 20 µW of violet is our limit |
| Laser circuit, one broken part or solder bridge at a time | passed in simulation: none of about 330 faults for each laser leaves it on with a cover open. The laser safety check is not done yet |
| Main board temperature in 58 °C air | passed, but only with the heat pad between the board and the metal plate |
| Aiming and focusing steps | not checked. The camera holder is not drawn yet |
| Simulated particles through the real counting program | not possible yet, because the program is not written |
| Anything on a real instrument | nothing yet |

## Known weak points

- **Cost.** The bought parts add up to about $1,800, of which the pump is $416. Machining the aluminium parts and
  making the boards come on top and have no price yet. See [parts.csv](parts.csv).
- **Heat.** Only 0.6 °C is left for the green laser in the bad case. Never put the instrument in the sun.
- **Knocks.** Nobody knows yet how well the lasers stay aimed after a knock. A shift of 10 µm already matters.
- **Odd shapes.** All sizes are for spheres. Real dust is not round, and both methods then give a wrong size, each in its own way.
- **Small leaks.** The light chamber is about 4 kPa below the room. A hole of 0.02 mm already lets in 5% false air, so the leak check in the
  [building steps](cad/README.md) comes before every calibration.

## What is here

- `cad/`: the whole instrument as [STEP](cad/openopc_trio.step) and editable source, with [building, aiming and focusing steps](cad/README.md)
- `electronics/`: the two [circuit boards](electronics/README.md), with their tests
- `analysis/`: calculations with their results in `analysis/results/`
- `parts.csv`: what to buy and make, with prices from December 2026

The scripts need Python 3.12 or newer with numpy and scipy. Those that calculate scattered light also need the `sizedistmerge`
package, and `stray_light.py` needs `trimesh` with `embreex` and a folder of STL files, one for each part.
