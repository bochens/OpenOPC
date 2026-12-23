# OpenOPC Light housing and optics

Full 3D model of the instrument: laser, lens, mirror, photodiode, air jet, filters,
pump, flow meter, circuit boards and housing. **It has not been built or tested.**

- `openopc_light.step`: the whole assembly, for FreeCAD or any other CAD program
- `source/`: the editable source, in Partdown, the text format of Claude's 3D Builds page.
  `main.asm.txt` holds the assembly and its adjustable distances
- `interface.md`: dimensions shared with the circuit boards

The origin is where the air jet crosses the laser light. Light travels along +X, the
mirror is at +Y, and air flows down.

## Adjustable distances

| Parameter | Value (mm) |
| --- | --- |
| Mirror to jet | 14.3 |
| Photodiode to jet | 17 |
| Lens to jet | 49.2 |
| Laser front to jet | 61 |
| Nozzle tips to beam | 2.5 |

The photodiode sits at 17 mm rather than the 15 mm first planned. The signal is the same, but the
light is less easily lost if the mirror is slightly off. See `light/analysis/nozzle_shadow.py`.
The nozzle tips are part of the printed nozzle and outlet, so changing that gap means printing them again.

## Sizes that are still guesses

The circuit boards are the real, routed ones. Their JST PH sockets, their USB-C socket and the flow sensor are drawn from the makers'
drawings, which had no 3D shape we could include. The pump, filters, laser holder, lens, trap glass and cover switches are drawn from sizes in the sellers' listings or datasheets, not from
parts in hand. These sizes were not listed anywhere we could read, so measure them before printing the parts that hold them:

- Pump: where its terminals sit, and the outline of its foot
- Laser holder: how far its lens stands out of the front

## Printing

Print the cover and every part that touches the light path in black. Orange or pale
plastic lets red laser light through.

| Part | Process | Side on the bed | Supports |
| --- | --- | --- | --- |
| Optics block | FDM, PETG | beam trap end, standing up, with a brim | about 1 cm2, inside the mirror opening |
| Base, with filter stand, flow tube spool, switch posts and board frame | FDM, PETG | floor | none |
| Cover | FDM, PETG | top | none |
| Mirror cell | FDM, PETG | back, with the lettering | none |
| Lens tube, with light baffles | FDM, PETG | exit end | none |
| Laser sleeve | FDM, PETG | either end | none |
| Beam trap | FDM, PETG | cap | none |
| Inlet collar | FDM, TPU | top | none |
| Focus wheel | SLA, black resin | flat | none |
| Inlet nozzle | SLA, black resin | tilted, supports off the tip and O-ring groove | from the slicer |
| Outlet elbow | SLA, black resin | same | from the slicer |
| Air manifold | SLA, black resin | same | from the slicer |

The nozzle, outlet and manifold carry air. Resin is airtight and smooth, and it can make the 0.5 mm wall of the tips. Flush their
bores with clean alcohol before curing, or the eight 1 mm holes in the nozzle may block. Tap the holes on top of and
under the manifold M3.

## Assembly

There are 12 printed parts, plus printed tools. Hardware:

| Item | Count | Where |
| --- | --- | --- |
| M3 x 8 screw | 17 | nozzle 2, outlet 2, block to base 4, cover 4, manifold 1, manifold valve 1, and 3 for the camera cap while focusing |
| M3 x 16 screw | 3 | mirror cell, to adjust it |
| Spring, 4.6 to 5 mm outside, about 10 mm long, 2 to 3 N/mm (such as Lee Spring LC 022B 03 S) | 3 | round those screws, between the cell and the block |
| M3 x 5 screw | 4 | main board |
| M2.5 x 6 screw and washer | 4 | detector board |
| M2 x 10 screw and nut | 6 | cover switches 4, trap switch 2 |
| M3 x 5 set screw | 3 | laser sleeve, lens tube, beam trap |
| M3 x 10 set screw | 2 | the slanted steering screws at the back of the laser sleeve |
| M3 x 3 set screw | 2 | in the sides of the laser sleeve, to grip the laser |
| O-ring | 4 | 15 x 1.5 detector board and lens tube, two 7 x 1.5 nozzle and outlet |
| Heat-set insert | 19 | block 11 M3 and 4 M2.5, base 4 M3 |
| Black glass, 12.5 mm round x 2.85 mm (Edmund 36-272) | 1 | beam trap, in a slot 3.5 mm wide |
| Aluminium strip, 13 x 6.8 x 1 mm | 1 | beam trap, behind the glass |
| Aluminium plate, 30 x 30 x 1 mm | 1 | inside the cover's right wall |
| Aluminium sheet, 80 x 58 x 2 mm | 1 | cooling strip for the laser, cut and bent once |
| Black closed-cell sponge sheet, 3.2 mm thick | 1 | a ring 37 mm outside and 29 mm inside for the mirror cell, and a 10 x 20 mm pad for the post inside the cover |
| BPW34 photodiode | 1 | laser monitor, on top of the block |

Do steps 1 to 6 with no laser connected.

1. Press in the inserts. Tap the five set screw holes on top of the block, and the two in the sides of the laser sleeve, M3.
   Smooth their inner edges, so they don't cut the lens tube's O-ring.
2. Beam trap: paint the metal strip and the cover plate matt black with heat-proof paint. Glue the strip to the back of the trap, then
   slide the glass into its 45 degree slot until it stops, and glue it at both sides. When the glue is hard, glue the trap
   into the block for good and tighten its set screw. Glue the plate into its seat in the cover, and glue the black sponge
   pad to the foot of the post inside the cover. Glue in the monitor photodiode now too (see Laser monitor).
3. Lens: glue it into the lens tube, flat face against the shoulder. The seat leans 1.5 degrees, so the lens sits slightly turned, which is right. Fix it with three small dots of epoxy at its edge. Then run a thin ring of
   black silicone all the way round the lens edge, because a gap there leaks. Grease a 15 x 1.5 O-ring and put it in the tube's groove. Push the tube into the block
   with the depth gauge, tongue in the notch, until the gauge's bar touches the block. Keep the bar level with the top of the
   block and tighten the set screw. The tube's back face is then 41.0 mm inside the block.
4. Laser: turn it in the sleeve so that the wide direction of its beam runs side to side, level with the table. Don't glue the cooling strip yet, because it
   would fix that angle for good (see Cooling strip). Put the front of the sleeve into the recess in the back of the gauge and push the laser forward until it stops. Its front then stands
   2.0 mm out of the sleeve. Tighten the two small screws in the sides of the sleeve until they are flush. They hold the laser even when the
   sleeve is out of the block. Then glue the focus wheel onto the laser's lens with a little epoxy, square, with its lower face 0.8 mm off the laser's front (use a feeler gauge). Keep glue off the thread and the glass.
   Push the sleeve into the block until its knob touches, line up the notch with the line on the block,
   and tighten the top screw, then both slanted screws equally.
5. Mirror: glue it into its cell with three dots of silicone at its edge. Lay the sponge ring in the block's groove. Drop a spring into each of the three small pockets in the front of the cell,
   set the cell on the block, and fit the three 16 mm screws. The fourth hole in the block, behind the blank corner, stays empty. Turn the screws until the gap to the block is 0.8 mm at each of them (use a feeler gauge). Fit the detector board, nozzle and outlet with
   their O-rings. Slide the 40 mm steel tube into the nozzle until 27.5 mm shows above it, and seal it with a drop of epoxy.
   Clamp the ground wire to the bare steel just above the nozzle.
6. Base: fit the trap switch and the front cover switch to the front post, and the other cover switch to the rear post. Screw on the block from below, then
   the main board. Clamp the ring of the inlet's ground wire under the board screw nearest the detector. The front cover switch plugs into COVER FRONT (J5) and the rear one into COVER REAR (J10), never the other
   way round. The cables of the trap switch and the front cover switch share a post, so put each in its own sleeve and run them down opposite sides. With the plugs
   swapped, one crushed spot in both cables could bypass all three switches.
7. Set all three switches now, before any laser runs. Put a 0.5 mm feeler gauge under the cover. With a meter on each cover switch, slide it up until it
   just clicks, then tighten it. It should open again before the cover has lifted 1 mm. The trap is already glued in, so set its switch by sliding it toward the trap's
   ear until it just clicks, then 0.5 mm further.
8. Do all the light work now: focusing, centring and setting the mirror (see Focusing the laser and Setting the mirror). The
   manifold and pump cover the cell's U - D screw later. After that, the L - R screw, the detector board, the slanted screws and the focus wheel can still be reached.
9. Pump: solder its wires and the 100 nF capacitor on first, and line its seat with 0.5 mm foam. Feed the wires through the tunnel under the flow tube's spool, then slide the pump in from the left,
   motor first and foot down. Lift it 3 mm to pass over the manifold's seat, then set it down and tie it.
10. Manifold: push 12 mm pieces of soft tube onto the pump's two ports, press the manifold's side barbs into them, and fix the manifold with one screw from below.
11. Filters: push their tubes on, press both into the stand from the back, one above the other, and hold each with a cable tie through its two small holes.
12. Drop the coiled flow tube over its spool and tie the flow sensor on top, lying on its side with its ports to the left. Join the tubes as listed under Air path,
    then do the leak test again.
13. Check all three switches once more, as in step 7, because work on the pump and tubes can knock a switch or trap a cable.
14. Lower the cover over the steel tube and push the collar on.
15. Fit jumper JP1 for full laser power only after section 6 of the [safety checklist](../../SAFETY.md) has passed with every part in place, and
    the cooling strip is glued in. Unplug USB first, lift the cover, and use long tweezers from above. Then close the cover and go on with section 7.

### Cooling strip

Cut the strip from `source/heat_strip.part.txt`: a 58 x 66 mm plate of 2 mm aluminium with its lower front corner cut away, a 7 mm wide tongue bent at 90 degrees out of that corner, and a
9 mm hole for the wires. Bend it with an inside radius of 3 mm. 5052-H32 or softer sheet should take that, but 6061-T6 may crack. Round off its edges and cover them, and the edge of the wire hole, with tape or heat-shrink. Leave the top
face of the tongue bare.

Glue it only after a camera picture shows the light sheet about 2.1 mm wide, because it fixes how the laser is turned. Short runs at 71 mA (jumper JP1 off)
don't need the cooling. Unplug the instrument, open the cover and leave the laser gripped in its sleeve. Put heat-conducting epoxy on the tongue's top face
and slide it in from the back, under the laser. Support the plate until the epoxy is hard, so its 20 g don't tip the sleeve.

The strip touches the laser diode's case, which is circuit ground, so it must touch no other metal. Route the cables of the cover and trap switches well away from it. If an
edge cut into one of them, it could join the two wires and act like a closed switch, so the laser would no longer turn off.

### Air path

The filters are United Filtration DIF-MN50, with straight 1/4 inch (6.35 mm) stubs. The longer DIF-BN50 fits the same stand, but its tubes get tight. The three wide barbs on
the manifold and the one on the outlet elbow are for the same soft tube as the stubs, 3/16 inch bore, stretched over. The other barbs take 1/8 inch bore tube.

1. The outlet elbow's barb, under the laser, to the lower filter.
2. Lower filter to the manifold's rear right barb (suction).
3. Manifold's front right barb (pressure) to the upper filter.
4. Upper filter to the wide barb on the left (clean air).
5. Narrow barb in the middle of the right column to the flow tube.
6. Narrow barb at the rear left to the pressure sensor. This barb has the smaller hole.
7. The barb that points left to the nozzle's side barb.

The pump runs in reverse: suction is its rear port as fitted, which is the port the maker marks as pressure. Swap its two wires, and check the direction with a wet finger or a thread
before joining the filters. The M3 screw on top of the manifold sets the clean air around the sample. Wrap it in PTFE tape so it doesn't leak.

There is no outside exhaust. The far end of the flow tube is open inside the box, and the filtered air, about 1 cm3/s, leaves through the slots in the floor.
The tubes are not in the 3D model, so check that none of them folds where it bends. The free space under and beside the lower filter can hold two bottles of about 10 to 15 cm3 if the pump's pulses need some smoothing.

### Laser monitor

A BPW34 on top of the block watches the laser's brightness, so the readings can be corrected when it drifts. It looks through a 3 mm hole at the weak reflection
from the trap glass. That is still a real beam, so **never run the laser with this hole open or closed by putty**.

Glue the diode into its seat, face down, before the laser is ever connected. When the glue is hard, cover its back and the channel for its leads with at least 1 mm of black silicone, reaching 3 mm
past every edge. Its body is clear, so red light passes round the chip. Wire its cathode to pin 1 of the MONITOR connector (J12, a 3-pin JST GH) and its anode to pin 3.

To build without it, print `source/no_monitor/block.part.txt` and `source/no_monitor/beam_trap.part.txt` in place of the normal ones. They have no hole.

### Leak test

The flow meter also counts any air that leaks in, so test it before trusting a count. Plug the steel inlet tube and run the pump. The flow
should read close to zero. Below 0.02 cm3/s is good. If not, wipe soapy water round the seals one at a time and watch the reading.

### Focusing the laser

The lens is turned through a slot in the top of the block, with the laser left in place. **Only ever turn it with USB unplugged.**

1. Take the mirror cell off and take out its sponge ring. Fit the camera cap with three M3 x 8 screws, because the cell's 16 mm screws are too long for it, and fit the two blank plugs. Close the cover, plug in and take a picture with the laser at 71 mA or less.
2. Unplug, then lift the cover. Put a 1.5 mm hex key straight down through the slot into a hole in the focus wheel, and swing it. The marks beside the slot are 8 degrees apart. If the key reaches the end of
   the slot, lift it out and use the next hole.
3. Take the key out. Check that nothing has fallen in and that the black pad is still on its post. Close the cover, plug in, and take the next picture.
   `light/analysis/laser_focus.py` works out how far to turn from two pictures. The sheet stays sharp enough over about 14 degrees of turn.
   Never turn the wheel more than one full turn either way from where it started, because it has only about 1.2 mm of room before the lens tube.
4. When it is sharp, unplug and let a small drop of black silicone down through the slot onto the edge of the wheel. That holds it and can be cut later.

The post inside the cover presses the pad over the slot, so closing the cover always closes the slot. If the pad is missing, stop.

### Setting the mirror

The mirror is part of a ball, so tilting it does the same as sliding it. The light has to be steered to within about 0.15 mm.

| Screw | What it does |
| --- | --- |
| FIXED | Leave it alone. The cell tilts about this corner |
| L - R | Moves the light left and right, 0.23 mm for each turn |
| U - D | Moves the light up and down, 0.23 mm for each turn |

1. Put the class 2 practice laser in, fit the alignment plug in place of the nozzle, with 0.8 mm nylon fishing line through it. The line stands in for the jet.
2. Turn the slanted screws, one out and one in, until the line glows brightest and evenly. A sixteenth of a turn moves the light about 0.1 mm.
3. Turn L - R until the photodiode signal is highest, then U - D, then L - R once more. Use steps of a quarter turn.
4. Turn all three screws a quarter turn the same way. If the signal rises, go on, and repeat step 3. If not, go back.
5. The gap to the block must stay between 0.3 and 1.3 mm at every corner. If a screw gets there first, loosen all three, slide the cell about 0.1 to 0.2 mm the way the light has to go, and start again.
6. Put a drop of nail varnish on the screw heads.
7. Note the number of turns to take the cell off and put it back, or measure the three gaps. Swap in the camera cap and note where the light falls in the picture. That is the jet's position.
8. Put in the real laser and focus it as above. Then close the cover, and use the camera to bring its light to the same place with the slanted screws. Always unplug before opening the cover. Glue the cooling strip, and
   put the mirror cell back with the same three gaps.

### Tools

`tools/` has the depth gauge, a camera cap, a blank plug (print two), an alignment plug and an adapter for a stand-in laser, as STL, STEP and source.
The adapter holds a 7 x 21 mm class 2 laser in the 12 mm sleeve. Print it in black PETG, front down, 0.2 mm layers, 5 walls, no supports. The camera cap replaces the mirror cell, and
the blank plugs replace the nozzle and outlet, so a small camera can look at the light sheet with the light path closed.
Its pocket is a guess for the Arducam B0066-02, so measure the camera's width and the depth of its chip, and change `head_size` and `chip_depth` before printing. Close the cable slot with black putty.
The cap fits with the instrument's cover closed, and the cable can leave through the inlet opening. Never hold the cover switches down to use it. The
direct beam can destroy a camera, so a second 12.5 mm trap glass (Edmund 36-272) is glued in the round seat in front of it.

Before any step with the laser on, work through the [laser safety checklist](../../SAFETY.md).

## Keeping particles

The sample comes down a straight steel tube with a 2.16 mm bore. Clean air then squeezes it to about 0.8 mm inside a
smooth cone, so particles should never reach a narrow wall. `light/analysis/particle_loss.py` has the estimate.

| Size (um) | Lost with the earlier 0.84 mm needle | Lost now |
| --- | --- | --- |
| 0.3 | 0.2% | 0.2% |
| 1 | 0.3% | 0.1% |
| 3 | 1 to 3% | under 0.5% |
| 5 | 5 to 10% | under 1% |
| 10 | 21 to 38% | 2 to 4% |

"Lost now" includes a soft tube of 3.2 mm bore pushed over the inlet. It assumes still air and a centred tube.

- Set the clean air to 1.5 to 2 cm3/s with the manifold screw.
- Use 1/8 inch stainless tube with a 0.085 inch bore, cut square and deburred, wired to circuit ground.
- For a longer inlet use the same steel tube, or carbon-filled conductive silicone. Avoid PTFE and PVC, which hold charge.
  Conductive silicone gives off siloxane vapour that can coat particles, so keep it short.
- Keep the inlet vertical. In a level 3.2 mm tube, 10 cm loses about 9% at 3 um, 23% at 5 um and 74% at 10 um.

## Checked so far

Parts don't overlap at the drawn position or at the extreme adjustments tried. The optics block's
thinnest wall is 0.6 mm, and the resin tips are 0.5 mm. In a ray trace, 85% of the light from
the mirror reaches the photodiode for a 0.3 um particle and 90% for 0.5 um. The nozzles block the rest. Heat, air leaks,
pump pulses and particle loss are only calculated, not measured. Strength has not been checked.
Still guessed: the pump's terminals and foot, and how far the laser's lens stands out (there is room for about 5 mm).

## Main board

The housing is drawn for main board r6, 82 x 48 mm (r5 had the same outline but must not be built), which stands beside the laser. Older boards (90 x 60 mm) do not fit. The plugs in the model are rough
shapes. Trim the solder joints on the back of the board, because the housing's frame is only about 0.6 mm from the header pins.

## What sets the size

The box is 176.5 x 88 x 86 mm without its feet and inlet.

- Length: the light path. The 50 mm lens and the laser behind it take most of it.
- Height: the inlet nozzle above the light and the outlet below it. Shortening the nozzle would lose more particles.
- Depth: the optics block, with the main board in front of it and the pump and flow tube behind.

## Estimates behind the design

`light/analysis/housing_checks.py` has the sums. They are rough, to show which problems are large.

- **Pump:** at 3 cm3/s it works against about 5 mbar, and its limit for long running is 25. That leaves room for the filters to fill up. It should run at about a sixth of full speed,
  so check that it starts and runs evenly that slowly.
- **Pump pulses:** the maker calls the vane pump pulsation free but gives no figure. The air through the light should swing by about the same share as the air the vanes
  move, or up to 1.4 times that near 100 pulses a second. So a 10% swing in the pump gives about 10 to 14% at the light. Measure it early. If it is over 10%, a 30 cm3 bottle in the
  tubes on each side of the pump should cut a 10% swing to about 1 to 7%. Two that size don't fit in the box,
  and 15 cm3 bottles do about half as much.
- **Leaks:** a 0.1 mm gap round the lens could let in as much air as the whole sample. The silicone ring and O-ring are there to stop that.
- **Heat:** the box air should run about 7 K above the room, and the laser about 6 K above that with its cooling strip (16 K without). In the worst case, with 4 W in the
  box and a power-hungry diode, it could reach 23 K above the room. The diode's limit is 75 C, and the firmware should turn it off at 60 C. So in that worst case the laser would
  switch off in a room warmer than about 37 C. In normal use the limit is a room of about 47 C.
- **Warming:** the light moves less than 0.1 mm at the jet.
- **Stray light:** a narrow throat hides the edges of the beam holes from the photodiode, and by ray trace costs no signal. Three slits after the lens stop most of the light the
  lens scatters. The beam should pass them almost untouched. The lens leans 1.5 degrees, so its reflection should come back slightly to one side of the laser diode. Light that goes straight back into the diode can make it flicker.
- **Mirror:** 0.2 mm off to one side should cost about 4% of the light, 0.3 mm about 18% and 0.5 mm more than half.

Keep the pump wires twisted and at least 20 mm from the detector cable.

## Safety

The laser is class 3B and can injure an eye instantly. The housing and cover switch are meant to keep
the light inside, but nobody has tested them. Work through the
[laser safety checklist](../../SAFETY.md) before the laser is connected.

Two cover switches, one at the front right and one at the rear left, are meant to turn the laser off, wired in series in its enable line, so that one stuck
switch does not leave it on with the cover off. The Omron D2F-L lever can trip anywhere in a 3 mm range, so each switch must be set by hand (steps 7 and 13).
This has not been built or tested.

A third switch is meant to keep the laser off unless the beam trap is fully in. It senses the trap, not the glass inside it. The trap is meant to be glued in
for good, and a metal plate on the cover is a second stop.

To leave out the second switch, remove the lines named `second_` in `base.part.txt`, `cover.part.txt` and
`main.asm.txt`, and fit the 0 ohm bridge across its connector on the main board.
