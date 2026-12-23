# Version 1 housing and optics

Full 3D model of the instrument: laser, lens, mirror, photodiode, air jet, filters,
pump, flow meter, circuit boards and housing. **It has not been built or tested.**

- `openopc_v1.step`: the whole assembly, for FreeCAD or any other CAD program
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
light is less easily lost if the mirror is slightly off. See `analysis/nozzle_shadow.py`.
The nozzle tips are part of the printed nozzle and outlet, so changing that gap means printing them again.

## Sizes that are still guesses

The pump, filters, laser holder, lens, trap glass and cover switches are drawn from sizes in the sellers' listings or datasheets, not from
parts in hand. These sizes were not listed anywhere we could read, so measure them before printing the parts that hold them:

- SDP810 flow sensor: width and port spacing
- Pump: where its terminals sit, and the outline of its foot
- Laser holder: how far its lens stands out of the front
- Filter: length with both barbs fitted (it is drawn 52 mm long; 60 mm still fits, but the tubes at the left wall then get tight)

## Printing

Print the cover and every part that touches the light path in black. Orange or pale
plastic lets red laser light through.

| Part | Process | Side on the bed | Supports |
| --- | --- | --- | --- |
| Optics block | FDM, PETG | beam trap end, standing up, with a brim | about 1 cm2, inside the mirror opening |
| Base, with flow tube spool, switch posts and board frame | FDM, PETG | floor | none |
| Filter rack | FDM, PETG | flat side, opposite the filter seats | none |
| Cover | FDM, PETG | top | none |
| Mirror cell | FDM, PETG | mirror side | none |
| Lens tube, with light baffles | FDM, PETG | exit end | none |
| Laser sleeve | FDM, PETG | either end | none |
| Beam trap | FDM, PETG | cap | none |
| Inlet collar | FDM, TPU | top | none |
| Inlet nozzle | SLA, black resin | tilted, supports off the tip and O-ring groove | from the slicer |
| Outlet elbow | SLA, black resin | same | from the slicer |
| Air manifold | SLA, black resin | same | from the slicer |

The three resin parts carry air. Resin is airtight and smooth, and it can make the 0.5 mm wall of the tips. Flush their
bores with clean alcohol before curing, or the eight 1 mm holes in the nozzle may block. Tap the hole on top of the manifold M3.

## Assembly

There are 12 printed parts, plus printed tools. Hardware:

| Item | Count | Where |
| --- | --- | --- |
| M3 x 8 screw | 19 | mirror cell 4, nozzle 2, outlet 2, block to base 4, filter rack 2, cover 4, manifold valve 1 |
| M3 x 5 screw | 4 | main board |
| M2.5 x 6 screw and washer | 4 | detector board |
| M2 x 10 screw and nut | 6 | cover switches 4, trap switch 2 |
| M3 x 5 set screw | 3 | laser sleeve, lens tube, beam trap |
| M3 x 10 set screw | 2 | the slanted steering screws at the back of the laser sleeve |
| M3 x 3 set screw | 2 | in the sides of the laser sleeve, to grip the laser |
| O-ring | 5 | 30 x 1.5 mirror cell, 15 x 1.5 detector board and lens tube, two 7 x 1.5 nozzle and outlet |
| Heat-set insert | 22 | block 12 M3 and 4 M2.5, base 4 M3, filter rack 2 M3 |
| Black glass, 12.5 mm round x 2.85 mm (Edmund 36-272) | 1 | beam trap, in a slot 3.5 mm wide |
| Aluminium strip, 13 x 6.8 x 1 mm | 1 | beam trap, behind the glass |
| Aluminium plate, 30 x 30 x 1 mm | 1 | inside the cover's right wall |
| Aluminium sheet, 81 x 26 x 1 mm | 1 | cooling strip for the laser, cut and bent once |

Do steps 1 to 6 with no laser connected.

1. Press in the inserts. Tap the five set screw holes on top of the block, and the two in the sides of the laser sleeve, M3.
   Smooth their inner edges, so they don't cut the lens tube's O-ring.
2. Beam trap: paint the metal strip and the cover plate matt black with heat-proof paint. Glue the strip to the back of the trap, then
   slide the glass into its 45 degree slot until it stops, and glue it at both sides. When the glue is hard, glue the trap
   into the block for good and tighten its set screw. Glue the plate into its seat in the cover.
3. Lens: glue it into the lens tube, flat face against the shoulder, with three small dots of epoxy at its edge. Then run a thin ring of
   black silicone all the way round the lens edge, because a gap there leaks. Grease a 15 x 1.5 O-ring and put it in the tube's groove. Push the tube into the block
   with the depth gauge, tongue in the notch, until the gauge's bar touches the block. Keep the bar level with the top of the
   block and tighten the set screw. The tube's back face is then 41.0 mm inside the block.
4. Laser: turn it in the sleeve so that the wide direction of its beam runs side to side, level with the table. Don't glue the cooling strip yet, because it
   would fix that angle for good (see Cooling strip). Put the front of the sleeve into the recess in the back of the gauge and push the laser forward until it stops. Its front then stands
   2.0 mm out of the sleeve. Tighten the two small screws in the sides of the sleeve until they are flush. They hold the laser even when the
   sleeve is out of the block. Push the sleeve into the block until its knob touches, line up the notch with the line on the block,
   and tighten the top screw, then both slanted screws equally.
5. Mirror: glue it into its cell with three dots of silicone at its edge. Fit the cell, detector board, nozzle and outlet with
   their O-rings. Slide the 40 mm steel tube into the nozzle until 27.5 mm shows above it, and seal it with a drop of epoxy.
   Clamp the ground wire to the bare steel just above the nozzle.
6. Base: fit the trap switch and the front cover switch to the front post, and the other cover switch to the rear post. Screw on the block from below, then
   the main board. The ground wire goes to J3 pins 11 and 12. Plug the front cover switch into the COVER 1 socket (J5) and the rear one into COVER 2 (J10), never the other
   way round. The cables of the trap switch and the front cover switch share a post, so put each in its own sleeve and run them down opposite sides. With the plugs
   swapped, one crushed spot in both cables could bypass all three switches.
7. Do all the light work now: focusing, centring and the final fit of the mirror cell (see Centring the light). Both swap the mirror cell for the camera cap, and the
   manifold and pump cover the cell's lower screws later. After that, only the detector board and the slanted screws can still be adjusted.
8. Filters: press two inserts into the rack's foot and lay the rack on its flat side. Set four filters in it, from the bottom up: left plate, right plate, left, right. Hold each with a cable tie
   through its two small holes. The seats take filters 25 to 29 mm across. Fit tubes to all eight ends, then stand the rack up and screw it on from below.
9. Pump: line its seat with 0.5 mm foam. Slide the pump in from the right under the flow tube's spool, ports first, with its foot down. Put in the manifold
   and tie it down. Join the two ports to the manifold's two side barbs with 12 mm pieces of soft tube, then tie the pump down.
10. Drop the coiled flow tube over its spool and tie the flow sensor on top, lying on its side with its ports to the left. Join the soft tubes as listed under Air path,
    then do the leak test again.
11. Cover switches: put a 0.5 mm feeler gauge under the cover. With a meter on each switch, slide the switch up until it
   just clicks, then tighten it. It should then open again before the cover has lifted 1 mm. Check this for both switches.
   The trap is already glued in, so set its switch by sliding it toward the trap's ear until it just clicks, then 0.5 mm further.
12. Lower the cover over the steel tube and push the collar on.

### Cooling strip

Cut the strip from `source/heat_strip.part.txt`: a 26 x 46 mm plate with a 7 mm wide tongue, bent up at 90 degrees, and a 9 mm hole for the wires.
Round off its edges and cover them, and the edge of the wire hole, with tape or heat-shrink. Leave the top face of the tongue bare.

Glue it only after the laser's lens is focused and locked, and a camera picture shows the light sheet about 2.1 mm wide. Short runs at 71 mA (jumper JP1 off)
don't need the cooling. Unplug the instrument, open the cover and leave the laser gripped in its sleeve. Put heat-conducting epoxy on the tongue's top face
and slide it in from the back, under the laser.

The strip touches the laser diode's case, which is circuit ground, so it must touch no other metal. Route the cables of the cover and trap switches well away from it. If an
edge cut into one of them, it could join the two wires and act like a closed switch, so the laser would no longer turn off.

### Air path

The manifold has nine barbs on top and two on its right side. On top, the rear and middle rows have three each. The front row has two, with the
clean-air screw to their left, and the last barb stands alone in front of that screw.
Two filters share the air on each side of the pump, because one alone would load the pump too much.

1. The outlet elbow's two barbs, under the laser, to filters 1 and 2, the lower two in the rack.
2. Filters 1 and 2 to the rear row, middle and right barbs (suction).
3. Front row, middle and right barbs (pressure), to filters 3 and 4, the upper two.
4. Filters 3 and 4 to the middle row, left and middle barbs (clean air).
5. Middle row, right barb, to the flow tube.
6. Rear row, left barb, to the pressure sensor. This barb has the smaller hole.
7. The lone barb at the front to the nozzle's side barb.

The pump runs in reverse: suction is its rear port as fitted, which is the port the maker marks as pressure. Swap its two wires, and check the direction with a wet finger or a thread
before joining the filters. The M3 screw on top of the manifold sets the clean air around the sample. Wrap it in PTFE tape so it doesn't leak.

There is no outside exhaust. The far end of the flow tube is open inside the box, and the filtered air, about 1 cm3/s, leaves through the slots in the floor.
The tubes are not in the 3D model, and space round the filters is tight, so use soft tube that bends to an 8 mm radius without folding.

### Laser monitor, optional

A BPW34 on top of the block can watch the laser through a 3 mm hole above the trap glass. The hole is off in the files, because a real reflected beam comes up it.
Never leave it open, and never run with it closed by putty. To fit the diode, remove `//off` from the lines in `block.part.txt`, `beam_trap.part.txt` and
`main.asm.txt`, print both parts again, and cover the back of the diode and its lead channel with at least 1 mm of black silicone. Its body is clear,
so red light passes round the chip. Wire its cathode to pin 1 of the MONITOR connector (J12, main board r4).

### Leak test

The flow meter also counts any air that leaks in, so test it before trusting a count. Plug the steel inlet tube and run the pump. The flow
should read close to zero. Below 0.02 cm3/s is good. If not, wipe soapy water round the seals one at a time and watch the reading.

### Centring the light

The light has to cross the 0.8 mm air jet within about 0.1 mm, and parts straight off the printer will miss by about 0.35 mm.

1. With the class 2 practice laser in, fit the alignment plug in place of the nozzle, with 0.8 mm nylon fishing line through it. The line stands in for the jet.
2. Turn the slanted screws, one out and one in, until the line glows brightest and evenly. A sixteenth of a turn moves the light about 0.1 mm.
3. Slide the mirror cell until the photodiode signal is highest, then tighten it.
4. Swap in the camera cap and note where the light falls in the picture. That is the jet's position.
5. Put in the real laser, focus it, lock its lens and glue the cooling strip first, because pulling the sleeve out loses the steering. Then close the cover, and use the camera to bring its light to the same place. Always unplug before opening the cover.

### Tools


`tools/` has the depth gauge, a camera cap, a blank plug (print two), an alignment plug, a focus dial and an adapter for a stand-in laser, as STL, STEP and source.
The adapter holds a 7 x 21 mm class 2 laser in the 12 mm sleeve. Print it in black PETG, front down, 0.2 mm layers, 5 walls, no supports. The camera cap replaces the mirror cell, and
the blank plugs replace the nozzle and outlet, so a small camera can look at the light sheet with the light path closed.
Its pocket is a guess for the Arducam B0066-02, so measure the camera's width and the depth of its chip, and change `head_size` and `chip_depth` before printing. Close the cable slot with black putty.
The cap fits with the instrument's cover closed, and the cable can leave through the inlet opening. Never hold the cover switches down to use it. The
direct beam can destroy a camera, so a second 12.5 mm trap glass (Edmund 36-272) is glued in the round seat in front of it.
The focus dial pushes onto the laser's lens. One mark is 8 degrees. Fix it with a dot of glue and leave it on, because a loose dial could fall into the beam. Turn it only with the laser out of the block and unplugged. It needs at least 2 mm of lens to grip.

Before any step with the laser on, work through the [laser safety checklist](../../SAFETY.md).

## Keeping particles

The sample comes down a straight steel tube with a 2.16 mm bore. Clean air then squeezes it to about 0.8 mm inside a
smooth cone, so particles should never reach a narrow wall. `analysis/particle_loss.py` has the estimate.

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
thinnest wall is 0.9 mm, and the resin tips are 0.5 mm. In a ray trace, 85% of the light from
the mirror reaches the photodiode for a 0.3 um particle and 90% for 0.5 um. The nozzles block the rest. Heat, air leaks,
pump pulses and particle loss are only calculated, not measured. Strength has not been checked.
Still guessed: the pressure sensor's width and port spacing, the pump's terminals and foot, and how far the laser's lens stands out (there is room for about 5 mm).

## Main board

The housing is drawn for a main board of 82 x 48 mm that stands beside the laser. That board is not finished, so the model shows a plain stand-in.
Main board r4 (90 x 60 mm) in `electronics/` does not fit this housing.

## What sets the size

The box is 176.5 x 94 x 86 mm without its feet and inlet.

- Length: the light path. The 50 mm lens and the laser behind it take most of it.
- Height: the inlet nozzle above the light and the outlet below it. Shortening the nozzle would lose more particles.
- Depth: the optics block, with the main board in front of it and the staggered filters behind. One larger filter in place of each pair could save roughly 10 mm more.

## Estimates behind the design

`analysis/housing_checks.py` has the sums. They are rough, to show which problems are large.

- **Pump:** at 3 cm3/s it works against about 15 mbar, and its limit for long running is 25. It should run at about a third of full speed.
- **Pump pulses:** the maker calls the vane pump pulsation free but gives no figure. The air through the light should swing by about the same share as the air the vanes
  move, so a 10% swing in the pump gives about 10% at the light. Measure it early. If it is over 10%, a 25 cm3 bottle in the tubes on each side of the pump should cut it to 1 to 5%.
- **Leaks:** a 0.1 mm gap round the lens could let in as much air as the whole sample. The silicone ring and O-ring are there to stop that.
- **Heat:** the box air should run about 7 K above the room, and the laser about 9 K above that with its cooling strip (16 K without). In the worst case, with 4 W in the
  box and a power-hungry diode, it could reach 27 K above the room. The diode's limit is 75 C, and the firmware should turn it off at 60 C. So in that worst case the laser would
  switch off in a room warmer than about 33 C. In normal use the limit is a room of about 44 C.
- **Warming:** the light moves less than 0.1 mm at the jet.
- **Stray light:** a narrow throat hides the edges of the beam holes from the photodiode, and by ray trace costs no signal.

Keep the pump wires twisted and at least 20 mm from the detector cable.

## Safety

The laser is class 3B and can injure an eye instantly. The housing and cover switch are meant to keep
the light inside, but nobody has tested them. Work through the
[laser safety checklist](../../SAFETY.md) before the laser is connected.

Two cover switches at opposite walls are meant to turn the laser off, wired in series in its enable line, so that one stuck
switch does not leave it on with the cover off. The Omron D2F-L lever can trip anywhere in a 3 mm range, so each switch must be set by hand (step 11).
This has not been built or tested.

A third switch is meant to keep the laser off unless the beam trap is fully in. It senses the trap, not the glass inside it. The trap is meant to be glued in
for good, and a metal plate on the cover is a second stop.

To leave out the second switch, remove the lines named `second_` in `base.part.txt`, `cover.part.txt` and
`main.asm.txt`, and fit the 0 ohm bridge across its connector on the main board.
