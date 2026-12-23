# OpenOPC Nano

A particle counter module that goes inside other equipment. It is 52.5 x 21 x 37 mm, has one flat face
for all its air, one 8-pin plug for power and data, and threaded holes for mounting.

> **Warning: this is an unbuilt design. Do not build or power it yet.**
>
> - Nothing here has been built or tested. Every performance number is calculated.
> - The laser diode can give 7 mW of red light, enough to injure an eye. Treat an open module
>   as class 3B. The [safety checklist](../SAFETY.md) was written for OpenOPC Light and does not
>   cover this housing. No laser safety check of Nano has been done.
> - Its circuit board has not been designed. The model shows only the outline and the large parts.

![Computer rendering of the closed black module, with a foam seal around the inlet and outlet](images/module.png)

## Fitting it into your equipment

![Cut through the module, screwed behind a wall with two openings](images/install.png)

1. Cut two openings and two screw holes in a wall that touches the air you want to measure. The
   drawing is in [`cad/host_cutout.dxf`](cad/host_cutout.dxf). A side wall is best. An opening that
   points up collects dust and drops.
2. Stick the 2 mm foam seal on the module. Its middle bar keeps the outlet air away from the inlet.
3. Fasten the module behind the wall in one of two ways:
   - two M2 screws through the wall into the air face, tightened until the foam is a little over half as thick
   - or four M2 screws into the flat side, from a host board or bracket that holds the module 1.2 mm
     from the wall
4. Push in the plug on the opposite side. Leave about 15 mm there for the plug and the bend of its cable.

![Drawing of the wall openings and the screw points, in millimetres](images/mounting.png)

| | |
| --- | --- |
| Air in and out | both on the same face, about 23 mm apart, sealed from the inside of your equipment |
| Air moved | about 0.1 litre a second in total. Only 25 cm³ a minute of it is measured |
| Screws | M2, up to 5 mm deep in the module |
| Cleaning | the nozzle sits in a plug that pulls out through the wall opening. The module stays in place |

Most of the air enters through the two slots next to the nozzle and only passes through the box. These slots also
lie between the outlet and the nozzle, so they should catch outlet air that drifts back. That has not been tested.
If the shell leaks a little, the leak joins this extra air and not the measured sample.

Don't put a filter or fine mesh over the openings, and keep strong air streams off them.

### Plug

JST GH, 8 pins, 1.25 mm apart, with a lock. The cable side is GHR-08V-S.

| Pin | Name | What it does |
| --- | --- | --- |
| 1 | 5V | supply, 4.75 to 5.25 V. Allow 250 mA. The estimate is about 130 mA |
| 2 | GND | ground |
| 3 | TX | serial data out, 3.3 V |
| 4 | RX | serial data in, 3.3 V |
| 5 | USB D- | the same data over USB, for a computer |
| 6 | USB D+ | |
| 7 | LASER LOOP | join to pin 8 to allow the laser. Open means the laser has no power |
| 8 | GND | ground, and the other end of the loop |

For simple use, join pins 7 and 8 in the cable. If your equipment has a door, put its switch in this
loop, and the laser goes off when the door opens or the cable breaks. The module's own cover switch is in the
same loop. Use either serial or USB for the data.

Pins 1 to 4 are in the same order as on OpenOPC Micro's socket.

## How it works

![Cut seen from above, showing the light path](images/light-path.png)

- **Light.** A small lens focuses the laser onto the air. A glass rod spreads the light sideways,
  which makes a sheet about 15 µm thick and 1.8 mm wide.
- **Air.** A brass 3D printer nozzle with a 0.6 mm hole makes a thin jet that crosses the sheet. The whole
  jet passes through the light, so nearly every particle in it is lit.
- **Flash.** A photodiode 3 mm away sees the flash. It sits a little downstream, because particles
  send more light forward, and because the flash then grows more steadily with size.
- **Air volume.** There is no flow meter. The sheet's thickness is known, so the length of each pulse gives the speed
  of the air. This needs one calibration against a real flow meter.

![The inside, with the main parts labelled](images/inside.png)

## Calculated performance

From [`analysis/nano_model.py`](analysis/nano_model.py), with its [output](analysis/nano_model_output.txt).

| | |
| --- | --- |
| Smallest size, half of the particles counted | 0.31 µm for calibration beads, 0.35 µm for a typical outdoor particle |
| Size classes | 7, from 0.3 to 10 µm. 52 to 96% land in the right class, and none is off by more than one |
| Overlap | 1% of particles lost at 1000 per cm³, 3% at 3000 per cm³ |
| Sample flow | 0.42 cm³/s |
| Parts | about $48 with several prices estimated, before the circuit board and shipping |

### What it does badly

- **Large particles.** About half of the 10 µm particles and 10 to 20% of the 5 µm ones hit the inside of the nozzle.
- **Rare particles.** The sample is small. With one 5 µm particle per litre, it counts one about every 40 minutes.
- **Clogging.** Fibres can block a 0.6 mm hole. The pulse length should show it, because the air slows down.
- **Focus.** The lens must be set to within about 0.5 mm of the right focus. 1 mm off costs a quarter of the signal.
- **Fog and drops** count as particles. The air is not dried.

## Test these first

1. The laser holder's lens: its focal length is assumed, and the sheet depends on it.
2. Stray light at the photodiode with no particles. The estimate uses 0.2 µW. At 1 µW the smallest size rises to about 0.4 µm.
3. The fan's pull at 2.8 to 5 V, since the model assumes a straight fan curve.
4. Whether outlet air comes back into the inlet, with smoke, behind a real wall.
5. The size of the real nozzle, switch and connector against the model.

## Still to do

- Lay out the board (about 11 cm² of space) and carry over Light's laser driver with a lower current limit
- Firmware: serial port on pins 3 and 4, flow from pulse length, and Nano's size table
- A laser safety check of the housing, the laser loop and the cover switch

## Files

- `cad/openopc_nano.step`: the whole module. `cad/print/`: the five printed parts as STL
- `cad/host_cutout.dxf`: wall openings and screw holes
- `cad/source/`: editable source, in Partdown, the text format of Claude's 3D Builds page
- `analysis/`: light, air, noise and sizing estimate. It needs the same Python packages as Light's scripts
- `parts.csv`: parts list

Print the shell and lid in black PETG, and the other three in black resin. Pale plastic lets laser light through.
