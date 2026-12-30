# OpenOPC Nano

An optical particle counter module that goes inside other equipment. It counts single particles, sorts them into four wide size bins
and derives PM10. It is not made for fine sizing.

It is a plain box of 42.6 x 33 x 12 mm. It lies flat in your device, held by four screws from below. Air goes in and out through one side,
and one 8-pin plug carries power and data.
The numbers on this page come from calculation and simulation.

[![The closed black module from above, and from below with its foam seal, inlet, outlet, plug and four screw holes](images/module.png)](https://claude.ai/artifact/VdHGTb18e8AyjdnEJPx6jS)

**[Open the 3D model of Nano](https://claude.ai/artifact/VdHGTb18e8AyjdnEJPx6jS)**

## Fitting it into your equipment

![Two steps: Nano lies flat on the floor of a device with its openings at the side wall, and four screws come up through the floor](images/attach.png)

Nano lies on its flat bottom, lid up. The side with the two openings faces a side wall of your device, with a foam seal between them. Four screws
come up through the floor into Nano's corners.

![Cut through the module, parallel to the floor, with the side wall and the foam seal](images/install.png)

1. **Holes.** Cut the two openings into a side wall that touches the air you want to measure, and drill the four screw holes into the floor. The
   drawing is in [`cad/host_cutout.dxf`](cad/host_cutout.dxf). **Keep the openings facing sideways when the device is in use.**
   - Sideways, the inlet efficiency is about 89% at 5 µm and 60% at 10 µm, in calm or slowly moving air.
   - Not down. In calm air the large particles settle away from the openings, and nothing above 7 µm gets in.
   - Facing up, all of them get in, but so do settling dust and drops.
2. **Threads.** The four holes in Nano's bottom are 1.6 mm wide. Cut an M2 thread into each with a hand tap, and blow out the dust. Do the same
   with the four holes under the lid before you put Nano together.
3. **Foam.** Stick the 2 mm foam seal on the module. Its middle bar keeps the exhaust away from the inlet.
4. **Screws.** Push Nano against the side wall and put in four countersunk M2 x 6 screws from below. They fit a floor that is 2 to 3 mm thick.
   **A screw must not go more than 4 mm into Nano**, because the holes are 4.6 mm deep. Tighten them gently, and keep the lid closed.
5. **Cable.** Push in the plug from the short side. Leave about 12 mm there for the plug and the bend of its cable.
6. **Label.** Put this on your side wall next to the inlet: **"Laser below. Unplug before cleaning the inlet."**

If there is no floor in the right place, the optional printed [`wall_bracket`](cad/print/wall_bracket.stl) uses the same four holes, with M2 x 6 screws
and never longer ones. It then hangs on the side wall with two M3 x 8 countersunk screws and nuts, 54.2 mm apart. Print it in black PETG,
flat side down.

If a cover or grille sits closer than about 100 mm in front, add the printed [`divider`](cad/print/divider.stl) between the openings, cut so that it touches the
cover, and glue it to the side wall.

![Drawing of the two openings in the side wall and the four screw holes in the floor, in millimetres](images/mounting.png)

| | |
| --- | --- |
| Air in and out | both on the same side, about 17 mm apart, sealed from the inside of your equipment |
| Flow | about 16 cm³/s in total, of which about 0.33 cm³/s is the sample flow through the laser sheet |
| Space in your device | 42.6 mm wide, 34.2 mm deep from the side wall and 12 mm high, plus the cable |
| Screws | four M2 x 6, countersunk, in a rectangle of 35.8 x 26.2 mm |
| Heat | about 1 W. The laser runs 13 °C above the air around the module, 23 °C at worst. It must stay below 60 °C |
| Air around the module | up to 35 °C with a typical laser. In warmer air the laser power drops, and the counting efficiency falls for the smallest particles |

Don't put a filter or fine mesh over the openings, and keep strong air streams off them.

### Plug

JST GH, 8 pins, 1.25 mm apart, with a lock. The cable side is GHR-08V-S.

| Pin | Name | What it does |
| --- | --- | --- |
| 1 | 5V | supply, 4.75 to 5.25 V. Allow 250 mA |
| 2 | GND | ground |
| 3 | TX | serial data out, 3.3 V |
| 4 | RX | serial data in, 3.3 V |
| 5 | USB D- | the same data over USB, for a computer |
| 6 | USB D+ | |
| 7 | LOOP OUT | join to pin 8 to allow the laser. Open means that the laser has no power |
| 8 | LOOP IN | the other end of the loop. It is not ground |

For simple use, join pins 7 and 8 in the cable. If your equipment has a door, put its switch in this loop, and the laser
goes off when the door opens or the cable breaks. **Keep pins 7 and 8 away from everything else.** If they touch each other,
or if pin 8 touches 3.3 or 5 V, your door switch no longer turns the laser off. The switches under the module's own lid
still do.

## How it works

![The module with lid, board and light path cover taken away, main parts labelled](images/inside.png)

- **Optics.** A small plastic lens focuses a 5 mW red laser onto the jet. A glass rod spreads the beam sideways
  into a sheet about 12 µm thick. The sheet ends on a shiny black plate that mirrors what it does not
  swallow into a corner.
- **Flow.** A small blower pulls the sample through a brass 3D printer nozzle with a 0.6 mm hole. The whole jet crosses
  the laser sheet, so nearly every particle in it is detected. Most of the blower's air comes in through a slot beside the
  nozzle. It carries away heat and the exhaust.
- **Scatter.** A photodiode on the circuit board, 3 mm from the jet, detects the scattered light. It sits towards the forward
  direction, where particles scatter more light.
- **Sample flow.** There is no flow meter. The sheet's thickness is known, so the transit time of the particles gives the flow
  velocity. This needs one calibration against a flow meter.

![Cut along the light, with traced rays](images/light-path.png)

The red lines are laser rays, traced through the drawn parts. Everything on the circuit board is drawn from its KiCad file.

![The parts pulled apart: base, light path cover, circuit board, lid and screws](images/exploded.png)

![Both sides of the routed circuit board](images/board.png)

The circuit board, 39.8 x 30.2 mm with four copper layers. Left: the side that faces the light path, with the photodiode and the two lid switches.
Right: the side under the lid, with the processor.

### Sealing the module

The plug's opening and the edge of the lid are not airtight, so there is always outside air around the circuit board. It must not
get any further. If it reaches the fan, the jet almost stops. If it reaches the light, the jet slows down. So the way from the nozzle to the fan
is one closed duct: the light path cover is its lid, and a roof in the base covers its last part, beside the fan. Black silicone, black tape on the fan and a foam
frame close the seams. All six seals are needed: [`analysis/leaks.py`](analysis/leaks.py) follows every gap wider than 0.05 mm through
the drawing, and finds a way in as soon as one of them is left out.

1. **Nozzle.** Put silicone on its flat back face and around the last millimetre of its thread, then press it into its seat. Keep the hole free.
2. **Glass rod.** Put silicone into the bottom corners of its seat, press the rod in, and close both ends and the corners on top.
   Keep the middle of the glass clean, where the light goes through.
3. **Tape on the fan.** The fan draws air through both faces. Cover its plastic back completely with black tape of about 0.06 mm, including the arcs and the
   screw holes, and trim the tape at the edge. The metal face stays open.
4. **Fan.** It fits up to 4.3 mm thick and 18.2 mm wide. Spread a thin film of silicone, about 0.1 mm, on the ledge
   under it, up to the round edge but not over it. Lay the two wires into the groove beside the light path and press the fan down, metal face first. Then put a bead
   along the gap between the fan and the roof beside it, and fill the fan's two corners at the ends of the roof. Keep silicone out of the fan.
5. **Light path cover.** Spread the same thin film on the ledge around the light path, on the three low walls below the air jet and
   around the top of the rod's seat. Put a little on the side of the cover's small tooth too. Set the cover on it and press it down until the silicone
   has set. Then close the gap between the cover's end and the block above the nozzle. Keep the silicone out of the light path. Cover and
   fan can be cut free later with a thin blade.
6. **Photodiode.** Cut a frame of 6 x 6.5 mm with a hole of 4.2 x 4.7 mm from 0.8 mm foam, and stick it on the step around the photodiode's
   window. The circuit board squeezes it to about 0.5 mm.
7. **Fan wires.** The two wires come up through the notch in the light path cover, next to the fan. Lay them flat on the cover and the fan, as drawn: red to pad 1 of J2, black to
   pad 2. Cover them over their whole length with polyimide tape, from the groove to 3 mm before J2. **They pass 2.6 mm under parts of the laser circuit,
   and a bare red wire there could light the laser past both lid switches.** No bare wire may show except in the solder holes. Cut the ends flush on the far
   side of J2. Before you close the board, check that no wire is nicked and that none can lift toward the board.

Let all the silicone set before the circuit board goes in. Cut away anything that stands above the edge beside the lower switch. Then push
down the small tilting lever of both lid switches with a toothpick: each must spring back by itself. Do the same once
more after fitting the circuit board. A switch that sticks no longer turns the laser off. Print the base from the present
[`base.stl`](cad/print/base.stl): in a base from an older file, the pocket of one switch is too small and can jam it.

### Choosing the laser's lens

The lens in the holder must have a focal length of 2.5 to 4.6 mm. The seller does not list it, so check it before you glue anything: hold the lens
in front of a sheet of paper, opposite a bright window a few metres away, and move it until the window is sharp on the paper. The distance from the lens
to the paper is the focal length. The calculations on this page use 4 mm.

| Focal length | Laser power in the sheet | 50% counting efficiency at, ambient aerosol |
| --- | --- | --- |
| 2.5 mm | 3.5 mW | 0.29 µm |
| 4.0 mm | 2.1 mW | 0.31 µm |
| 4.6 mm | 1.6 mW | 0.33 µm |

The sheet is 12 to 14 µm thick in all three cases.

### Setting the laser's brightness

A laser diode needs more current when it is warm. At a fixed current, the light would fall from 5 mW to about 1 mW in a room at 35 °C.
So the firmware has to hold the light steady with the photodiode inside the laser's own can, and the current limit on the board must
leave room for that. The limit is set by R35 and R36:

1. With R36 empty the limit is 22 mA. Closed module, room at 20 to 25 °C: raise the current slowly and note where the can's photodiode
   starts to rise. This is the threshold, about 18 mA.
2. Threshold plus 5 mA gives about 5 mW, and 3.5 to 6 mW over the maker's limits. Its photodiode reading is the value to hold.
3. Fit R36 so that the limit is 6 mA above that current, and never above 33 mA: 4.3 kohm gives 30 mA, 3.0 kohm gives 33 mA.
   Don't use a diode with a threshold above 22 mA. It can't be held steady in warm air.

## What it should measure

All sizes come from the [size test](../checks/sizing/) that every OpenOPC design uses. Nano's input is
[`checks/sizing/instruments/nano.py`](../checks/sizing/instruments/nano.py), and the full answer is in
[`checks/sizing/results/nano.txt`](../checks/sizing/results/nano.txt). To repeat it, run `python sizing.py nano` in `checks/sizing`.

| | |
| --- | --- |
| PM10 | reads 23% too low in a model urban aerosol, 34% in dust and 43% in smoke, openings facing sideways. European rules allow 50% for a simple PM sensor. The [firmware](firmware/README.md#pm1-pm25-and-pm10) has then corrected for the inlet losses |
| Averaging time for PM10 | in urban aerosol, counting statistics alone give an uncertainty of 35% for one minute and 5% for one hour |
| Size bins | 0.35 to 1, 1 to 2.5, 2.5 to 5 and 5 to 10 µm, and everything larger. 89 to 98% of ambient particles land in the right one |
| 50% counting efficiency at | 0.31 µm for ambient aerosol (refractive index 1.50), 0.34 µm if there is three times more stray light |
| Coincidence loss | 1% at 1000 particles per cm³, 3% at 3000 per cm³ |

PM10 is derived from the number size distribution, assuming spheres with a density of 1.65 g/cm³. With a collocated reference instrument
you can correct it for your local aerosol.

The firmware also gives PM2.5 and PM1, and each value as an average over one hour.

### Limits to know about

- **PM2.5 and PM1.** In urban aerosol it misses about half of PM2.5 and more of PM1, because most of that mass is in particles smaller than
  0.35 µm. In dust, PM2.5 reads 12% too low. Don't rely on either in ordinary air.
- **Fine sizing.** The response function has a plateau between 0.45 and 0.9 µm, and there is only one bare photodiode and one wavelength.
  In the shared simulation the median diameter is up to 36% too small, near 0.78 µm.
  Two diameters there must differ by a factor of 1.63 to be resolved. That is why the size bins are wide.
- **An unpolarized laser.** The stray light was traced for a polarized laser, as these diodes are. If it isn't, there is up to 40% more
  stray light, and in urban aerosol up to 22% too few particles are counted.
- **Absorbing and humid aerosol.** Soot is undersized by about half. Hygroscopic growth lowers the refractive index and with it the scatter signal, and up to 30% fewer
  particles are counted.
- **Few large particles.** The sample flow is only 20 cm³/min. With one 5 µm particle per litre, it counts about one
  an hour. PM10 comes from few large particles, so use its average over an hour.
- **Inlet losses.** With the openings sideways, about 11% of 5 µm and 40% of 10 µm particles are lost by settling in the inlet. The nozzle then
  loses 7 to 11%. Together that is 47% at 10 µm. The firmware corrects PM10 for this, but not for wind: at 2 m/s along your wall, the inlet efficiency at 10 µm is 62% even
  without settling. These are aerodynamic diameters. Mineral dust is denser, so it is lost at physical diameters 1.3 times smaller.
- **Clogging.** Fibres can block a 0.6 mm hole. The transit time should show it by getting longer, because the flow slows down.
- **Fog and droplets** count as particles. The sample is not dried.

## What has been tested, and how

Everything below was tested on drawings, circuit files and code. Limits and scripts are named so that you can repeat it.

![Left, a cut through the air jet coloured by speed. Right, the speed across the jet at the laser](images/airflow.png)

3D CFD of the jet, cut along the laser. The particles (grey band) cross the laser in the fast core of the jet.

| Test | Result | Main number | Script |
| --- | --- | --- | --- |
| Parts cut into each other | passed | no two parts overlap | [`checks/mechanical.py`](../checks/) |
| Fit with printing errors | passed | every part keeps 0.16 mm or more of room | `checks/mechanical.py` |
| Taking it apart in order, screwdriver access | passed | 10 steps, 4 of 4 screws | `checks/mechanical.py` |
| Thumb press, 50 N on lid and base | passed | 16.7 MPa, limit 17.5 (half the resin's strength), bends 0.21 mm | `checks/mechanical.py` |
| Walls and overhangs for printing | passed | thinner than 0.4 mm: 1 mm² at most in one place, limit 10 | `checks/mechanical.py` |
| Module in a device: overlaps, order, screwdriver access | passed | no overlaps, 3 steps, 4 of 4 screws | `checks/mechanical.py nano_mount` |
| Screw points: 50 N pull off the floor, 50 N sideways, 30 N on the cable | passed | 13.9 MPa at most, limit 17.5 (half the resin's strength), bends 0.19 mm | `checks/mechanical.py nano_mount` |
| Print files against the 3D model | passed | the same within 0.01 mm | `analysis/print_files.py` |
| Board lifted or tilted: does the laser go off first? | passed | after 0.48 mm, light could get out at 1.0 mm | `analysis/board_tilt.py` |
| Rays through the drawn parts | passed | nothing touches an edge after the slit | `analysis/light_path.py` |
| Stray light | passed | 0.05 µW on the photodiode, 0.13 µW if the black plate is dusty, none found leaving the closed module in clean air | `analysis/stray_light.py` |
| Something white in the light, module closed | passed for a blink | about 0.1 mW up the air inlet, 0.5 mW with the worst single fault on the board, limit 1 mW, for any lens in the range. The firmware must then switch off within 0.1 s | separate ray trace |
| 200 modules with printing and gluing errors | passed | 96% of them count 95% of 0.5 µm particles | `analysis/tolerance.py` |
| Air jet in 3D, with room air around the circuit board | passed | 1.18 m/s at the laser with the fan at about 3.1 V, 0.6 mm wide, 6 µm off centre. 92% of particles up to 5 µm reach the laser, 90% at 10 µm, 68% at 20 µm | 3D flow model |
| Scatter signals through the real counting code | passed | 0 false counts in 60 s, 99.8% at 1000 per cm³ | `analysis/counting_test.py` |
| Sizes and PM10 | calculated | sizing bias 4% typical, at most 36%, near 0.78 µm. PM10 in model aerosols 17 to 49% too low before the firmware's correction, limit 50% | [`checks/sizing/`](../checks/sizing/) |
| Inlet efficiency with settling | no limit set | openings sideways: 87 to 91% at 5 µm and 51 to 64% at 10 µm, in still air and in draughts up to 0.3 m/s. Facing down: none of 10 µm in still air | 3D flow model |
| Board rules, schematic against board | passed | 0 open connections. One guard outline overlap accepted | KiCad 9 |
| Amplifier and laser driver | passed | 81° margin against ringing, no overshoot | `electronics/analysis/` |
| One fault at a time in the laser circuit | passed | 331 faults at the highest current limit, at most 0.62 mA with the lid or loop open | `electronics/analysis/laser_faults.py` |
| Two faults at once | see below | 396 of 54,615 pairs leave the laser on | the same, with `pairs` |
| Heat | passed | laser 23 °C above the air around it at worst | `analysis/heat.py` |
| Laser light in warm air | passed for a typical diode | full 5 mW up to 35 °C. A weak diode: 4.8 mW at 20 °C, 1.8 mW at 35 °C | `analysis/laser_warmth.py` |
| Gaps in the drawing that let room air into the light chamber or the fan | passed | none wider than 0.05 mm. Without any one of the six seals there is a leak | `analysis/leaks.py` |
| Exhaust drawn back into the inlet | use the divider under a cover | 3 to 5% of the sample in the open, in a draught of 0.3 m/s. With a cover 15 to 30 mm in front 7 to 27%, and at most 0.02% if the divider touches the cover | 3D flow model |

Two faults at once can leave the laser on with the lid open. In 73 of those pairs one of the two faults could have been there
unnoticed. The tests for builders below look for these hidden faults one at a time.

**Measure on your own parts:** how black the prints are, the stray light and laser flicker, the fan's pull with its back taped, and whether it
starts and runs evenly at about 3 V.

## Tests for builders, before the laser is fitted

The laser is class 3B when the module is open. Before applying power, check the [eyewear requirements](../SAFETY.md#nano-and-micro-eyewear). General advice and courses are in the [laser safety checklist](../SAFETY.md).

These steps come from simulation. Fit a 100 ohm resistor in place of the laser, between pads 2 and 3 of J3, and load the test program
`interlock_test.bin`, which [is built with the firmware](firmware/README.md#build-and-load). **It may only ever run with the resistor
fitted, never with the laser,** because it keeps the laser lines high while the lid is open.

1. Lid open, 10 kohm from TP9 to ground: TP9 must stay below 0.5 V. More means that the laser's 5 V supply is stuck on.
2. Lid open, 5 V fed into TP9 through 10 ohm: the voltage across the 100 ohm resistor must stay below 0.2 V. About 2 V means that
   the second barrier, a transistor clamp, has failed. Take the 10 ohm wire off afterwards.
3. Lid closed, laser line on: open each lid switch by itself, then the loop on pins 7 and 8. Each one must turn the current off.
4. Power off: LASER_ARM to ground must read about 4.1 kohm (8.2 kohm means that R25 or R26 is missing), R37 about 1 kohm,
   and R54 about 10 kohm. R54 keeps a stray voltage on the brightness signal away from the laser.
5. **Laser pins.** Lead 2 of the laser is its metal case. It joins the laser's anode and the cathode of the monitor, the small photodiode in the
   can. Lead 1 is the laser's cathode, lead 3 the monitor's anode. On J3, lead 3 goes to pad 1, lead 2 to pad 2 in the middle, and lead 1 to pad 3.
   The case sits at about 2.2 V, so nothing else may touch it. Check your diode with a tester before you solder it, with a wrist strap on. Red lead on
   the case, black on lead 1: about 1.6 to 2.2 V (some testers can't go that high and show nothing), and nothing the other way round. Black lead
   on the case, red on lead 3: about 0.5 to 0.7 V, and nothing the other way round in the dark. Any other result means that the diode must not be
   soldered in.
6. **Torch test.** In a dark room, hold a bright torch behind each printed part. No light may come through.
7. **Focus** with the printed gauge in `cad/tools/`: the laser runs at about 8 mA, too little for laser light, through two 200 ohm
   resistors soldered into its lead and insulated. A bare camera chip sits 1 mm closer than the air jet, because the glass rod, which the gauge
   doesn't have, moves the focus 1 mm away. Turn the lens only with the power off. It must be right to within about 40 degrees of a turn.

## What the firmware must do

- Turn the laser off within 0.1 s if stray light jumps or is too high, if the laser current is too high, or if it reads near zero while the
  laser is on. A white object in the inlet could otherwise send light up to the opening.
- Set LASER_EN and LASER_SET low at once when the lid or the loop opens, and never raise LASER_SET while either is open.
- Before every start, check that LASV_MON reads near zero with LASER_EN low, and that each lid switch has been seen open.
- Hold the light steady with the photodiode in the laser's can (PWR_MON). Raise the current from zero until the stored value is reached,
  never by a guess, and switch off when it reads 1.3 times that value. Say so when the current limit is reached first.
- That photodiode or its wire can fail. So switch off if the current limit is reached while PWR_MON reads less than half the stored value,
  and if PWR_MON reads near zero while the current is 3 mA or more above the diode's stored threshold.
- Switch off when the laser current is 3 mA above the hardware limit, and never allow more than 36 mA, whatever PWR_MON says.
- Only the builder can set the stored PWR_MON value, by a command, with the lid and the loop closed. The firmware never sets it by itself.
- Switch the laser off above 60 °C. The processor runs about as warm as the laser holder, so its own sensor will do.
- Get the flow velocity from the transit time of the particles, and hold it by adjusting the fan.

All of this is in the [firmware](firmware/), tested on simulated electronics and on an emulated processor. The counting code is shared
with OpenOPC Light and was used in the tests above.

## Cost

About $106 for one and $30 each for 100, without shipping, tax and calibration. Prices that are estimates are marked in
[`parts.csv`](parts.csv) and [`electronics/board-parts.csv`](electronics/board-parts.csv). The price for one assumes that you
solder the board yourself. Factory soldering of the smallest order adds about $150.

## Files

- `cad/openopc_nano.step`: the whole module. `cad/mounting.step`: the module in a corner of a device, with screws and cable.
  `cad/print/`: the three printed parts, the divider for when a cover sits close in front, and the optional wall bracket. `cad/tools/`: the focus gauge
- `cad/host_cutout.dxf`: openings in the side wall and screw holes in the floor. `cad/source/`: editable source, in Partdown, the text format of Claude's 3D Builds page
- `electronics/`: schematic and routed four-layer board for KiCad 9, 39.8 x 30.2 mm, and its simulations.
  `electronics/output/`: the files a board factory needs (Gerber, parts and position lists), and drawings of the schematic and the assembly
- `firmware/`: the program for the board, its tests, and how to set up a new module
- `analysis/`: light, air, noise, heat, leak, counting and tolerance calculations with their outputs
- `parts.csv`: parts list

Print the base, lid and light path cover in black resin. Dyed nylon is often black only on the surface, and pale plastic lets
laser light through.
