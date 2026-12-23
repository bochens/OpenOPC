# Building, aiming and focusing OpenOPC Trio

> **Do not build or power it yet.** These steps were tried on the 3D model only. The housing passed our laser safety check on paper, but
> the board, the firmware and the aiming steps have not been checked, and no independent specialist has looked at any of it.
> The camera holder that step 5 needs is not drawn yet.

- `openopc_trio.step`: the whole assembly
- `source/`: the editable source, in Partdown, the text format of Claude's 3D Builds page. `main.asm.txt` holds the assembly

The origin is where the air crosses the red laser. The lasers sit at -X, the wide violet sensor at +Y, and air flows down.

## Rules for the lasers

- Never switch a laser on with the cover off. All aiming is done unplugged: turn, close, power, look, unplug, open, turn again.
- Unplug **both** the 12 V plug and the USB cable before you lift the cover.
- Never switch a laser on with the beam trap, the ring sensor or one of the two M6 side plugs missing, and never without the black tape over
  the focus slots, except while focusing with the cover closed.
- Wear eyewear whenever the 12 V plug or the USB cable is in, until the search for leaks in step 6 is done. It must have OD 4 or more for all three colours:
  400 to 410, 515 to 525 and 650 to 665 nm. The eyewear for OpenOPC Light covers neither violet nor green light.
- Put nothing in the inlet, and don't look into it.

## Making the parts

| Part | How |
| --- | --- |
| Core block, laser arm, base, cover, rear plate, monitor frame, violet lens tube and cap | milled from 6061 aluminium, black anodised |
| Pump clamp | cut by water jet from 10 mm aluminium plate |
| Air nozzle, needle holder | turned from stainless steel. The nozzle's 0.20 mm hole needs a shop that does small holes |
| Top tray, rain hat, inlet collar | printed in black PETG. The tray needs support under one ledge |
| Three focus rings | printed in black resin |

The cover has to be metal. It carries the heat of the lasers out, and a printed one bends too far.

## 1. Laser arm

1. Glue the four mirrors into their slots. Glue in the two lenses with the spacer ring between them, and seal the edge of the sheet lens all round.
2. Close the two drilled side holes with the black M6 screws.
3. Glue a focus ring on each lens cell and turn the cell into its holder.
4. Put a 12 x 1 mm O-ring on each holder and heat putty around it. The holders must **not** touch the arm, because the metal cans of the
   diodes are connected to different poles.
5. Slide in the three holders. From below, add a nylon ball, a spring and a 3 mm set screw behind each. From above, add two set
   screws with nylon tips. The spring pushes the holder against those two tips.
6. Check with a meter that no holder is connected to the arm.

## 2. Optics block

1. Lower the trap tube with its silicon chip in from above. Fit the brightness monitor and the outlet from below, and close both with black silicone.
2. For each of the five plain sensors: UV glue on the seat, front lens, spacer, rear lens, tube, silicone washer, sensor board, two screws.
3. For the violet sensor: wide lens glued into its tube, then rings, filter and second lens. Glue the tube into the block, then add the O-ring, cap and board.
4. Nozzle with its O-ring, then the needle holder. The needle must sit within 0.05 mm of the middle.
5. Join the arm to the block, with the 15 x 1.5 mm O-ring between them. The top tray goes on the arm.

## 3. Base and housing

1. Pump between its two soft pads, clamp and first filter on the base. The pump must lie flat.
2. Optical core down onto its three posts, three screws from below, then the hoses.
3. Main board on the rear plate, with the heat pad behind the laser drivers. Plug in the cables while the plate is still 40 mm out, then slide it in.
   Five screws from below hold it.
4. Each cover switch cable goes in its own sleeve, with its own cable ties, so that one crushed spot can't bridge both.
5. **Leak check.** Close the inlet with a finger cot and run the pump with the lasers off. The flow sensor must read under 0.02 cm³ a second. Do this before every calibration.
   Never put your finger on the needle itself.

## 4. Before any laser is plugged in

1. Set both cover switches with a gauge, so that they open as soon as the cover lifts. The gauge is not drawn yet.
2. Put a 10 ohm, 1 W resistor in place of each laser. Open each switch **alone**. The current through every resistor must stop each time.
3. Only then plug in the lasers.

## 5. Aiming and focusing

A small camera takes the place of the optics block. Its holder bolts to the arm and the base like the block does, so the
cover closes over it and both cover switches work. The holder must stop all three beams with metal behind the camera, and the camera needs a
filter that is strong enough at 405, 520 and 658 nm. The camera cable leaves through the inlet hole, which is closed around it with black putty.
**This holder is not drawn yet.**

| To change | Turn | Effect of one full turn |
| --- | --- | --- |
| Where a sheet crosses, sideways and in height | the two set screws above that laser | about 1 mm at the crossing, at 45 degrees. 5 degrees of the key move it 14 µm |
| How thin a sheet is | the focus ring, with a 1.5 mm key through its slot | moves the focus by about 77 mm. One degree of the key moves it 0.2 mm |

1. Unplugged: take the power jumper out, so that the lasers run at low power. Start with every focus ring in the middle of its travel.
2. Close the cover, plug in, and take a picture of **one** laser. Unplug, open, turn, repeat.
3. Focus first, until the sheet is as thin as it gets. The goal is 31 µm for green, 39 µm for red and 24 µm for violet.
4. Then aim: red at the middle, green 0.2 mm above it, violet 0.2 mm below, all three centred on the needle within 0.02 mm. Expect to tilt the
   green and violet holders by about 0.6 degrees sideways. The screws allow 1.4 degrees.

## 6. Closing up

1. Unplugged: put the optics block back and close the focus slots with the black foil tape.
2. Search for leaks in the dark, still at low power, with a bare BPW34B photodiode along every joint. Violet has its own limit: 0.15 µA. If you read more, stop.
3. Only after that search, run test particles of known size. They show whether the aim is still right, and give the exact
   distances between the sheets, which the flight time needs to 0.2 µm.
