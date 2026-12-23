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
| Mirror cell | four M3 screws on a 31 x 31 square, on O-ring stacks. X, Z = +/-20.2, Y = 6 to 21.8 |
| Photodiode sensitive surface | X = 0, Y = -17, Z = 0, facing +Y |
| Laser module | 12 dia x 30, on the X axis, X = -96 to -61 with its pins |
| Cylindrical lens, flat face | X = -49.2 (50 focal length), leaning 1.5 degrees about Z |
| Focus slot, over the laser's lens | X = -59.4 to -57, Y = -6 to 6, in the top of the optics block. A post in the cover closes it |
| Laser monitor photodiode | X = 32, Y = 0, Z = 10 to 14.2, on top of the optics block, under a printed cap |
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
| Outline | 82 x 48 x 1.6, corners rounded 2. This is main board r9 (same outline and holes as r6) |
| Plane | vertical, beside the laser, parts facing +Y (inward) |
| Parts face | Y = -25.4. Centre X = -70, Z = -5. So X = -111 to -29, Z = -29 to 19 |
| Mounting holes | 4 x 3.2 dia on 74 x 40, at X = -107 and -33, Z = -25 and 15. Three take M3 x 5 screws. The one at X = -107, Z = -25 sits on a 2.9 peg |
| Part height | 9 at most. Within 10 of the X = -111 edge 6 at most above Z = -8, because the laser's cooling strip is near |
| Back side | 4 clear in a 62 wide window centred on X = -70, from Z = -25 up. Only 1.8 clear outside it, where the frame runs |
| USB-C | on the X = -111 short edge, centred at Z = -0.5, mouth level with the board edge or up to 1 past it |
| Memory card | push-push micro-SD socket (Molex 503398-1892) on the same edge, card centred at Z = -15.1, 0.1 to 1.2 above the parts face. Pushed in, the card's edge is at X = -112.3, let out it is at -115.7 |
| Status light | yellow D2 and blue D3, 0805, on the back, centred at X = -89.5, Z = 9. Seen through a 4 mm window in the front wall, filled with clear epoxy |
| Clock battery | CR1220 in a Keystone 3000 holder, centred at X = -44.5, Z = -12 |
| Other cables | from the top long edge (Z = 19, 23 clear to the cover) or upright on the parts face. The bottom edge has only 9 clear |

Seen from the parts side (looking toward -Y), +X is on the left. So the USB edge is the right short edge when Z is up.

## Off-board parts

| Item | Where | Cable |
| --- | --- | --- |
| Flow sensor SDP810-125Pa | lying on the pump deck, X = 25 to 52, Y = 18 to 48, Z = 22 to 40, pins toward +X | 4-wire JST PH |
| Two pumps, Thomas G 6/01-K-LCL, in a row | rear right, one above the other, X = 5 to 57, Y = 25 to 46, Z = -30 to 13, terminals at the X = 57 end, in soft foam. Both turn the way the maker marks | 3-pin JST PH, 250 long, in its own sleeve. Pin 1 lower pump +, pin 2 upper pump +, pin 3 both minus. 100 nF across each motor, no resistor. The board has a fuse for each pump |
| Outside probe, SHT30 | 3.5 mm four-contact socket in the left end wall, Y = -5, Z = -22, label T/RH. Cover opening 11.4 dia | 4 wires to T/RH (J9), 100 long. Tip 3.3 V, first ring SDA, second ring SCL, sleeve ground |
| Sample tube (inlet) | steel, 3.18 dia, on the Z axis, Z = 24 to 41.4, under a printed funnel whose rim is at Z = 45.8, or inside the hose fitting | one wire to circuit ground, so it cannot hold a charge. Ring terminal under the board screw at X = -33, Z = 15, about 70 long |
| Hose fitting, swaps with the funnel from outside | 1/4 inch steel tube, 6.35 dia, on the Z axis up to Z = 75.5. Two M3 x 8 screws at X = -11.8 and 11.8, Y = 0 | the tube is glued into plastic and is not grounded |
| Rear cover switch | rear wall under the lid, about X = -86, Y = 42, Z = 27 to 35. D2F size with a hinge lever, pressed when the cover is fully down | 2-wire JST GH, plugs into COVER REAR (J10) |
| Front cover switch | front post under the lid, about X = 43, Y = -19, Z = 27 to 35, above the trap switch. Same type, turned round to face the rear | 2-wire JST PH, plugs into COVER FRONT (J5) |
| Laser diode | rear end of the laser module, X = -101 | shared 6-wire JST PH, about 80 long |
| Laser temperature sensor | glued to the inside of the cooling plate, X = -106, Y = -9, Z = -4 | in the same 6-wire cable |

The laser module sits in a printed plastic sleeve, so it is electrically insulated from everything else.
The diode's case is its cathode and the driver keeps it at ground, so a metal sleeve would also be allowed.
Both cover switches must turn the laser off in hardware, not only in firmware. They are in series in the laser enable line, not in
the 5 V line. Opening either one turns off the transistor that feeds the laser and also forces the current setting to zero. Do not
break the 5 V line instead: in simulation the laser current jumped to 197 mA when the contact closed again. The front cover switch is easy to leave out: its slots, cover tab and
board connector are separate from the rear one, and the board has a 0 ohm position to bridge its connector if it is not fitted.

## Enclosure

The cover and every part near the light path must be black, opaque plastic. Orange or pale plastic lets red light out.

Inside: X = -112 to 58.5, Y = -32 to 50, Z = -38 to 42. Walls 3. Outside 176.5 x 88 x 86, plus feet and the inlet on top.

## Main board connectors, r9

Centres in instrument X, Z.

| Connector | X | Z | Type and direction |
| --- | --- | --- | --- |
| J4 detector | -44.3 | 13.8 | JST PH, over the top edge |
| J8 flow sensor | -58.6 | 13.8 | JST PH, over the top edge |
| J5 COVER FRONT | -70.0 | 13.8 | JST PH, over the top edge |
| J7 pumps | -80.4 | 13.8 | JST PH, over the top edge |
| J6 laser | -94.8 | 13.8 | JST PH, over the top edge |
| J11 TRAP | -34.0 | 3.7 | JST PH, toward +Y |
| J10 COVER REAR | -90.5 | 4.8 | JST GH, 2-pin, toward +Y |
| J12 MONITOR | -33.2 | -6.0 | JST GH, 3-pin, toward +Y. BPW34 cathode to pin 1, anode to pin 3 |
| J9 T/RH | -40.6 | -25.4 | JST SH, 4-pin, toward +Y. 1 ground, 2 supply 3.3 V, 3 SDA, 4 SCL |
| J1 USB-C | -111 edge | -0.5 | out through the left wall, opening 8.6 x 13.2 |
| J13 MEMORY CARD | -111 edge | -15.1 | out through the left wall, slot 1.8 x 11.8 |

The headers along the bottom edge are for the bench only. Leave them empty when the box is closed.
