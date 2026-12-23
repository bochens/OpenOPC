# OpenOPC Micro

A pump-free particle counter with a wide size range. A small fan pulls air through a
laser sheet, and two inexpensive lenses gather the flashes. It is meant to count from
about 0.3 µm up to coarse dust, in a box a little over half the volume of OpenOPC Light.

> **Warning: this is an unbuilt design. Do not build or power it yet.**
>
> - Nothing here has been built or tested. Every performance number is calculated.
> - It uses the same 100 mW class 3B laser as OpenOPC Light, which can injure an eye
>   instantly. The [safety checklist](../SAFETY.md) was written for Light. It does not
>   cover this housing yet.
> - It failed its laser safety check. If something white falls into the beam, about 1 mW of
>   laser light could come up the air slot. That is more than an eye can safely take.
> - The housing doesn't go together as drawn. A check of the 3D model found that one screw
>   runs into the optics block where there is no hole, and that the blower, the main board
>   and the cover each cut into the base. A smaller design is being drawn to replace this one.
> - The detector board it needs has not been designed. The main board in the model is
>   Light's, shown to check that it fits. It would need changes.

![Computer rendering of the closed black box, with mounting ears, an air outlet and a host socket at the front, and the air inlet on top](images/closed.png)

## Building it into other equipment

| | |
| --- | --- |
| Size | 99 x 114 x 68 mm. 138 mm long with the ears, 81 mm tall with the inlet |
| Mounting | flat base, four slotted ears for M4 screws, hole centres 73 x 126 mm, reached from above |
| Air in | 14 mm round stem on top. It passes through a 16 mm hole in a panel up to 5 mm thick, and a soft collar seals against the panel from below. Mount it with the inlet pointing up |
| Air out | stub at the front for soft hose with a 10 mm bore. Lead it out of the enclosure, or the same air may be drawn in again |
| Power and data | locking 6-way JST GH socket at the front: 5 V, ground, serial out, serial in, trigger out, ground |
| USB-C | on the right side, for setting up and updates |

If the counter hangs under a panel, the panel hides its warnings. Put this on your panel beside the inlet:
**"Laser below. Put nothing in this slot and do not look into it."**

The fan has little pressure to spare, about 70 Pa beyond what the slot needs at best. Use short, wide hose
on the outlet, and don't connect the inlet to a pressurised line.

The host socket is wired to the EXPANSION header of the main board. Power fed in there
skips the board's fuse, and the firmware talks only over
USB so far. Until both are changed, power the instrument by USB only, and never by USB and the
host socket together.

## How it works

![Cut seen from above, showing the laser, fold mirror, lenses and photodiode row](images/light-path.png)

1. A lens flattens the laser beam into a thin sheet. A small mirror turns it by 90 degrees,
   which keeps the box short.
2. Air falls through a straight slot, 5 x 0.8 mm, and crosses the sheet at about 4 m/s.
   All of the sampled air passes through the light.
3. Two lenses look at the crossing point from 55 degrees off the laser's forward direction.
   Particles scatter more light forwards than sideways. Compared with looking from
   90 degrees, this gives about twice the signal at 0.3 µm and three times at 1 µm. The
   signal also rises more evenly with size, so fewer sizes are confused with each other.
4. The flash lands on a row of small photodiodes instead of a single one. A small particle
   is counted only if the middle photodiode is the brightest, so only particles from the
   evenly lit middle of the sheet count. A second, less sensitive reading of the whole row
   catches every large particle that crosses the slot.

![Cut seen from the side, showing the air slot, dust cup and fan](images/air-path.png)

Large particles fly straight on into a dust cup while the air turns aside to the fan.
The fan blows into the box, and the surplus leaves through the outlet. It also draws filtered air in around the jet, which should help keep the lenses clean.

### Counting without a flow meter

Fans slow down when a filter clogs or the wind blows. The counter gets around this by adding
up how long particles spend in the light:

    concentration = total time particles spend in the light / (running time x lit volume)

If the air moves at half the speed, half as many particles arrive, but each stays twice as
long, so the answer stays the same. In the simulation, a true 104 particles/cm³ was read as
106 at 2, 4 and 6 m/s.

## Setting up the light

Two things need adjusting: how sharp the light sheet is, and where the fold mirror sends it.
Both are reached with the cover off, and only while **both cables are unplugged**.

1. A small camera with a dark filter takes the place of the detector board and looks at the
   crossing point through the two lenses. Its holder has not been drawn yet.
2. Close the cover, plug in, and take a picture with the laser at its low setting.
3. Unplug, then lift the cover. For focus, put a 1.5 mm hex key through the slot in the top of
   the optics block and turn the wheel on the laser's lens. For aim, turn the three screws on the
   mirror cell. One turn of a top screw moves the light by about 1.7 mm to the side, and one turn of the bottom screw by about 0.6 mm up or
   down, so small parts of a turn are enough.
4. Take the key out, check that the black pad is on its post inside the cover, close it, and
   repeat from step 2.

Keep the gap under the mirror cell between 0.3 and 0.9 mm all round. Wider than that, the
sponge ring no longer closes it. Turn the focus wheel at most one full turn each way from where
it started, because it has only 1.2 mm of room before the lens tube.

Whatever holds the camera must close the lens bore as tightly as the detector board does.

## What is meant to keep the light in

- Three switches in series cut the laser: two for the cover and one for the beam trap.
- A photodiode beside the beam trap watches the light arriving there. If the fold mirror or
  its cell is missing, the trap goes dark and the laser must switch off
  within 0.1 s and stay off until someone sends a new command. The program for this has not been written.
  Glue the photodiode in and cover it with 1 mm of black silicone, 3 mm past its edges, before
  the laser is ever used, because real light comes up its hole.
- If the mirror is missing, the beam meets a metal disc behind it. If the whole cell
  is missing, it meets a metal plate inside the cover. Another metal plate sits behind the beam trap.
- The cover overlaps the base by 6 mm, and by 4.3 mm at the host socket and air outlet.
- The slot in the inlet is narrow and deep, but from the crossing point it looks straight up and
  out. Put nothing in it, and never look down it while the counter has power.

## Calculated performance

| | Value |
| --- | --- |
| Smallest particle | about 0.3 µm, or 0.36 µm if the laser flickers by 0.2% |
| Largest particle the light can measure | about 40 µm |
| Largest particle drawn in properly, still air | about 33 µm for water-like particles, 20 µm for mineral dust |
| Air through the light | 0.96 L/min for large particles, 0.28 L/min for small ones |
| Smoke, 1000 particles/cm³ above 0.3 µm | 5 to 7% of particles missed, within about 2% after correction |
| Smoke, 4000 particles/cm³ | about 20% missed, within about 8% after correction |
| 10 µm particles in wind | about half drawn in at 2 m/s, almost none at 4 m/s |
| Parts for the first one, without boards | about $395 |

The parts list is [parts.csv](parts.csv), with prices from December 2026. The photodiode
row's price is a guess, because no shop price was found.

## Known weak points

- **Wind.** The slot draws in about half of the 10 µm particles in a 2 m/s wind and almost none at
  4 m/s. In still air this is not a problem. Outdoors, large particles will be undercounted.
- **Thick smoke.** Flashes overlap. The program has to split them and correct for the rest,
  as `analysis/overlap.py` does. That runs on a computer so far, not on the instrument. Overlap also
  makes some particles look too large: about 6% of them at 1000 particles/cm³ and over
  20% at 4000.
- **Dark dust.** Particles that absorb light look smaller than they are: about 20% smaller at
  10 µm and 45% at 30 µm for the lightly absorbing dust in the model.
- **Stray light and laser flicker** decide whether 0.3 µm is reachable. The first lens
  sits only about 1.6 mm from the beam, so measure this first.
- **The clean air filter's resistance** is unknown, so the split between sampled and
  clean air is unknown too.
- **Light leaks.** The housing has openings Light does not have: the slot, the air
  outlet, the host socket, the filter port and the mirror cell. Nobody has measured what escapes.
- Not checked: strength, printed fits, tool access, cable routes and laser cooling. The host
  socket's shape is approximate.

## What is here

- `analysis/model.py`: optics, noise, counting and airflow. It needs only Python and numpy.
  Its results are in `model_output.txt` and `pulse_height_table.csv`
- `analysis/overlap.py`: simulated smoke, and how well overlapping flashes can be split.
  Its results are in `overlap_output.txt`
- `cad/openopc_micro.step`: the whole assembly, for any CAD program
- `cad/source/`: the editable source, in Partdown, the text format of Claude's 3D Builds
  page. To open it, also copy the `board_main_*` files from `light/cad/source/`
- `parts.csv`: parts and prices
