# OpenOPC Micro

A particle counter for 0.3 to 40 µm that needs no pump. A small fan draws the air in. The box is 105 x 43 x 45 mm,
and one curved mirror collects the light.

> **Warning: this is an unbuilt design. Do not build or power it yet.**
>
> - Nothing here has been built or tested. Every number comes from calculation or simulation.
> - The laser diode can give 10 mW of red light, enough to injure an eye. Treat an open instrument as class 3B.
>   The housing and the board were checked for laser safety on paper, by this project itself. No independent
>   laser safety specialist has looked at them. The [safety checklist](../SAFETY.md) was written for OpenOPC Light, so its
>   numbers and drawings do not fit Micro.
> - Micro's [firmware](firmware/README.md) has never run on a real board, only on simulated electronics. The laser needs some of its
>   rules to be safe. Do the [tests below](#tests-for-builders-before-the-laser-is-plugged-in) before the laser is plugged in.

![Computer rendering of the closed instrument, a flat black box with a round funnel for the air on top](images/closed.png)

## Fitting it into your equipment

| | |
| --- | --- |
| Air in | the funnel on top. Leave the space above it open |
| Air out | the left end, beside the plugs. In the open, less than 1% of it comes back to the inlet |
| Sample | 2.7 cm³/s by design. With the real fan 2.1 to 3.3 cm³/s, by an estimate of its pressure |
| Mounting | three M3 threaded inserts in the bottom. Use screws that go in 5 mm at most |
| Supply | 4.75 to 5.25 V, about 0.2 A, up to 0.33 A while the memory card writes. From USB-C or the host plug |
| Air around it | up to 44 °C, or 34 °C in the worst case. The laser must stay below 60 °C |
| Records without a computer | on a micro-SD card. The slot is inside, under the cover. There is no clock battery, so times are seconds since power-up until a computer sends the time |

Keep it upright and out of strong wind. Put no filter or mesh over the funnel, and keep the label **"LASER BELOW"** readable.
Unplug USB and the host plug before you clean the funnel or open the box.

### Host plug

JST GH, 6 pins, 1.25 mm apart, with a lock. The cable side is GHR-06V-S.

| Pin | Name | What it does |
| --- | --- | --- |
| 1 | 5V | supply |
| 2 | GND | ground |
| 3 | TX | serial data out, 3.3 V, 115200 baud |
| 4 | RX | serial data in, 3.3 V |
| 5 | TRIG OUT | a 3.3 V pulse of 10 ms at the end of each result |
| 6 | GND | ground |

This is not the same plug as on [OpenOPC Nano](../nano/README.md#plug).

## How it works

![The instrument with its cover off, seen from behind, with the main parts labelled](images/inside.png)

![Cut along the laser, seen from above: laser, cylinder lens, air stream, curved mirror and photodiode](images/light-path.png)

**Light.** A red 10 mW laser runs at 8.5 mW. A cylinder lens squeezes its beam into a flat sheet, 2.6 mm wide and 0.03 mm thick where it meets the air.
The sheet ends on black glass. Behind the glass is a metal plate, in case the glass is missing. A particle in the sheet
scatters light to all sides. One curved mirror, 25 mm wide, sits 18 mm away and sends what it catches onto a photodiode on the opposite side.
That is about a tenth of all the scattered light.

![Upright cut along the laser, showing the way of the air](images/air-path.png)

**Air.** The fan pulls air through a slot of 1.6 x 0.7 mm. All of it crosses the laser and falls into a cup below, which leads to the fan. A little clean
air comes in through a filter and keeps the lens and the glass clean. There is no flow meter. The sheet's thickness is known, so the length of each flash
tells how fast the air moves. This needs one calibration against a real flow meter.

**Signal.** The sensor board turns each flash into three signals of different strength, because the largest particle is thousands of times as bright as the smallest.
The processor on the main board finds the flashes, sizes and counts them, and holds the laser's brightness steady.

![Both circuit boards from above: main board 96 x 36 mm, sensor board 26 x 21.5 mm](images/board.png)

## What it should measure

The sizes come from the [size test](../checks/sizing/) that every OpenOPC design uses. Micro's input is
[`checks/sizing/instruments/micro.py`](../checks/sizing/instruments/micro.py), and the full answer is in
[`checks/sizing/results/micro.txt`](../checks/sizing/results/micro.txt). Micro passes all six of its rules.

| | |
| --- | --- |
| Size range | 0.3 to 40 µm |
| Smallest size, half of the particles counted | 0.26 µm for ordinary outdoor particles, 0.27 µm with ten times more stray light |
| Size error | up to 19% with light traced through the drawing. Our limit is 20%, so there is no margin |
| Two sizes told apart | if one is 1.51 times the other (limit 1.6) |
| Overlap | 4% of the particles missed at 1000 per cm³, 13% at 3000 per cm³ |
| Size classes | 23, with lower edges from 0.30, 0.35, 0.40, 0.60 and 0.72 µm upwards |

This holds from 0.75 to 1.3 times the design air speed. We claim nothing for faster air.

### What it does badly

- **Sizes near 0.5 µm.** Particles from 0.41 to 0.54 µm give the same flash. There is one class from 0.40 to 0.60 µm and no edge at 0.5 µm.
- **Counts in city air, smoke and dust** come out 13 to 17% too high above 0.3 µm, because some smaller particles look a little larger. The volume from
  0.3 to 2.5 µm, which PM2.5 follows, comes out at 110% in city air, 131% in smoke and 101% in dust.
- **Moist and dark particles.** In moist city air it counts 22% too few. Soot reads about a third too small.
- **The largest particles.** 88% of 30 µm particles reach the light, but only 68% of 40 µm. **Our goal is 80%, so 40 µm fails.** The number can be
  corrected by calculation, but few such particles are left to count.
- **Wind.** At 0.5 m/s along its top it takes in 84% of 5 µm particles, but only 65% of 20 µm. At 2 m/s it is 74% and 31%.
- **Thick smoke.** Above 1000 particles per cm³, flashes begin to overlap.
- **Fan.** Its pressure is an estimate. Too weak a fan still works. Too strong a fan needs a larger resistor in its wire.
- **Fog and drops** count as particles. The air is not dried.

## What has been tested, and how

Everything below was tested on drawings, circuit files and code. The versions are STEP file `10a31255a895` and main board
`029a3492` (the first digits of each file's SHA-256). The laser safety check on paper was done on these two as well. Change either, and it has to be done again.

| Test | Result | Main number | Script |
| --- | --- | --- | --- |
| Parts cut into each other | passed | none of 67 | [`checks/mechanical.py`](../checks/) |
| Fit with printing errors | passed | 14 of 14 sliding fits go together at their worst | the same |
| Taking it apart in order, key access | passed | 24 of 24 steps, 22 of 22 screws | the same |
| Printed parts closed and thick enough | passed | 11 of 11 | the same |
| Thumb press and a short drop | passed | 12.2 MPa, limit 12.5 (half the strength between layers) | the same |
| Focus wheel, laser aim, cover and trap moved through their travel | passed | laser tilts 2° and needs 1.4° | `analysis/moving_parts.py` |
| Spring, seals, switches, thin walls | passed | both cover switches open within 1.62 mm of lift, limit 1.7 | `analysis/parts_loads.py` |
| Gaps that let room air into the air path | passed | none of 0.15 mm or more | `analysis/leaks.py` |
| Rays through the drawn parts | passed | 97 to 99% of the light that the size test counts on | `analysis/traced_light.py` |
| Stray light | passed | 0.4 nW, 3.8 nW with dusty glass. The size test allows 8 nW | `analysis/stray_light.py` |
| Parts out of place | passed | 16 of 16 careful builds keep the size rules, 14 of 16 loose ones | `analysis/build_errors.py` |
| Air speed with a weak and a strong fan | passed | 0.80 to 1.28 times the design, limit 1.3. The fan's pressure is an estimate | `analysis/air_speed.py` |
| Air stream in 3D | passed | all particles from 0.3 to 30 µm cross the light | 3D flow model, not in the repository yet |
| Particles that get through the inlet, still air | **failed at 40 µm** | 88% at 30 µm, 68% at 40 µm, goal 80% | the same |
| Flashes through the real counting code | passed | 95% of 0.30 µm particles found, no false counts in 5 minutes | [`firmware/tests`](firmware/README.md) |
| Board rules, schematic against board | passed | no errors, 5 warnings about lettering and outlines | KiCad 9 |
| Sensor board's three signals | passed | cover 0.3 to over 40 µm | `electronics/analysis/` |
| One fault at a time in the laser circuit | passed | 271 faults, at most 3 mA with a switch open | circuit simulation, not in the repository yet |
| Two faults at once | see below | 60 of 19,295 pairs leave the laser on | the same |
| Laser light that leaves the closed box | passed | about 0.08 mW at most up the slot, with something white in the beam. Limit 0.2 mW | separate ray trace, not in the repository yet |
| Heat | passed | laser 16 °C above the room, 26 °C at worst | `analysis/laser_heat.py` |

Two faults at once can leave the laser on with the cover open, and so can a damaged cable that joins a supply wire to a switch line. The tests for builders
look for hidden faults one at a time.

**Only real hardware can show:** the fan's pressure and the shape of its outlet, which laser pin is joined to its case, how far the laser's lens stands
out of its holder, how the bent pins of the trap switch sit, how black the prints are, and the real stray light and laser flicker. Measure the first four before you
print the block and the base.

## Building it

These steps were tried only in the 3D model. Read them all before you start.

**Print** the parts in `cad/print/`. They already lie the right way up. Names that end in `_resin` are for black resin, the others for black PETG. Hold a bright
torch behind each part in a dark room. No light may come through.

**Fan cable.** A fuse (0.125 A) and a resistor (18 ohm, 3 W, fusible) go into the fan's plus wire, first the plug, then the fuse, then the resistor.
Both lie in the pocket under the main board, beside the fan.

- Leave no sharp solder ends. Put two layers of heat shrink over the fuse, the resistor and both ends, at least 5 mm past each joint.
- Give the cable its own tie right behind the fan plug. Don't share the laser cable's tie or sleeve.
- If the fuse has blown, find out why before you fit a new one. Never bridge it.

**Laser cable.** Put its four wires in a sleeve of their own. Leave the diode's own monitor pin unconnected, and insulate it.

**Main board.** Trim the pins of the cover switches J5 and J10 under the board to 1.5 mm or less, cover them with neutral silicone, and let it set.
R40 and R44 must stay empty.

1. Press the threaded inserts into the base.
2. Slide the **cylinder lens** into the block from the laser's end. Glue it in all the way round, because the glue also seals the air path.
3. Put in the **spring** and its cap. Push in the laser with its sleeve and focus wheel, and fit the three nylon screws.
4. Put the **filter** under its cap. Glue in the laser monitor photodiode and cover it with black silicone.
5. Glue the metal plate and the **black glass** into the beam trap. Then push the trap in until its cap lies fully against the block, so that no paper fits between, and glue it.
6. Lay the **curved mirror** on its ring, then the foam ring and the lid with two screws.
7. Screw on the **inlet slot**, then the **sensor board** with its gasket.
8. Push the **cup with its duct** into the block from below and close the seam with silicone. Fit the fan with its two seals.
9. Set the block on the base, with three screws from below.
10. Plug in the sensor and monitor cables, then lower the **main board**. The fan and laser cables pass through its notches. Round the notch edges with fine sandpaper first, and put a blob of
    silicone on both sides of each notch afterwards.
11. With the power off, pull gently on every cable. Nothing may be able to touch the laser plug.
12. Glue the metal plate and the rubber switch pads into the cover.

The mirror and the photodiode have no adjusters, so these limits matter: mirror ring within 0.12 mm sideways and 0.15 mm in height, photodiode within 0.25 mm, laser sheet within
0.1 mm sideways, slot within 0.12 mm.

### Tests for builders, before the laser is plugged in

**These have only been simulated.** Fit a 47 ohm, 1/4 W resistor in place of the laser, between pins 1 and 3 of J6, and load `interlock_test.bin`, which
is built with the [firmware](firmware/README.md). **It may only ever run with the resistor, never with the laser,** because it keeps the laser lines switched on.

1. Cover open, 10 kohm from TP4 to ground: TP4 must read below 0.5 V, and the red light D4 must stay dark.
2. Cover open, 5 V fed into TP4 through 10 ohm: the voltage across the 47 ohm resistor must stay below 0.1 V. Take the wire off afterwards.
3. Cover closed, current flowing: open each cover switch by itself, then the trap switch. The current must stop each time. Repeat this whenever the trap has been out,
   because the program can't notice a trap switch that is stuck.
4. Power off, meter across each part: R19 and R41 above 20 kohm, R42 and R49 above 10 kohm.
5. Meter on each switch: pins 1 and 2 must connect when it is pressed.
6. Lift the cover slowly and measure right above each cover switch. Each must open before the cover has risen **1.7 mm** there.
7. The trap switch must be closed with the trap in place, and must open when the trap's arm is bent away by 1.7 mm. Repeat this too whenever the trap has been out. If a switch doesn't close, a thin shim under its pad is allowed.
8. Find out with a diode tester which laser pin is joined to its case. If the cathode is, that is the better case. If the anode is, the metal holder carries the supply voltage: insulate all of it, keep every
   metal part 3 mm away, insulate the temperature sensor too, and check with a meter that the holder touches nothing.

Then follow the firmware's own [list for the real board](firmware/README.md#what-only-the-real-board-can-show).

### Focus and aim

**Put on laser glasses with OD 2 or more from 650 to 665 nm before the power goes on. Keep them on until step 4 has shown less than 0.2 mW everywhere.**

Only with the cover closed, except to turn something, and **with all power unplugged while you turn it**. Never look into the funnel.

1. Leave jumper JP1 off, which keeps the laser below 16.5 mA. `fan on` starts the air, `laser focus 16` switches the laser on for 30 s, and `burst` shows the
   flashes from room air.
2. Turn the focus wheel through the slot in the back of the block, a tenth of a turn at a time. Turn the two side screws and the top screw to aim.
3. The flashes get higher as the aim gets better, and shorter as the focus gets better. Nobody has tried this yet, so expect to need patience.
4. Fit JP1 only after that, and do the firmware's [set-up](firmware/README.md#set-up-a-new-instrument). With the cover closed, a power meter must read below 0.2 mW everywhere around the box and above the funnel.

A knock of about 10 times gravity can lift the laser off its screws for a moment, so check the aim after a drop. After switching on or shaking, let the fan run for a minute before you
trust the counts.

## Cost

About $265 for one and $109 each for 100, without shipping and tax. The mirror is the most expensive part, at $54.50. Many prices are estimates, marked in
[`parts.csv`](parts.csv) and [`electronics/board-parts.csv`](electronics/board-parts.csv). The price for one assumes that you solder the boards yourself. Factory
soldering of the smallest order adds about $100 to $150.

## Files

- `cad/openopc_micro.step`: the whole instrument. `cad/print/`: the eleven printed parts. `cad/source/`: editable source, in Partdown, the text format of
  Claude's 3D Builds page
- `electronics/`: schematics and routed boards for KiCad 9, main board and sensor board, with factory files
- `firmware/`: the program for the main board and its tests
- `analysis/`: light, air, heat, leak and assembly calculations with their outputs. `paths.py` tells them where the drawing is
- `parts.csv`: parts list
