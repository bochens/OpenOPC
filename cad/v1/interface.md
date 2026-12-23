# OpenOPC v1 interface: housing and electronics

All sizes in mm. Values marked (guess) are not from a datasheet.

## Axes

The origin is the point where the air jet crosses the laser sheet.

- +X: the way the laser light travels. The laser sits at negative X, the beam trap at positive X.
- +Y: from the jet toward the mirror. The photodiode sits at negative Y, which is the front of the instrument.
- +Z: up. Sample air flows down.

## Optics

| Item | Value |
| --- | --- |
| Mirror vertex | Y = +14.3 (Edmund 43-464, 25 dia, 20 radius) |
| Photodiode sensitive surface | X = 0, Y = -17, Z = 0, facing +Y |
| Laser module | 12 dia x 40 (guess, generic holder), on the X axis, X = -101 to -61 |
| Cylindrical lens, flat face | X = -47.4 (50 focal length) |
| Laser polarisation | along Z, so the diode's slow axis is along Z |

The photodiode is at 17 rather than 15. Ray tracing gives the same signal, but at 17 it loses much less
light when the mirror is a few tenths of a millimetre off.

## Detector board

| Item | Value |
| --- | --- |
| Outline | 32 x 32 x 1.6, corners rounded 2 |
| Plane | vertical, seen from the front it is an X-Z square centred on X = 0, Z = 0 |
| Inner face (photodiode side) | Y = -19.5, assuming the sensitive surface is 2.5 above the board |
| Mounting holes | 4 holes, 4.0 dia, at X, Z = +/-12, for M2.5 screws with washers |
| Why the holes are oversize | the board slides about 0.75 each way to centre the light on the diode |
| Seal | O-ring 14 x 1.5 on the inner face. Keep an 11 to 20 dia ring flat: solder mask only, no silkscreen, pads or open vias |
| Vias inside the ring | plugged or tented. The board closes the air chamber, and a leak makes the flow reading wrong |
| Inside the ring | only the photodiode and its pads. The opening in the housing is 12 dia |
| Outer face parts | up to 8 tall, so to Y = -29.1 |
| Washer area | keep parts 4 clear of each hole centre on the outer face |
| Cable | 5-wire JST PH, surface mount, side exit from the middle of the +X edge |

## Main board

| Item | Value |
| --- | --- |
| Outline | 82 x 48 x 1.6 (not routed yet) |
| Plane | vertical, beside the laser, parts facing +Y (inward) |
| Parts face | Y = -25.4. Centre X = -70, Z = -5. So X = -111 to -29, Z = -29 to 19 |
| Mounting holes | 4 x M3 (3.2 dia) on 74 x 40, at X = -107 and -33, Z = -25 and 15 |
| Part height | 9 at most. Within 10 of the X = -111 edge 6 at most above Z = -8, because the laser's cooling strip is near |
| Back side | 4 clear in a 62 wide window centred on X = -70, from Z = -25 up. Only 1.8 clear outside it, where the frame runs |
| USB-C | on the X = -111 short edge, centred at Z = -5, mouth level with the board edge or up to 1 past it |
| Other cables | from the top long edge (Z = 19, 23 clear to the cover) or upright on the parts face. The bottom edge has only 9 clear |

Seen from the parts side (looking toward -Y), +X is on the left. So the USB edge is the right short edge when Z is up.

## Off-board parts

| Item | Where | Cable |
| --- | --- | --- |
| Flow sensor SDP810-125Pa | lying on the flow tube spool, X = 22 to 50, Y = 20 to 49, Z = 14 to 32, pins toward +X | 4-wire JST PH |
| Pump, Thomas G 6/01-K-LCL | rear right, X = 9 to 54, Y = 25 to 46, Z = -37 to -16, terminals at the X = 54 end. Runs in reverse | 3-pin JST PH, pin 1 +, pin 2 unused, pin 3 ground |
| Sample tube (inlet) | steel, 3.18 dia, on the Z axis, Z = 24 to 64 | one wire to circuit ground on J3 pins 11 and 12, so it cannot hold a charge. 2-pin 2.54 mm housing across the pair, about 130 long |
| Cover switch 1 | rear wall under the lid, about X = -15, Y = 48, Z = 27 to 35. D2F size with a hinge lever, pressed when the cover is fully down | 2-wire JST PH, plugs into J10 |
| Cover switch 2 | front post under the lid, about X = 43, Y = -19, Z = 27 to 35, above the trap switch. Same type, turned round to face the rear | 2-wire JST PH, plugs into J5 |
| Laser diode | rear end of the laser module, X = -101 | shared 6-wire JST PH, about 150 long |
| Laser temperature sensor | on the laser module, X = -95 | in the same 6-wire cable |

The laser module sits in a printed plastic sleeve, so it is electrically insulated from everything else.
The diode's case is its cathode and the driver keeps it at ground, so a metal sleeve would also be allowed.
Both cover switches must turn the laser off in hardware, not only in firmware. They are in series in the laser enable line, not in
the 5 V line. Opening either one turns off the transistor that feeds the laser and also forces the current setting to zero. Do not
break the 5 V line instead: in simulation the laser current jumped to 197 mA when the contact closed again. Switch 2 is easy to leave out: its post, cover tab and
board connector are separate from switch 1, and the board has a 0 ohm position to bridge its connector if it is not fitted.

## Enclosure

The cover and every part near the light path must be black, opaque plastic. Orange or pale plastic lets red light out.

Inside: X = -112 to 58.5, Y = -32 to 56, Z = -38 to 42. Walls 3. Outside 176.5 x 94 x 86, plus feet and the inlet on top.

## Main board connectors, as routed on r4

These are for the old 90 x 60 board and its old place. The list for the new board comes when it is routed.

| Connector | X | Z | Cable leaves |
| --- | --- | --- | --- |
| J8 flow sensor | 41.6 | 24.8 | over the top edge |
| J4 detector | 27.0 | 24.8 | over the top edge |
| J5 cover switch 1 | 14.4 | 24.8 | over the top edge |
| J7 pump | 3.8 | 24.8 | over the top edge |
| J6 laser | -10.7 | 24.8 | over the top edge |
| J10 cover switch 2 | -27.6 | 17.5 | toward +Y |
| J11 trap switch | 37.2 | 13.0 | toward +Y |
| J12 laser monitor (optional) | 37.2 | -3.0 | toward +Y. BPW34 cathode to pin 1 |
| J3 pins 11, 12 inlet ground | 16.8 | -19.5, -17.0 | toward +Y. Never fit the plug onto pin 10, which goes to the microcontroller |
| J1 USB-C | 53.3 | 0 | X = 57 edge |
| J9 Qwiic | -10.5 | -21.5 | toward +Y |

The lid is at Z = 42, so cables over the top edge have about 12 to bend. The BME280 at X = -21, Z = -22 is uncovered.
