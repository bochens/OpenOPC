# OpenOPC Light housing and optics

Full 3D model of the instrument: laser, lens, mirror, photodiode, air jet, filters,
pump, flow meter, circuit boards, hoses, cables and housing. The numbers on this page are calculated.

- `openopc_light.step`: the whole assembly, for FreeCAD or any other CAD program
- `source/`: the editable source, in Partdown, the text format of Claude's 3D Builds page.
  `main.asm.txt` holds the assembly and its adjustable distances
- `tools/`: printed tools, and the scripts that move the adjusters and put the instrument together in the 3D model.
  Their output is in `tools/results/`
- `hose_fitting.step`: the hose fitting with its tube, sleeve and screws, which takes the funnel's place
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

The circuit boards are the real, routed ones. Their JST PH sockets, their USB-C and memory card sockets and the flow sensor are drawn from the makers'
drawings, which had no 3D shape we could include. The pump, filters, laser holder, lens, trap glass and cover switches are drawn from sizes in the sellers' listings or datasheets, not from
parts in hand. These sizes were not listed anywhere we could read, so measure them before printing the parts that hold them:

- Pump: where its terminals sit, and the outline of its foot
- Laser holder: how far its lens stands out of the front (there is room for about 5 mm)
- Spring plungers: how hard they push, within 4.5 to 16 N

## Printing

Print the cover and every part that touches the light path in black. Orange or pale
plastic lets red laser light through.

| Part | Process | Side on the bed | Supports |
| --- | --- | --- | --- |
| Optics block | FDM, PETG | beam trap end, standing up, with a brim | none, with bridges up to 12 mm |
| Base, with filter stand, flow tube spool, switch posts and board frame | FDM, PETG | floor | none, with bridges up to 15 mm |
| Cover | FDM, PETG | top | none |
| Mirror cell | FDM, PETG | back, with the lettering | none |
| Lens tube, with light baffles | FDM, PETG | exit end | none |
| Laser sleeve | FDM, PETG | either end | none |
| Beam trap | FDM, PETG | cap | none |
| Laser monitor cap | FDM, PETG, solid | flat top | none |
| Inlet funnel, for open air | FDM, black TPU, 0.1 mm layers, solid | top | none |
| Hose fitting, for tubing | SLA, black resin | tilted, supports off the inner barb and the cone | from the slicer |
| Focus wheel | SLA, black resin | flat | none |
| Inlet nozzle | SLA, black resin | tilted, supports off the tip and O-ring groove | from the slicer |
| Outlet elbow | SLA, black resin | same | from the slicer |
| Air manifold, with the air bottle inside | SLA, black resin | standing, with the bottle's open back facing up. The other way round it needs supports inside, where you can't see them | from the slicer |
| Air bottle lid | SLA, black resin | flat | from the slicer |

The nozzle, outlet and manifold carry air. Resin is airtight and smooth, and it can make the 0.5 mm wall of the tips. Flush their
bores with clean alcohol before curing, or the eight 1 mm holes in the nozzle may block. Tap the holes on top of and
under the manifold M3. Wash the inside of the air bottle well through its open back, cure it, then glue the lid on with epoxy all the way round.

## Assembly

There are 15 printed parts, plus printed tools. Hardware:

| Item | Count | Where |
| --- | --- | --- |
| M3 x 8 screw | 19 | nozzle 2, outlet 2, block to base 4, cover 4, hose fitting 2 (never longer ones, because the holes end in a thin floor), manifold 1, clean air screw on the manifold 1, and 3 for the camera cap while focusing |
| M3 x 16 screw | 4 | mirror cell, to adjust it |
| O-ring, 3 x 2 mm, rubber of 50 to 70 Shore A | 12 | stacks of three round those screws, between the cell and the block |
| M3 x 5 screw | 4 | main board |
| M2.5 x 6 screw and washer | 4 | detector board |
| M2 x 10 screw and nut | 6 | cover switches 4, trap switch 2 |
| M3 x 5 set screw | 3 | laser sleeve, lens tube, beam trap |
| M3 x 10 set screw | 2 | the slanted screws that aim the laser |
| M4 x 15 spring plunger with a plastic bolt (such as Ganter GN 616) | 2 | opposite the slanted screws, to push back |
| M3 x 3 set screw | 2 | in the sides of the laser sleeve, to grip the laser |
| O-ring | 4 | 15 x 1.5 detector board, 15 x 2 lens tube, two 8 x 1.5 nozzle and outlet |
| Heat-set insert | 22 | block 12 M3 and 4 M2.5, base 4 M3, cover 2 M3 beside the air inlet, pressed in from outside |
| Black glass, 12.5 mm round x 2.9 mm, Schott NG9 (Edmund 16-657) | 1 | beam trap, in a slot 3.85 mm wide |
| Aluminium strip, 13 x 6.8 x 1 mm | 1 | beam trap, behind the glass |
| Aluminium plate, 30 x 30 x 1 mm | 1 | inside the cover's right wall |
| Aluminium sheet, 80 x 58 x 2 mm | 1 | cooling plate for the laser, cut and bent once |
| Black closed-cell sponge sheet, 3.2 mm thick | 1 | two rings, 34.8 mm outside and 31 mm inside, laid on each other for the mirror cell, and a 10 x 20 mm pad for the post inside the cover |
| BPW34 photodiode | 1 | laser monitor, on top of the block |
| Cable tie, 2.5 mm wide | 8 | filters 2, pump 1, flow sensor 1, laser cable 1, switch cables 3 |
| Rubber foot, 14 mm | 6 | four at the corners, two under the middle. The middle ones take the load if the box is dropped |
| Resistor, 3.3 ohm, 1 W, with leads | 1 | in the pump's plus wire |

Hoses. Cut them to these lengths:

| Hose | Length (mm) | From | To |
| --- | --- | --- | --- |
| Silicone, 5 mm bore, 8 mm outside | 151 | outlet elbow | lower filter, laser end |
| same | 120 | manifold, wide barb low at the rear | upper filter, laser end |
| same | 2 x 13 | manifold's two long barbs | filters, pump end |
| Silicone, 3 mm bore, 5 mm outside | 2 x 12 | pump's two ports | manifold |
| same | 27 | manifold, upper right barb | flow sensor, port marked high |
| same | 13.3 | manifold, barb that points to the front | nozzle's side barb |
| same | 15 | manifold, lower right barb | flow tube |
| same | 6.5 | hose fitting, barb inside | slides over the steel inlet tube |
| Flow tube: polyurethane, 1/8 inch outside, 0.066 inch bore | 600 | the 15 mm hose | open end inside the box |

The flow tube is polyurethane because a PTFE tube of this size needs a bend radius of about 17.5 mm, and the coil has 16.5 mm.

Cables. The lengths leave about 15 mm to spare:

| Cable | Plug on the main board | Wires | Length (mm) |
| --- | --- | --- | --- |
| Laser, with its temperature sensor | LASER (J6), PH 6-pin | 6 | 80 |
| Pump, with the resistor in the plus wire | PUMP (J7), PH 3-pin | 2 | 230 |
| Front cover switch | COVER FRONT (J5), PH 2-pin | 2 | 150 |
| Flow sensor | FLOW (J8), PH 4-pin | 4 | 200 |
| Detector board | DETECTOR (J4), PH 5-pin | 5 | 110 |
| Trap switch | TRAP (J11), PH 2-pin | 2 | 130 |
| Rear cover switch | COVER REAR (J10), GH 2-pin | 2 | 130 |
| Laser monitor | MONITOR (J12), GH 3-pin | 2 | 150 |
| Inlet ground wire, with an M3 ring | under the board screw nearest DETECTOR | 1 | 70 |

Do steps 1 to 6 with no laser connected.

1. Press in the inserts. Tap the three set screw holes on top of the block, the two slanted ones and the two in the sides of the laser sleeve, M3.
   Tap the two slanted holes low on the block's sides M4 for the spring plungers. Smooth all inner edges, so they don't cut the lens tube's O-ring.
   Try the laser sleeve, lens tube and beam trap in the 18.2 mm bore now. They have 0.4 mm of room, so a rough print may need light sanding.
2. Beam trap: paint the metal strip and the cover plate matt black with heat-proof paint. Glue the strip to the back of the trap, then
   slide the glass into its 45 degree slot until it stops, and glue it at both sides. When the glue is hard, glue the trap
   into the block for good and tighten its set screw. Glue the plate into its seat in the cover, and glue the black sponge
   pad to the foot of the post inside the cover. Glue in the monitor photodiode now too (see Laser monitor).
3. Lens: glue it into the lens tube, flat face against the shoulder. The seat leans 1.5 degrees, so the lens sits slightly turned, which is right. Fix it with three small dots of epoxy at its edge. Then run a thin ring of
   black silicone all the way round the lens edge, because a gap there leaks. Grease a 15 x 2 O-ring and put it in the tube's groove. Push the tube into the block
   with the depth gauge, tongue in the notch, until the gauge's bar touches the block. Keep the bar level with the top of the
   block and tighten the set screw. The tube's back face is then 41.0 mm inside the block.
4. Laser: turn it in the sleeve so that the wide direction of its beam runs side to side, level with the table. Don't glue the cooling plate yet, because it
   would fix that angle for good (see Cooling plate). Put the front of the sleeve into the recess in the back of the gauge and push the laser forward until it stops. Its front then stands
   2.0 mm out of the sleeve. Tighten the two small screws in the sides of the sleeve until they are flush. They hold the laser even when the
   sleeve is out of the block. Then glue the focus wheel onto the laser's lens with a little epoxy, square, with its lower face 0.8 mm off the laser's front (use a feeler gauge). Keep glue off the thread and the glass.
   Push the sleeve into the block, line up the notch with the line on the block, and turn the top screw down into its dimple in the sleeve. The dimple sets the depth, and the knob then stands
   0.4 mm off the block. Turn both slanted screws until they touch the sleeve. Then turn in both spring plungers until each bolt is pushed in by about half, 0.75 mm.
5. Mirror: the mirror may be 24.5 to 25.5 mm across and its pocket is 25.7 mm, so centre it by eye. Then glue it into its cell with three dots of silicone at its edge. Lay the two sponge rings in the block's groove. Put three
   small O-rings on each of the four 16 mm screws, in the pockets at the corners of the cell, and screw the cell to the block. Turn all four screws until the gap to the block is the same at every corner, about 1.3 mm (use a feeler gauge). While adjusting later, keep every corner between 0.8 and 1.8 mm.
   Fit the detector board, nozzle and outlet with their O-rings. The outlet's barb points to the laser end. Slide the 17.4 mm steel tube into the nozzle until 4.9 mm shows above it (use a caliper), and seal it with epoxy all the way round. Air that leaks in there goes straight into the sample.
   Before the epoxy sets, wrap the bare end of the ground wire tightly twice round the steel tube just above the nozzle, and lay the wire in the groove in the nozzle's top.
   It must not stand higher than the nozzle, or the cover presses on it. Check with a meter that the tube and the wire's ring are connected.
6. Base: fit the trap switch and the front cover switch to the front post, and the other cover switch to the rear post, with their cables soldered on. Lower the block straight down and screw it on from below. Push the
   clock battery (CR1220, plus side up) into its holder and fit the main board. Clamp the ring of the inlet's ground wire under the board screw nearest DETECTOR. The front cover switch plugs into COVER FRONT (J5) and the rear one into COVER REAR (J10), never the other
   way round. The cables of the trap switch and the front cover switch share a post, so put each in its own sleeve and tie each to its own pair of holes in the tab beside the post, one low and one high.
   Tie the rear switch's cable to its post in the same way, and lead it between the cooling plate and the block, never across the slanted screws. Tie the laser cable to the tab on top of the board's frame. The ties keep wires off metal edges and take the pull off the plugs. Turn the head of every tie away from the cover, because at the laser cable there is only about 0.4 mm of room behind the tab. With the plugs
   swapped, one crushed spot in both cables could bypass all three switches.
7. Set all three switches now, before any laser runs. Put a 0.5 mm feeler gauge under the cover. With a meter on each cover switch, slide it up until it
   just clicks, then tighten it. It should open again before the cover has lifted 1 mm. The trap is already glued in, so set its switch by sliding it toward the trap's
   ear until it just clicks, then 0.5 mm further.
8. Do all the light work now: focusing, centring and setting the mirror (see Focusing the laser and Setting the mirror). The pump and
   manifold cover mirror screw 3 later. That one is never turned while aiming. The other three, the slanted screws and the focus wheel can still be reached with the cover off.
9. Pump cable: solder the 3.3 ohm resistor into the plus wire, about 75 mm from the plug, and cover it with heatshrink. If the pump jams, it can make about 1 W until the firmware switches the pump off, so it must hang in free air under
   the optics block, a few millimetres from plastic and hoses. Solder the wires and a 100 nF capacitor to the pump. Lay the cable under the block and through the tunnel under the flow tube's spool.
10. Pump and manifold: check that the bottle's lid is tight. Of the two short barbs at the bottom, close the front one with a finger. Pull on the long barb of the lower filter with a syringe and a piece of hose. When you let go, the plunger should spring back. Then join
    pump and manifold on the bench with the two 12 mm hoses, and set the clean air screw in the manifold's top. Line the pump's seat with 0.5 mm foam. Set both down on the left and slide them in together, 36 mm to the right, motor
    first and foot down. Fix the manifold with one screw from below and tie the pump. Do this before the filters go in.
11. Filters: push the two 13 mm hoses all the way onto the manifold's long barbs. Press both filters into the stand from the back, one above the other, and slide the hoses back over their stubs. Hold each filter with a cable tie through its two small holes.
    Then fit the 151 mm and 120 mm hoses as listed above.
12. Drop the coiled flow tube over its spool and join it with the 15 mm hose. Tie the flow sensor on top, lying on its side with its ports to the left. Fit the last two hoses, then plug in the cables and
    do the leak test again.
13. Check all three switches once more, as in step 7, because work on the pump and tubes can knock a switch or trap a cable.
14. In a dark room, hold a bright torch against the rim of the printed funnel, and also at the card slot, with no card in it. If light shines through the plastic, print it again, solid or in a darker plastic. Then lower the
    cover and push the funnel into the hole on top until it snaps under the cover's wall and lies flat. It slides over the end of the steel tube.
    To use tubing, fit the hose fitting instead (see Connecting a hose).
15. Fit jumper JP1 for full laser power only after section 6 of the [safety checklist](../../SAFETY.md) has passed with every part in place, and
    the cooling plate is glued in. Unplug USB first, lift the cover, and use long tweezers from above. Then close the cover and go on with section 7.

### Cooling plate

Cut the plate from `source/heat_strip.part.txt`: a 58 x 66 mm plate of 2 mm aluminium with its lower front corner cut away, a 7 mm wide tongue bent at 90 degrees out of that corner, and a
9 mm hole for the wires. Bend it with an inside radius of 3 mm. 5052-H32 or softer sheet should take that, but 6061-T6 may crack. Round off its edges and cover them, and the edge of the wire hole, with tape or heat-shrink. Leave the top
face of the tongue bare. Glue the temperature sensor flat on the inside of the plate, beside the wire hole, with heat-conducting epoxy.

Glue it only after a camera picture shows the light sheet about 2.1 mm wide, because it fixes how the laser is turned. Short runs at 71 mA (jumper JP1 off)
don't need the cooling. Unplug the instrument, open the cover and leave the laser gripped in its sleeve. Put heat-conducting epoxy on the tongue's top face
and slide it in from the back, under the laser. Support the plate until the epoxy is hard, so its 20 g don't tip the sleeve.

The plate touches the laser diode's case, which is circuit ground, so it must touch no other metal. Route the cables of the cover and trap switches well away from it. If an
edge cut into one of them, it could join the two wires and act like a closed switch, so the laser would no longer turn off.

### Air path

The filters are United Filtration DIF-MN50, with straight 1/4 inch (6.35 mm) stubs. The hoses and their lengths are in the table under Assembly.

1. The sample leaves the outlet elbow through the 151 mm hose and goes into the lower filter.
2. The lower filter pushes straight onto the manifold. Inside it the air passes a small bottle of about 13 cm3, which smooths the pump's pulses, and goes on to the pump's suction side.
3. The pump blows through the manifold and the 120 mm hose into the upper filter.
4. The upper filter also pushes straight onto the manifold. This clean air has three ways out: to the nozzle's side barb, where it wraps the sample,
   to the flow tube, and to the pressure sensor, which measures the drop along the flow tube.

The pump runs in reverse: suction is its rear port as fitted, which is the port the maker marks as pressure. Swap its two wires, and check the direction with a wet finger or a thread
before joining the filters. The M3 screw on top of the manifold sets the clean air around the sample. Wrap it in PTFE tape so it doesn't leak, and lock it with a drop of nail varnish once it is set.
It is touchy: an eighth of a turn changes the clean air by about 30%. Set it by how long the scatter signals last, because more clean air makes the particles cross the light faster.
Do this after the laser is focused and the thickness of the light sheet is known. Unplug, open the cover, turn the screw a little, close the cover, plug in, and measure again.

| Clean air (cm3/s), with 1 cm3/s of sample | Speed at the light (m/s) | Length of the scatter signal for a sheet 37 um thick (us) |
| --- | --- | --- |
| 1.5 | 1.7 | 22 |
| 2.0, the goal | 2.1 | 18 |
| 3.0 | 2.9 | 13 |

The speeds are calculated, for particles up to 3 um. For another sheet thickness, divide the thickness in um by the speed in m/s. That gives the length of the scatter signal in us.

There is no outside exhaust. The far end of the flow tube is open inside the box, and the filtered air, about 1 cm3/s, leaves through the slots in the floor.
All hoses are in the 3D model. The two long ones bend no tighter than 12.7 mm, which is the limit in the data sheet of a similar 5 x 8 mm hose.

### Laser monitor

A BPW34 on top of the block watches the laser's brightness, so the readings can be corrected when it drifts. It looks through a 3 mm hole at the weak reflection
from the trap glass. That is still a real beam, so **never run the laser with this hole open or closed by putty**.

Glue the diode into its seat, face down, before the laser is ever connected. Its body is clear, so red light passes round the chip. When the glue is hard, fill the printed cap with black silicone and press it over the diode, so that at least 1 mm of silicone
covers its back and 3 mm every edge. The cap also holds the cable, a JST GH lead with a 3-pin plug (GHR-03V-S), which runs under the block to MONITOR (J12). Wire the diode's cathode to pin 1 and its anode to pin 3.
Press the cable into the two clips on the floor.

![The second photodiode sits over the black glass and sees its weak reflection](../images/second-photodiode.png)

### Leak test

The flow meter also counts any air that leaks in, so test it before trusting a count. Do it with the cover off, so that the
switches keep the laser off, and send no laser command. Stick a piece of tape over the end of the steel tube and run the pump. The flow
should read close to zero. Below 0.02 cm3/s is good. If not, wipe soapy water round the seals one at a time and watch the reading.

### Focusing the laser

The lens is turned through a slot in the top of the block, with the laser left in place. **Only ever turn it with USB unplugged.**

1. Take the mirror cell off, with its O-rings, and take out the sponge rings. Fit the camera cap with three M3 x 8 screws. Screws for it may be 12 mm long at most, because the holes behind it are 8 mm deep, so the cell's 16 mm screws are too long. Fit the two blank plugs. Close the cover, plug in and take a picture with the laser at 71 mA or less.
2. Unplug, then lift the cover. Put a 1.5 mm hex key straight down through the slot into a hole in the focus wheel, and swing it. The marks beside the slot are 8 degrees apart. If the key reaches the end of
   the slot, lift it out and use the next hole.
3. Take the key out. Check that nothing has fallen in and that the black pad is still on its post. Close the cover, plug in, and take the next picture.
   `light/analysis/laser_focus.py` works out how far to turn from two pictures. The sheet stays sharp enough over about 14 degrees of turn.
   Never turn the wheel more than one full turn either way from where it started, because it has only about 1.2 mm of room before the lens tube.
4. When it is sharp, unplug and let a small drop of black silicone down through the slot onto the edge of the wheel. That holds it and can be cut later.

![Focusing the laser: turn the wheel with a key, close the cover, take a picture](../images/focus-laser.png)

The post inside the cover presses the pad over the slot, so closing the cover always closes the slot. If the pad is missing, stop.

### Setting the mirror

The mirror is part of a ball, so tilting it does the same as sliding it. Its image of the jet has to land on the photodiode, which is 2.65 mm across.
The cell stands on O-rings at its four corners. Tightening a screw pulls its corner in, and loosening it lets the rubber push the corner out. Published particle spectrometers hold their mirror in the same way.
Seen from behind, screws 1 and 2 are at the top, 2 and 4 on the laser's side. The numbers are printed on the cell.

![Which screws move the light in which direction](../images/set-mirror.png)

| Turn together | What it does for each full turn |
| --- | --- |
| Screws 2 and 4 | Moves the mirror's aim left or right by 0.37 mm, and the light on the photodiode by about 1.1 mm |
| Screws 1 and 2 | Moves the aim up or down by the same amount |
| All four | Moves the mirror 0.5 mm nearer or farther |

![Tightening two screws tilts the mirror and moves its light onto the photodiode](../images/how-the-mirror-screws-work.png)

Screw 3 is the fixed corner. It only turns together with the other three, and only before the pump goes in.

1. Put the class 2 practice laser in, fit the alignment plug in place of the nozzle, with 0.8 mm nylon fishing line through it. The line stands in for the jet.
2. Aim the light at the line with the two slanted screws until the line glows brightest and evenly. Turning a screw in pushes the sleeve away from it, and the plunger on the other side pushes it back when the screw is loosened. A sixteenth of a turn moves the light by
   less than 0.1 mm. Go no further than 2/3 of a turn from the middle with either screw. That is 1 degree, and moves the light 1.2 mm sideways or 0.9 mm up and down.
   **Nothing stops the screws there.** By about 2.5 degrees the real laser would shine on black plastic inside the block and could melt it. If 2/3 of a turn is not enough, stop and find out what sits crooked.
3. Watch the photodiode signal. Turn screws 2 and 4 by the same amount until it is highest, then screws 1 and 2, then 2 and 4 once more. Use steps of an eighth of a turn.
4. Turn all four screws an eighth of a turn the same way. If the signal rises, go on, and repeat step 3. If not, go back.
5. Keep each pair within one full turn of where it started. That is as far as the movement was tested. If you need more, the mirror sits too far off centre in its pocket: loosen its glue and centre it again.
   By calculation about 1 build in 20 needs this.
6. Put a drop of nail varnish on the screw heads.
7. To take the cell off and put it back, note the number of turns of each screw, or measure the four gaps. Swap in the camera cap and note where the light falls in the picture. That is the jet's position.
8. Put in the real laser and focus it as above. Then use the camera to bring its light to the same place with the slanted screws, with jumper JP1 off all the time. Unplug before you lift the cover for every single turn, and close the cover before you plug in again. The limit of 2/3 of a turn from the middle counts here too. Glue the cooling plate, and
   put the mirror cell back with the same four gaps.

![The two slanted screws push the back of the laser, and two spring plungers push it back](../images/aim-laser.png)

Screw A is on the front side of the box and screw B on the back side.

### Tools

`tools/` has the depth gauge, a camera cap, a blank plug (print two), an alignment plug and an adapter for a stand-in laser, as STL, STEP and source.
The adapter holds a 7 x 21 mm class 2 laser in the 12 mm sleeve. Print it in black PETG, front down, 0.2 mm layers, 5 walls, no supports. The camera cap replaces the mirror cell, and
the blank plugs replace the nozzle and outlet, so a small camera can look at the light sheet with the light path closed.
Its pocket is a guess for the Arducam B0066-02, so measure the camera's width and the depth of its chip, and change `head_size` and `chip_depth` before printing. Close the cable slot with black putty.
The cap fits with the instrument's cover closed, and the cable can leave through the inlet opening. Never hold the cover switches down to use it. The
direct beam can destroy a camera, so a second 12.5 mm trap glass (Edmund 16-657) is glued in the round seat in front of it.
It passes 0.02 to 0.06% of this red light, more than the 0.01% on its label, which is for green. So start with the shortest exposure.

Before any step with the laser on, work through the [laser safety checklist](../../SAFETY.md).

## Keeping particles

The air goes in through a small funnel, almost level with the top of the box, and then down a short steel tube with a
1.75 mm bore. Clean air squeezes it to about 0.8 mm inside a smooth cone, so particles should never reach a narrow wall.

Why a funnel: air is drawn in at only 0.42 m/s. Wind carries large particles straight past a tube that sticks up, because
they are too heavy to turn into it. Along the surface of the box the air is slower, so they can follow the turn.
Share of each size that gets in, by calculation:

| Size (um) | Still air | Wind 0.5 m/s | 1 m/s | 2 m/s | 2 m/s, upright tube |
| --- | --- | --- | --- | --- | --- |
| 1 | 97% | 96% | 91% | 79% | 47% |
| 3 | 97% | 96% | 92% | 78% | 23% |
| 5 | 97% | 95% | 93% | 75% | 4% |
| 10 | 98% | 95% | 91% | 63% | 0% |

These numbers are for smooth wind along a flat top. On the real box the wind lifts off at the front edge and swirls over the inlet,
which could not be calculated reliably. It needs a test with a fan and smoke.

- Rain falls straight into the funnel, so use the instrument under a roof or in a sheltered place.
- Set the clean air to 1.5 to 2 cm3/s with the manifold screw.
- Use 1/8 inch stainless tube with a 0.069 inch (1.75 mm) bore, as sold in hardware shops. Cut it square, deburr it, and wire it to circuit ground.
  Don't use a wider bore with the funnel, because it lets more laser light out.
- Keep the inlet facing up. In a level 3.2 mm tube, 10 cm loses about 9% at 3 um, 23% at 5 um and 74% at 10 um.

### Power and memory card

<img src="../images/openopc-light-ports.png" width="480" alt="The left wall with the USB-C opening and, below it, the slot for the memory card">

- Power: 5 V, 1 A or more, on the USB-C port at the left end. A computer, a phone charger or a power bank will do.
- Power bank: Light should draw 0.3 to 0.4 A while it measures and less than 0.1 A when idle. Some power banks switch themselves off at such a small current,
  so pick one with a low-current mode. A 10 Ah bank should last about 15 hours, by calculation.
- Memory card: micro-SD. Push it into the slot with a fingernail until it clicks. Push it again and it springs out by 3.4 mm.
- Take the card out, or leave it clicked in, before you lift the cover. A card that has sprung out half way holds the cover down and could break its socket.
- The clock battery is a CR1220 coin cell on the main board. To change it, unplug USB, open the cover and take the board out.

### Connecting a hose

![The funnel and the hose fitting, from outside and cut through the middle](../images/openopc-light-inlets.png)

The funnel and the hose fitting swap from outside, with the cover on.

1. Unplug USB. The open hole is 16 mm wide, and a screw that falls through it could touch the electronics.
   If one does fall in, leave USB unplugged, open the cover and take it out.
2. Lift the funnel out with a fingernail in the hollow behind it.
3. Push the fitting down over the steel tube, with its soft sleeve inside, and hold it with two M3 x 8 screws. Never use longer ones.
4. Push your hose onto the 1/4 inch steel tube, or join it with a standard union for 1/4 inch tube. A soft hose of 4.8 mm (3/16 inch) bore
   stretches over it and holds by itself. A hose of 1/4 inch bore needs a clamp.
5. Plug USB in again only when the fitting or the funnel is fully seated.
6. Check for leaks. Let the pump run and close the far end of the hose with a finger for a few seconds. The flow reading must fall to
   nearly zero. If it doesn't, air leaks in, most likely at the soft sleeve.

To make the fitting, cut 24 mm of 1/4 inch stainless tube with a 4.93 mm bore, deburr it and glue it into the socket with epoxy.
Push a 6.5 mm piece of the 3 mm silicone hose onto the barb inside. All its parts are in `hose_fitting.step`.

- Use black, carbon-filled conductive silicone hose. PTFE and PVC hold charge, which pulls particles to the wall. Conductive silicone gives off
  siloxane vapour that can coat particles, so keep it short. The 1/4 inch tube sits in plastic and has no ground wire, so ground the other end of the conductive hose.
- Never blow pressurised air into the inlet. Let a calibration source overflow through a tee, so that the hose stays at room pressure.
- Put no filter or dryer in the hose. Anything that holds the air back makes the instrument draw more clean air instead, and then the
  particles cross the light faster. By calculation, a pull of 0.1 mbar adds 8% to the clean air, and 1 mbar adds 65%. A plain hose
  1 m long with a 4.9 mm bore pulls only 0.01 mbar. If you can't avoid it, set the clean air screw again with everything connected.
- A slammed door or a squeeze of the hose spoils less than a tenth of a second of data, by calculation.
- Keep the hose short and upright. Light draws only 1 cm3/s, so large particles have time to settle in it. For a long line, pull more air through it with a separate pump and sample from a tee.

Share lost, by calculation (`light/analysis/particle_loss.py`):

| Size (um) | In the fitting and steel tube | In each 10 cm of level hose, 4.8 mm bore |
| --- | --- | --- |
| 0.3 | 0.1% | 0.2% |
| 1 | under 0.1% | 2% |
| 3 | 0.2% | 13% |
| 5 | 0.5% | 33% |
| 10 | 1 to 3% | 95% |

## Checked so far

Everything here was checked in the 3D model or by calculation. Nothing was built or measured.

| Check | Result | Script or source |
| --- | --- | --- |
| Parts overlap at the drawn position | Passed. None, with all hoses, cables and screws in place | |
| Mirror screws, one turn in and out, 13 settings | Passed. Nearest part 0.18 mm away, screws 0.27 mm clear of their holes | `tools/mirror_motion.py` |
| Focus wheel, one turn each way | Passed. The key swings 38 degrees and needs 30 | `tools/focus_motion.py` |
| Laser safety, on paper | Passed for this housing, with the funnel and with the hose fitting. By calculation less than 1 uW comes out anywhere except up the air inlet. Nothing came out of the card slot or the USB opening | [safety checklist](../../SAFETY.md) |
| Laser tilted 1 degree in 8 directions | Passed. Nearest part 0.16 mm away | `tools/laser_aim_motion.py` |
| Can the screws make up for printing errors? | 94.5% of 2000 calculated builds stay within the tested travel. The others need the mirror centred again | `light/analysis/alignment_budget.py` |
| Put together in the order above, 34 steps, or 35 with the hose fitting | Passed. Every part has a clear path. Only the funnel's soft lip has to bend, by 0.3 mm. A straight key reaches every screw at its step | `tools/assembly_test.py`, and `checks/mechanical.py light` and `light_hose` |
| Sizes off by up to 0.2 mm for printed and 0.1 mm for bought parts | 21 of 962 close pairs could touch, and the same 21 with the hose fitting. Most rest on each other anyway. The sleeve, lens tube, laser and trap glass could get tight, so try them early and sand if needed | `tools/tolerance_test.py` |
| Openings in the air path wider than 0.2 mm | Passed. None in the light chamber, manifold, filters, pump or hoses | 3D air calculation, not in this folder yet |
| Pressure the pump must make | Passed. 5.1 mbar at 17% of its speed. The filters can get 5.6 times as tight before the pump reaches its limit of 25 mbar | same |
| Air stream at the light | Passed. 0.75 mm wide, less than 0.01 mm off centre | same |
| Pump pulses | Passed with the air bottle. If the pump's flow swings by 10%, the air at the light swings by at most 9.5%, and the limit is 10%. Without the bottle it was 21%. **The pump's real pulse size is unknown** | same |
| Printing without supports | Passed for the parts printed from filament | |
| Dropped flat from 10 cm, or pressed with a thumb | Passed. 10 MPa at most, where the limit used is 12.5. The front wall bends 1.3 mm under a thumb | |
| Cover lifted 110 mm in steps, with a memory card left in | Passed. It touches nothing. Its switches open after about 0.5 mm, while it still overlaps the base by 6.5 mm | |
| Plugs pulled with the cover off | Passed, with at least 3.7 mm of room. Cut the laser cable's tie before pulling its plug | |
| O-rings squeezed when parts sit to one side and holes are printed 0.1 mm too large | Passed after a change. The first rings of the lens tube, nozzle and outlet would have left a gap, so they are thicker or larger now | `tools/parts_loads.py` |
| Springs, hose bends, barbs, posts, tabs and the funnel's snap lip | Passed. The funnel goes in with about 28 N, a firm thumb. A 10 cm drop can still make the laser jump off its aiming screws and back, so check its aim after a drop | same |
| Pull on the hose: 50 N up, or 30 N sideways | Passed for a normal print. The fitting could take 2.4 times as much and moves at most 0.7 mm. A badly printed cover could crack at these sideways loads, so don't carry the box by its hose | [pull_test.txt](tools/results/pull_test.txt) |
| Light coming up the air inlet | Up to 0.6 mW with the funnel, with the hose fitting and no hose, or with neither, in the worst fault. The limit for a blink is 1 mW | `light/analysis/inlet_light.py` |
| Air drawn in from wind | Passed on a flat top with the funnel: at 2 m/s it takes in 79%, 78%, 75% and 63% of 1, 3, 5 and 10 um particles. The upright tube failed with 47%, 23%, 4% and 0% | 3D air calculation, not in this folder yet |
| Black glass in the beam trap | Passed. At most 0.03 mW of a 120 mW beam gets through. The plastic round the glass reaches about 48 C in a 25 C room, and 61 C with the pump at full load and the worst board fault. PETG starts to soften near 70 C, so with both of those at once the warmest room is about 34 C | `light/analysis/trap_heat.py` |
| Light from the mirror that reaches the photodiode | 84% when aligned. The nozzles block the rest | `light/analysis/nozzle_shadow.py` |

Needs real parts: how the screws feel, whether the settings stay after shaking and warming, how well the seals hold, pump pulses, stray light, and the laser's real pointing error.

## Main board

The housing is drawn for main board r7, 82 x 48 mm, which stands beside the laser. r6 has the same outline, but its USB-C port sits 4.5 mm lower and would not meet the opening. r5 must not be built, and older boards (90 x 60 mm) do not fit. The plugs in the model are rough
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
- **Pump pulses:** the maker calls the vane pump pulsation free but gives no figure. A calculation with every hose and filter as drawn shows that the air path
  would resonate near 83 pulses a second. If the pump's flow swings by 10%, the air at the light would swing by 21% there, and the limit used here is 10%.
  So the air manifold has a bottle of 13.3 cm3 on the suction side, between the lower filter and the pump. With it the swing at the light is at most 9.5%, at 5 pulses a second. At 20 a second it is 7.5% and at 50 it is 5.2%.
  The sample flow alone still swings by up to 14.5%. A bigger bottle hardly helps: 18 cm3 gives 9.4%. On the outlet side a bottle would make things worse.
  **The pump's real pulse size is unknown.** If it swings by more than 10%, the air at the light goes over the limit even with the bottle.
  Measure the pump's real pulses early, before building the rest.
  The simpler sum in `housing_checks.py` gave 10 to 14%, which is too hopeful.
- **Leaks:** a 0.1 mm gap round the lens could let in as much air as the whole sample. The silicone ring and O-ring are there to stop that.
- **Heat:** the box air should run about 7 K above the room, and the laser about 6 K above that with its cooling plate (16 K without). In the worst case, with 4 W in the
  box and a power-hungry diode, it could reach 23 K above the room. The diode's limit is 75 C, and the firmware should turn it off at 60 C. So in that worst case the laser would
  switch off in a room warmer than about 37 C. In normal use the limit is a room of about 47 C.
- **Warming:** the light moves less than 0.1 mm at the jet.
- **Stray light:** a narrow throat hides the edges of the beam holes from the photodiode, and by ray trace costs no signal. Three slits after the lens stop most of the light the
  lens scatters. The beam should pass them almost untouched. The lens leans 1.5 degrees, so its reflection should come back slightly to one side of the laser diode. Light that goes straight back into the diode can make it flicker.
- **Mirror:** 0.2 mm off to one side should cost about 4% of the light, 0.3 mm about 18% and 0.5 mm more than half.

Keep the pump wires twisted and at least 20 mm from the detector cable.

## Safety

The laser is class 3B. The housing and cover switches are meant to keep the light inside. Work through the
[laser safety checklist](../../SAFETY.md) before the laser is connected.

Two cover switches, one at the front right and one at the rear left, are meant to turn the laser off, wired in series in its enable line, so that one stuck
switch does not leave it on with the cover off. The Omron D2F-L lever can trip anywhere in a 3 mm range, so each switch must be set by hand (steps 7 and 13).

A third switch is meant to keep the laser off unless the beam trap is fully in. It senses the trap, not the glass inside it. The trap is meant to be glued in
for good, and a metal plate on the cover is a second stop.

To leave out the second switch, remove the lines named `second_` in `base.part.txt`, `cover.part.txt` and
`main.asm.txt`, and fit the 0 ohm bridge across its connector on the main board.
