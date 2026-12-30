# OpenOPC Micro

An optical particle counter for 0.3 to 40 µm that needs no pump. A small fan draws the sample. The box is 105 x 43 x 45 mm,
and one curved mirror collects the scattered light. The numbers on this page come from calculation and simulation.

[![Computer rendering of the closed instrument, a flat black box with a round funnel for the air on top](images/closed.png)](https://claude.ai/artifact/2bt9B1JbNZkhzw89rGgCUX)

**[Open the 3D model of Micro](https://claude.ai/artifact/2bt9B1JbNZkhzw89rGgCUX)**

## Fitting it into your equipment

![Micro inside another box: the wall above has a hole over the funnel with a foam ring, used air leaves through a vent on the left](images/install.png)

| | |
| --- | --- |
| Air in | the funnel on top |
| Air out | the left end, beside the plugs, about 40 cm³/s. Most of it is room air that cools the box |
| Sample flow | 2.8 cm³/s, 2.1 to 3.5 cm³/s over the fan maker's tolerance and the supply range |
| Mounting | three M3 threaded inserts in the bottom |
| Supply | 4.75 to 5.25 V, about 0.25 A, up to 0.45 A while the memory card writes. From USB-C or the host plug |
| Air around it | up to 50 °C, or 38 °C in the worst case, with 5.25 V and the memory card writing all the time. The laser must stay below 60 °C and the clock battery below 85 °C |
| Also measures | air pressure, and the temperature of the air at the slots in the right end |
| Records without a computer | on a micro-SD card. The slot is inside, under the cover. A clock with its own small battery keeps the time for about half a year without power, by the data sheets |

1. Cut a round hole of 16 mm in the wall above, and drill three holes of 3.4 mm in the plate below. The drawing gives the places, and
   [`cad/host_cutout.dxf`](cad/host_cutout.dxf) has them at full size.
2. Lay a ring of soft closed-cell foam around the funnel, 14 mm inside, 22 mm outside and 2 mm thick. It keeps the air inside your
   equipment out of the sample. Leave the space above the hole open, because the largest particles enter by settling.
3. Screw Micro down with three M3 screws. **They may go at most 5 mm into the box.** The wall sits 45.8 mm above the plate and squeezes the foam to 1.2 mm.
4. Leave 15 mm free on the left for the plugs. Give the used air a vent of at least 2 cm², away from the hole above the funnel.
   Leave 10 mm free on the right, where three slots let in the air for the temperature sensor and for cooling. Inside your equipment the sensor measures the air there, not the air outside.
5. The foam covers the label "LASER BELOW". Write this on your wall, beside the hole: **"Laser below. Unplug before cleaning the inlet."**

![Drawing of the hole above the funnel and of the three screw points, in millimetres](images/mounting.png)

Outdoors, or where air moves along your wall, bring the funnel as close to the outside as you can. Behind this wall, 83% of 10 µm particles get in at a wind of 0.5 m/s. At 2 m/s
it is 36 to 55% at 10 µm and almost none at 20 µm (calculated).

Standing free, Micro needs none of this. Leave the space above the funnel open, and keep the label **"LASER BELOW"** readable. Less than 1% of the used air comes back to the funnel.

Keep it upright and out of strong wind. Put no filter or mesh over the funnel. Unplug USB and the host plug before you clean the funnel or open the box.

### Host plug

The plug and its pins are the same as on [OpenOPC Nano](../nano/README.md#plug), so one cable fits both: JST GH, 8 pins, 1.25 mm apart, with a lock.
The cable side is GHR-08V-S.

| Pin | Name | What it does |
| --- | --- | --- |
| 1 | 5V | supply, 4.75 to 5.25 V. Allow 450 mA |
| 2 | GND | ground |
| 3 | TX | serial data out, 3.3 V, 115200 baud |
| 4 | RX | serial data in, 3.3 V |
| 5 | USB D- | the same data over USB, for a computer |
| 6 | USB D+ | |
| 7 | LOOP OUT | join to pin 8 to allow the laser. Open means that the laser has no power |
| 8 | LOOP IN | the other end of the loop. It is not ground |

**Micro always needs this plug, also when it runs from USB-C.** For simple use, join pins 7 and 8 in it and leave the others empty. If your equipment has
a door, put its switch in this loop, and the laser goes off when the door opens or the cable breaks. **Keep pins 7 and 8 away from everything else.** If they
touch each other, or if pin 8 touches 3.3 or 5 V, your door switch no longer turns the laser off. The three switches inside Micro still do.

Use USB in one place at a time, at the USB-C socket or at pins 5 and 6. The two are joined on the board.

## How it works

![The instrument with its cover off, seen from behind, with the main parts labelled](images/inside.png)

![Cut along the laser, seen from above: laser, cylinder lens, air stream, curved mirror and photodiode](images/light-path.png)

**Optics.** A red 10 mW laser runs at 8.5 mW. A cylinder lens focuses its beam into a sheet, 2.6 mm wide and 0.03 mm thick where it crosses the sample.
The sheet ends on black glass. Behind the glass is a metal plate, in case the glass is missing. One curved
mirror, 25 mm wide and 18 mm away, collects the scattered light onto a photodiode on the opposite side. It collects
about a tenth of all the light that a particle scatters.

![Upright cut along the laser, showing the flow path](images/air-path.png)

**Flow.** The fan pulls the sample through a slot of 1.6 x 0.7 mm. All of it crosses the laser and falls into a cup below, which leads to the fan. About
2.4 cm³/s of filtered purge air comes in beside it, through one layer of a dust mask, and keeps the lens and the glass clean. Both leave through one hole of 1.1 mm in front of the fan.
About half of the fan's pressure drops across this hole, so fans that differ make little difference to the flow. Two more holes let the fan pull room air through the box. The sheet's thickness is known,
so the transit time of each particle gives the flow velocity. One calibration against a flow meter turns that into the sample flow.

**Signal.** The sensor board amplifies each pulse in three gain stages, because the scatter signal spans several orders of magnitude from the smallest to the largest particle.
The processor on the main board detects the pulses, sizes and counts them, and holds the laser power constant.

**Temperature and pressure.** The air's temperature is measured by a thermistor at the end of a thin finger of the main board, right behind the slots in the case. The fan keeps room air moving past it. The finger is narrow and its
copper is thin, so little of the board's warmth gets there. The pressure sensor on the board also measures how warm the board is, and the program uses that to take out the rest.

![Both circuit boards from above: main board 99 x 36 mm with the thin finger for the temperature sensor on the right, sensor board 26 x 21.5 mm](images/board.png)

## Design specifications

The sizes come from the [size test](../checks/sizing/) that every OpenOPC design uses. Micro's input is
[`checks/sizing/instruments/micro.py`](../checks/sizing/instruments/micro.py), and the full answer is in
[`checks/sizing/results/micro.txt`](../checks/sizing/results/micro.txt). Micro passes five of the six rules. The median diameter bias exceeds 20% in the sweep.

| | |
| --- | --- |
| Size range (optical diameter) | 0.3 to 40 µm |
| 50% counting efficiency at | 0.26 µm for ambient aerosol (refractive index 1.50), 0.27 µm with ten times more stray light |
| Largest median bias in the simulation | +82% at 2.7966 µm for ambient aerosol |
| Sizing resolution | separates two diameters with a ratio of 1.51 (limit 1.6) |
| Inlet transmission, still air | at least 96% from 1 to 50 µm aerodynamic diameter |
| Coincidence loss | 4% at 1000 particles per cm³, 13% at 3000 per cm³ |
| Size bins | 13, with edges at 0.30, 0.37, 0.60, 0.69, 0.88, 1.6, 3.1, 3.9, 4.9, 10, 14, 20, 28 and 37 µm. Larger particles are counted together |

This holds from 0.75 to 1.4 times the design flow velocity.

### Limits to know about

- **Sizes near 0.5 µm.** The response function has a plateau from 0.41 to 0.54 µm. One bin therefore covers 0.37 to 0.60 µm, and there is no edge at 0.5 µm.
- **Number concentrations in urban aerosol, smoke and dust** come out 8 to 13% too high above 0.3 µm, because some smaller particles are sized above the edge. The volume concentration from
  0.3 to 2.5 µm, which PM2.5 follows, comes out at 108% in urban aerosol, 127% in smoke and 101% in dust.
- **Humid and absorbing aerosol.** Hygroscopic growth lowers the refractive index. In humid urban aerosol the size table for ambient aerosol gives 9% too few particles and 20% too little volume. Above
  about 75% relative humidity, send `set particles 2`, which picks a table for a refractive index of 1.45. Count and volume then come out as for ambient aerosol. Soot is undersized by about a third.
- **The largest particles** are rare, so counting statistics need a longer sampling time.
- **Wind.** In a crosswind of 0.5 m/s, the inlet efficiency is 89% at 5 µm and 74% at 20 µm. At 2 m/s it is 80% at 5 µm, 63% at 10 µm and 13% at 20 µm.
- **Dense aerosol.** Above 1000 particles per cm³, coincidence becomes noticeable.
- **Fan.** The duct, the seals and the base fit the fan in the parts list. Another blower of the same size has its outlet and wires elsewhere.
- **Fog and droplets** count as particles. The sample is not dried.

## What has been tested, and how

Everything below was tested on drawings, circuit files and code. The versions are STEP file `91518cce43d1` and main board
`0e5051a8` (the first digits of each file's SHA-256). The laser safety check on paper belongs to these two. Change either, and it has to be done again.

![Left, a cut through the air jet coloured by speed. Right, the speed across the jet at the laser](images/airflow.png)

3D CFD of the jet, cut across the laser. The jet from the slot stays narrow until the catch cup below takes it in. The grey band holds the middle
90% of the particles.

![Inlet efficiency against aerodynamic diameter, in still air and in wind](images/inlet.png)

Inlet efficiency of the funnel in the same model, in still air and in a crosswind.

| Test | Result | Main number | Script |
| --- | --- | --- | --- |
| Parts cut into each other, with both circuit boards from KiCad and a memory card in its slot | passed | none of 77 | [`checks/mechanical.py`](../checks/) |
| Fit with printing errors | passed | 14 of 14 sliding fits go together at their worst | the same |
| Taking it apart in order, key access | passed | 25 of 25 steps, 22 of 22 screws | the same |
| Printed parts closed and thick enough | passed | 11 of 11 | the same |
| Thumb press and a short drop | passed | 12.2 MPa, limit 12.5 (half the strength between layers) | the same |
| Focus wheel, laser aim, cover and trap moved through their travel | passed | laser tilts 2° and needs 1.4° | `analysis/moving_parts.py` |
| Spring, seals, switches, thin walls | passed | both cover switches open within 1.62 mm of lift, limit 1.7 | `analysis/parts_loads.py` |
| Gaps that let room air into the air path | passed | none of 0.15 mm or more | `analysis/leaks.py` |
| Rays through the drawn parts | passed | 97 to 99% of the light that the size test counts on | `analysis/traced_light.py` |
| Stray light | passed | 0.4 nW, 3.8 nW with dusty glass. The size test allows 8 nW | `analysis/stray_light.py` |
| Parts out of place | passed | 16 of 16 careful builds and 14 of 16 loose ones pass the check at five reference sizes | `analysis/build_errors.py` |
| Flow velocity with a weak and a strong fan | passed | 0.78 to 1.37 times the design, limits 0.75 and 1.4 | `analysis/air_speed.py` |
| Particle trajectories in 3D | passed | all particles from 0.3 to 40 µm cross the laser sheet | 3D flow model |
| Inlet transmission, still air | passed | at least 96% from 1 to 50 µm at the design flow | the same |
| Scatter signals through the real counting code | passed | 92% of 0.30 µm particles found, no false counts in 5 minutes | [`firmware/tests`](firmware/README.md) |
| Board rules, schematic against board | passed | no errors, 4 warnings about part outlines on the main board | KiCad 9 |
| Sensor board's three signals | passed | cover 0.3 to over 40 µm | `electronics/analysis/` |
| One fault at a time in the laser circuit | passed | 291 faults, at most 1 mA with a switch open | `electronics/analysis/laser_faults.py` |
| Two faults at once | see below | 61 of 21,805 pairs leave the laser on | the same, with `--pairs` |
| Laser light that leaves the closed box | passed | about 0.10 mW at most up the slot, with something white in the beam. Limit 0.2 mW. Nothing comes out of the slots for the temperature sensor | separate ray trace |
| Heat | passed | laser 8 °C above the room, 17 °C at worst. Clock battery 21 °C above the room, 46 °C at worst | `analysis/laser_heat.py`, heat map of the board |
| Air temperature sensor | passed | about 1 °C above the room before the program corrects it | heat map of the finger |

Two faults at once can leave the laser on with the cover open, and so can a damaged cable that joins a supply wire to a switch line. The tests for builders
look for hidden faults one at a time.

**Measure on your own parts:** how far the laser's lens stands out of its holder. Do this before you print the block. Then check how black the prints are, and later the stray light and the laser's flicker.

## Building it

Read all the steps before you start.

**Print** the parts in `cad/print/`. They already lie the right way up. Names that end in `_resin` are for black resin, the others for black PETG. Hold a bright
torch behind each part in a dark room. No light may come through. The thin wall inside the cover, behind the three slots, is part of the cover and black like it.

**Fan cable.** A fast fuse (0.375 A, no larger) goes into the fan's plus wire, the red one. It comes first after the plug, and stands in the pocket under the main board, beside the fan. The wires leave the top of the fan.
Run them through the notch of the main board, not over its edge.

- Leave no sharp solder ends. Put two layers of heat shrink over the fuse and both ends, at least 5 mm past each joint.
- Give the cable its own tie right behind the fan plug. Don't share the laser cable's tie or sleeve.
- If the fuse has blown, find out why before you fit a new one. Never bridge it.

**Laser cable.** Put its four wires in a sleeve of their own. Leave the diode's own monitor pin unconnected, and insulate it.

**Main board.** Trim the pins of the cover switches J5 and J10 under the board to 1.5 mm or less, cover them with neutral silicone, and let it set.
R40 and R44 must stay empty.

**The three safety switches** only work the right way round. The case of each one has a C moulded beside one pin. That pin goes into the hole marked C on the board. The wrong way round, the laser
gets no power.

- The trap switch J11 must be the type D2F-01F-A1. It lies on the board with its writing down. The similar D2F-01F-A has its pins bent to the other side and doesn't work here.
- Push J11 along until the back of its case touches the printed line, hold it flat and solder it. Then fill the two round holes in its case with epoxy, down to the board. The rubber pad on
  the trap can push with 6 N, too much for three thin pins alone.
- Use a thick epoxy and keep it away from the lever and the plunger. The switch isn't sealed, and a plunger glued down means a switch that is stuck closed. Let it cure, then repeat tests 3,
  5 and 7 below.

**Clock battery.** Solder its holder BT1 to the back of the main board, and slide in the cell with its plus side facing you. The wrong way round it can destroy the processor. Use only the rechargeable MS621T, because the board
charges it. A cell that cannot be recharged can leak or burst, and the similar MS621FE may only be 60 °C warm. This one gets about 71 °C when Micro runs in a room of 50 °C.

1. Press the threaded inserts into the base.
2. Slide the **cylinder lens** into the block from the laser's end. Glue it in all the way round, because the glue also seals the air path.
3. Put in the **spring** and its cap. Push in the laser with its sleeve and focus wheel, and fit the three nylon screws.
4. Cut one layer of felt, 12 x 12.6 mm, from an N95 or FFP2 mask. This is the **filter**. Put it under its cap. Glue in the laser monitor photodiode and cover it with black silicone.
5. Glue the metal plate and the **black glass** into the beam trap. Then push the trap in until its cap lies fully against the block, so that no paper fits between, and glue it.
6. Lay the **curved mirror** on its ring, then the foam ring and the lid with two screws.
7. Screw on the **inlet slot**, then the **sensor board** with its gasket.
8. Push the **cup with its duct** into the block from below and close the seam with silicone. Drill the 1.1 mm hole in the duct clean, because it sets the flow. Stick a 1 mm sponge ring on
   the intake side of the fan, and the 2 mm ring round the air opening inside the cover. The base has a shallow seat for the fan.
9. Set the block on the base, with three screws from below.
10. Plug in the sensor and monitor cables, stick a 3 mm sponge pad on top of the fan, then lower the **main board**. Don't press on its thin finger on the right. The fan and laser cables pass through its notches. Round the notch edges with fine sandpaper first, and put a blob of
    silicone on both sides of each notch afterwards.
11. With the power off, pull gently on every cable. Nothing may be able to touch the laser plug. If you want to record without a computer, slide the memory card into its socket from the front.
12. Glue the metal plate and the rubber switch pads into the cover.

The cover goes on with three black countersunk screws, ISO 10642 M3 x 8, and a 2 mm hex key. Their heads sit just below the surface. Lower the cover straight down, so that its two tabs go into the notches at the back of the base. Turn the screws only until the heads stop, because a cone-shaped head can split the plastic.

The mirror and the photodiode have no adjusters, so these limits matter: mirror ring within 0.12 mm sideways and 0.15 mm in height, photodiode within 0.25 mm, laser sheet within
0.1 mm sideways, slot within 0.12 mm.

### Tests for builders, before the laser is plugged in

The laser is class 3B when the box is open. Before applying power, check the [eyewear requirements](../SAFETY.md#nano-and-micro-eyewear). General advice and courses are in the [laser safety checklist](../SAFETY.md).

Do all of these on every board you build. Fit a 47 ohm, 1/4 W resistor in place of the laser, between pins 1 and 3 of J6, and load `interlock_test.bin`, which
is built with the [firmware](firmware/README.md). **It may only ever run with the resistor, never with the laser,** because it keeps the laser lines switched on.

The host plug with pins 7 and 8 joined must be in for all of these tests. Without it nothing gets power, and a dead circuit would seem to pass.

1. Cover open, 10 kohm from TP4 to ground: TP4 must read below 0.5 V, and the red light D4 must stay dark.
2. Cover open, 5 V fed into TP4 through 10 ohm: the voltage across the 47 ohm resistor must stay below 0.1 V. Take the wire off afterwards.
3. Cover closed, current flowing: open each cover switch by itself, then the trap switch, then the loop between pins 7 and 8 of the host plug. The current must stop each time. Repeat this whenever the trap has been out,
   because the program can't notice a trap switch that is stuck.
4. Power off, meter across each part: R19 and R41 above 20 kohm, R42 and R49 above 10 kohm, R31 above 0.9 kohm.
5. Meter on each switch: pins 1 and 2 must connect when it is pressed.
6. Lift the cover slowly and measure right above each cover switch. Each must open before the cover has risen **1.7 mm** there.
7. The trap switch must be closed with the trap in place, and must open when the trap's arm is bent away by 1.7 mm. Repeat this too whenever the trap has been out. If a switch doesn't close, a thin shim under its pad is allowed.
8. By the maker's drawing the laser's case is joined to its supply pin (3, the anode), so **the metal holder carries the supply voltage**. Insulate all of it, keep every metal part 3 mm away, insulate the
   temperature sensor too, and check with a meter that the holder touches nothing. A diode tester shows whether your laser really has its case on pin 3. If it is on the cathode, that is less
   risky, but insulate the holder all the same.

Then follow the firmware's own [checks on a new board](firmware/README.md#checks-on-a-new-board).

### Focus and aim

**Put on [laser eyewear](../SAFETY.md#nano-and-micro-eyewear) marked for at least OD 2 over 645–680 nm before the power goes on. Keep them on until step 4 has shown less than 0.2 mW everywhere.**

Only with the cover closed, except to turn something, and **with all power unplugged while you turn it**. Never look into the funnel.

1. Leave jumper JP1 off, which keeps the laser below 16.5 mA. `fan on` starts the air, `laser focus 16` switches the laser on for 30 s, and `burst` shows the
   scatter signals of particles in room air. By the data sheet a laser may need anything from 5 to 20 mA before it starts, and usually 11 mA. One that needs more than 16 mA can't be focused this
   way. Use another one, and don't fit JP1 to get round it.
2. Turn the focus wheel through the slot in the back of the block, a tenth of a turn at a time. Turn the two side screws and the top screw to aim.
3. The scatter signals get higher as the aim gets better, and shorter as the focus gets better.
4. Fit JP1 only after that, and do the firmware's [set-up](firmware/README.md#set-up-a-new-instrument). With the cover closed, a power meter must read below 0.2 mW everywhere around the box and above the funnel.

A knock of about 10 times gravity can lift the laser off its screws for a moment, so check the aim after a drop. After switching on or shaking, let the fan run for a minute before you
trust the counts.

## Cost

About $278 for one and $121 each for 100, without shipping and tax. The mirror is the most expensive part, at $54.50. Many prices are estimates, marked in
[`parts.csv`](parts.csv) and [`electronics/board-parts.csv`](electronics/board-parts.csv). The price for one assumes that you solder the boards yourself. Factory
soldering of the smallest order adds about $100 to $150.

## Files

- `cad/openopc_micro.step`: the whole instrument. `cad/host_cutout.dxf`: the holes for your equipment. `cad/print/`: the eleven printed parts. `cad/source/`: editable source, in Partdown, the text format of
  Claude's 3D Builds page
- `electronics/`: schematics and routed boards for KiCad 9, main board and sensor board, with factory files
- `firmware/`: the program for the main board and its tests
- `analysis/`: light, air, heat, leak and assembly calculations with their outputs. `paths.py` tells them where the drawing is
- `parts.csv`: parts list
