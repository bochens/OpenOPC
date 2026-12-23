# Building, aiming and focusing OpenOPC Trio

- `openopc_trio.step`: the whole assembly
- `source/`: the editable source, in Partdown, the text format of Claude's 3D Builds page. `main.asm.txt` holds the assembly
- `tools/`: the camera holder and the switch gauge, which you print, and the scripts that test the drawing. See [Testing the drawing](#testing-the-drawing)

The origin is where the air crosses the red laser. The lasers sit at -X, the wide violet sensor at +Y, and air flows down.

## Rules for the lasers

- Never switch a laser on with the cover off. All aiming is done unplugged: turn, close, power, look, unplug, open, turn again.
- Unplug **both** the 12 V plug and the USB cable before you lift the cover.
- Never switch a laser on with the beam trap, the ring sensor or one of the two M6 side plugs missing, and never without the black tape over
  the focus slots, except while focusing with the camera holder in place and the cover closed.
- Never switch a laser on with the vent missing from the base. Its hole lets violet light out.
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
3. For the violet sensor: wide lens glued into its tube, then ring, filter, two more rings and the second lens. Saw the middle ring to 7.5 mm and the
   last one to 5.7 mm. Glue the tube into the block, then add the O-ring, the cap and the board. Put three M2 washers, 0.3 mm thick, under the board at
   each screw. They set the focus: after the first test particles, try one washer more and one less, and keep what gives the strongest violet scatter signals.
4. Nozzle with its O-ring, then the needle holder. The needle must sit within 0.05 mm of the middle.
5. Join the arm to the block, with the 15 x 1.5 mm O-ring between them. Its four screws need a **ball-end** key, which leans by 10 degrees.
   The top tray goes on the arm.

## 3. Base and housing

1. Pump between its two soft pads, clamp and first filter on the base. The pump must lie flat.
2. Optical core down onto its three posts, three screws from below, then the hoses.
3. Trim the pins on the back of the main board to under 1.5 mm. Stick the 2.5 mm heat pad on the rear plate in its two pieces, wipe a thin layer of
   the non-conducting heat putty on it, and screw on the board. A thicker pad would bend the board. Plug in the cables while the plate is still 40 mm out, then slide it in.
   Five screws from below hold it.
4. Each cover switch cable goes in its own sleeve, with its own cable ties, so that one crushed spot can't bridge both.
5. **Leak check.** Close the inlet with a finger cot and run the pump with the lasers off. The flow sensor must read under 0.02 cm³ a second. Do this before every calibration.
   Never put your finger on the needle itself.

## 4. Before any laser is plugged in

1. Set both cover switches with the printed gauge (`tools/switch_gauge.stl`, printed lying on its side), before the clean-air filter goes into its clips. Stand it on the
   top tray beside the switch, with its arm over the lever. With **SHUT** at the bottom, a meter on the switch must beep. Press the lever down, turn the gauge
   over so that **OPEN** is at the bottom, and let the lever rise against it: the meter must go silent. Slide the switch until both are true, then tighten it.
2. Plug switch A into J3 and switch B into J6. J4 and J5 each get a plug with its two wires joined.
3. Put a 10 ohm, 1 W resistor in place of each laser. Hold both levers down, then let go of one at a time. The current through every resistor must stop each time.
4. Lay the cover on two strips, 1 mm thick. All three currents must be zero. Take the strips out: they must come back.
5. Screw the vent into the base. Only then plug in the lasers.

## 5. Aiming and focusing

A small camera takes the place of the optics block. Its holder bolts to the arm and the base like the block does, so the cover closes over it
and both cover switches work.

![The camera holder in place of the optics block, with the cover left out](../images/camera-holder.png)

**Make the holder.** Print `tools/camera_holder/camera_holder.stl` in black, front face down, and `press_frame.stl`. Saw the back plate, 40 x 40 mm, from 2 mm
aluminium. Melt in eight M3 and two M4 brass inserts.

1. Unscrew the lens of the camera (Waveshare OV9281 USB camera, type A, 25 x 25 mm, black and white). The bare chip looks at the beams.
2. Glue two dark glass filters (Edmund 36-272, OD 4, 12.5 mm) into the front bore, one behind the other, with black silicone all round. They stop
   nearly all the light, so the camera is not blinded.
3. Measure from the front face of the holder to the chip. It should be 31.5 mm plus 0.35 times the thickness of both filters together, about 33.5 mm.
   Up to 0.5 mm off does no harm. If it is
   short, put a thin frame of card between the seat and the camera board. If it is long, file the seat down.
4. Camera, press frame with a dot of soft foam on each leg, back plate, four screws. **Never use the holder without both filters and the back plate.** The plate is what stops
   a beam if a filter breaks.
5. The holder has its own plug: two joined wires, tied to the rib on its side with 60 mm free. With 12 V **and** USB unplugged, it replaces the
   joined plug in J4. It is too short to reach J4 unless the holder is screwed in. Without it, no laser can start. Put the old plug back only
   when the optics block is screwed in again.
6. The camera's four thin wires leave through the inlet hole. Close the hole around them with black putty, and join the USB plug on outside.

| To change | Turn | Effect of one full turn |
| --- | --- | --- |
| Where a sheet crosses, sideways and in height | the two set screws above that laser | about 1 mm at the crossing, at 45 degrees. 5 degrees of the key move it 14 µm |
| How thin a sheet is | the focus ring, with a 1.5 mm key through its slot | moves the focus by about 77 mm. One degree of the key moves it 0.2 mm |

1. Unplugged: take out all three jumpers marked FULL, so that the lasers run at low power (at most 67, 71 and 92 mA for green, red and violet).
   Look at the three jumpers again every time before you close the cover. At full power the violet laser could crack a filter.
2. Before the first picture, search for leaks with the holder in place: cover closed, eyewear on, one laser at a time. Go along every joint, the putty round the
   wires and the vent with a bare BPW34B photodiode, as in step 6. Violet: stop above 0.15 µA.
3. Start with every focus ring in the middle of its travel. Close the cover, plug in, and take a picture of **one** laser, starting at its lowest
   current. The filters let a different share of each colour through, so set the camera's exposure again for each. Unplug, open, turn, repeat.
4. Focus first, until the sheet is as thin as it gets. The goal is 31 µm for green, 39 µm for red and 24 µm for violet. One pixel is 3 µm.
5. Then aim, with red as the reference: green 0.2 mm above it, violet 0.2 mm below, all three on one upright line within 0.02 mm. Expect to tilt the
   green and violet holders by about 0.6 degrees sideways. The screws allow 1.4 degrees.
6. If the picture suddenly gets brighter or shows a crack, unplug and replace both filters.

The camera shows how the three sheets lie to each other. It can't show where the needle is. The tilted sensor and test particles do that in step 6.

## 6. Closing up

1. Unplugged: put the optics block back, put the joined plug back into J4 and close the focus slots with the black foil tape.
2. Search for leaks in the dark, still at low power, with a bare BPW34B photodiode along every joint. Violet has its own limit: 0.15 µA. If you read more, stop.
3. Set the height of the beams, still at low power and with clean air. Read the tilted sensor with the cover closed. Unplug, open, and lower all three
   beams by the same small amount: 5 degrees of the key on both set screws of each laser. Close, plug in and read again. Go on until the reading
   stops falling. If the first step changes nothing, raise the beams until the reading climbs, then lower them until it stops falling. The beams are
   then within 0.05 mm of the right height. Higher up, the green beam touches the nozzle and lights up the sensors.
4. Only then run test particles of known size. If all three scatter signals are weaker than calculated, the needle and the sheets don't
   meet: move all three lasers sideways together, unplugged and with the block in place. The particles also give the exact
   distances between the sheets, which the flight time needs to 0.2 µm.

## Testing the drawing

These scripts read `openopc_trio.step` and repeat what was tested on it. Their results are in `tools/results/`. Set up Python as in [checks/README.md](../../checks/README.md).

| Script in `tools/` | What it does |
| --- | --- |
| `assembly_steps.py` | builds the instrument in 104 steps, and tries a straight driver, a ball-end key and an L key on all 63 screws |
| `moving_parts.py` | tilts, focuses and lifts everything that moves, through its full travel, and measures the smallest gap |
| `seals.py` | squeeze, stretch and room for every O-ring, at the worst sizes |
| `loads.py` | bending and stress when pressed by hand or dropped |
| `check_camera_holder.py` | fit of the camera holder and the gauge, and 20,000 rays that must all end in the holder |
| `export_stl.py` | writes one STL file per part, which `../analysis/ray_trace.py` and `stray_light.py` need |

A second set of tests, written separately, is in `checks/`: `python checks/mechanical.py trio`.
