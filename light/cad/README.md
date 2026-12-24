# OpenOPC Light housing and optics

Full 3D model of the instrument: laser, lens, mirror, photodiode, air jet, filters,
pumps, flow meter, circuit boards, hoses, cables and housing. The numbers on this page are calculated.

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

The photodiode sits at 17 mm. At 15 mm the signal would be the same, but more
light would be lost if the mirror is slightly off. See `light/analysis/nozzle_shadow.py`.
The nozzle tips are part of the printed nozzle and outlet, so changing that gap means printing them again.

## Sizes to measure on your parts before printing

The circuit boards are the routed ones, from their KiCad files. Their JST PH sockets, USB-C and memory card sockets, the photodiodes and the flow sensor are drawn from the makers'
drawings. The pumps, filters, laser holder, lens, trap glass and cover switches are drawn from sizes in the sellers' listings or datasheets.
Those don't give the sizes below, so measure them before you print the parts that hold them:

- Pump: where its terminals sit, and the outline of its foot
- Laser holder: how far its lens stands out of the front (there is room for about 5 mm)
- Probe socket: the size of its body behind the panel (there is room for 9 x 9 x 10 mm)
- Spring plungers: how hard they push, within 4.5 to 16 N

## Printing

Print the cover and every part that touches the light path in black. Orange or pale
plastic lets red laser light through.

| Part | Process | Side on the bed | Supports |
| --- | --- | --- | --- |
| Optics block | FDM, PETG | beam trap end, standing up, with a brim | none, with bridges up to 12 mm |
| Base, with filter stand, pump walls, switch posts and board frame | FDM, PETG | floor | none, with bridges up to 15 mm |
| Cover | FDM, PETG | top | none |
| Mirror cell | FDM, PETG | back, with the lettering | none |
| Lens tube, with light baffles | FDM, PETG | exit end | none |
| Laser sleeve | FDM, PETG | either end | none |
| Beam trap | FDM, PETG | cap | none |
| Laser monitor cap | FDM, PETG, solid | flat top | none |
| Inlet funnel, for open air | FDM, black TPU, 0.1 mm layers, solid | top | none |
| Hose fitting, for tubing | SLA, black resin | tilted, supports off the inner barb and the cone | from the slicer |
| Pump deck, the lid over both pumps | FDM, PETG, solid | underside, with the pockets | none |
| Pump spacer, between the two pumps | FDM, PETG | rear face, standing | a small one under the front hook |
| Focus wheel | SLA, black resin | flat | none |
| Pump link, from the lower pump to the upper one | SLA, black resin | tilted, supports off the two barbs | from the slicer |
| Inlet nozzle | SLA, black resin | tilted, supports off the tip and O-ring groove | from the slicer |
| Outlet elbow | SLA, black resin | same | from the slicer |
| Air manifold, with the air bottle inside | SLA, black resin | standing, with its open back facing up. The other way round it needs supports inside, where you can't see them | from the slicer |
| Air manifold lid | SLA, black resin | flat | from the slicer |

The nozzle, outlet, pump link and manifold carry air. Resin is airtight and smooth, and it can make the 0.5 mm wall of the tips. Flush their
bores with clean alcohol before curing, or the eight 1 mm holes in the nozzle may block. Tap the hole under the manifold M3. Wash the manifold well
through its open back and cure it. Its four steel tubes and its lid are glued in during assembly.

## Assembly

There are 18 printed parts, plus printed tools. Hardware:

| Item | Count | Where |
| --- | --- | --- |
| M3 x 8 countersunk screw, black, ISO 10642 | 11 | all the screws on the outside: block to base 4, manifold 1, cover 4, hose fitting 2 (never longer ones, because the holes end in a thin floor). Their heads sit 0.2 mm below the surface |
| M3 x 8 socket head screw | 7 | nozzle 2, outlet 2, and 3 for the camera cap while focusing. The blank plugs use the four of nozzle and outlet, and the camera key one of the deck's 10 mm screws |
| M3 x 10 screw | 3 | pump deck. They cut their own thread in the plastic |
| M3 x 16 screw | 4 | mirror cell, to adjust it |
| O-ring, 3 x 2 mm, rubber of 50 to 70 Shore A | 12 | stacks of three round those screws, between the cell and the block |
| M3 x 5 screw | 3 | main board. A peg on the base holds its fourth corner |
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
| Cable tie, 2.5 mm wide | 9 | filters 2, round both pump heads 1 (at least 200 mm long), flow sensor 1, laser cable 1, pump cable 1, switch cables 3 |
| Soft open-cell polyether foam, 10 mm thick, that takes 3 to 4 kPa to press by a quarter | 1 | pads under and over the pumps |
| Closed-cell sponge, 2 mm thick, 4 x 5 mm | 4 | bumpers on the walls beside the pumps, for a drop |
| Blunt steel needle tube | 4 | inside the manifold, see the next table |
| Socket, 3.5 mm, four contacts (Same Sky SJ5-43502PM), with its nut | 1 | T/RH, in the base's left end wall |
| Braided sleeve, 3 mm | 2 | one round the pump cable, one round the front cover switch cable |
| Capacitor, 100 nF, ceramic | 2 | across the two terminals of each pump |
| Rubber foot, 14 mm | 6 | four at the corners, two under the middle. The middle ones take the load if the box is dropped |

Steel tubes. They set how the air divides, so the bore and length matter. Cut off the plastic hub, deburr both ends and check that you can see through:

| Tube | Bore (mm) | Length (mm) | Place in the manifold, seen from its open back |
| --- | --- | --- | --- |
| 21 gauge | 0.514 | 30.0 | low, from the lower filter's room into the air bottle |
| 23 gauge, short | 0.337 | 12.7 | high, from the upper filter's room to the barb that points to the front |
| 23 gauge, long | 0.337 | 32.4 | top, from the upper filter's room to the flow sensor's room |
| 18 gauge | 0.838 | 25.4 | from the flow sensor's room out through the front wall. Its end is open inside the box |

Hoses. Cut them to these lengths:

| Hose | Length (mm) | From | To |
| --- | --- | --- | --- |
| Silicone, 5 mm bore, 8 mm outside | 151 | outlet elbow | lower filter, laser end |
| same | 120 | manifold, wide barb low at the rear | upper filter, laser end |
| same | 2 x 13 | manifold's two long barbs | filters, pump end |
| Silicone with a thin wall, 3 mm bore, 4 mm outside | 2 x 20.1 | manifold's two small barbs at the pumps | front port of the lower pump, rear port of the upper pump |
| same | 2 x 11.6 | pump link | rear port of the lower pump, front port of the upper pump |
| Silicone, 3 mm bore, 5 mm outside | 14 | manifold, barb at the right end | flow sensor, port marked high |
| same | 13.3 | manifold, barb that points to the front | nozzle's side barb |
| same | 6.5 | hose fitting, barb inside | slides over the steel inlet tube |

The thin wall matters at the pumps: a stiffer hose would carry their shaking to the optics.

Cables. The lengths leave about 15 mm to spare:

| Cable | Plug on the main board | Wires | Length (mm) |
| --- | --- | --- | --- |
| Laser, with its temperature sensor | LASER (J6), PH 6-pin | 6 | 80 |
| Both pumps, twisted, in a sleeve | PUMP (J7), PH 3-pin | 3 | 250 |
| Front cover switch | COVER FRONT (J5), PH 2-pin | 2 | 150 |
| Flow sensor | FLOW (J8), PH 4-pin | 4 | 200 |
| Detector board | DETECTOR (J4), PH 5-pin | 5 | 110 |
| Trap switch | TRAP (J11), PH 2-pin | 2 | 130 |
| Rear cover switch | COVER REAR (J10), GH 2-pin | 2 | 130 |
| Laser monitor | MONITOR (J12), GH 3-pin | 2 | 150 |
| Probe socket | T/RH (J9), SH 4-pin, half of a Qwiic cable | 4 | 100 |
| Inlet ground wire, with an M3 ring | under the board screw nearest DETECTOR | 1 | 70 |

Do steps 1 to 6 with no laser connected.

1. Press in the inserts. Tap the three set screw holes on top of the block, the two slanted ones and the two in the sides of the laser sleeve, M3.
   Tap the two slanted holes low on the block's sides M4 for the spring plungers. Smooth all inner edges, so they don't cut the lens tube's O-ring.
   Try the laser sleeve, lens tube and beam trap in the 18.2 mm bore now. They have 0.4 mm of room, so a rough print may need light sanding.
2. Beam trap: paint the metal strip and the cover plate matt black with heat-proof paint. Glue the strip to the back of the trap, then
   slide the glass into its 45 degree slot until it stops, and glue it at both sides. When the glue is hard, glue the trap
   into the block for good and tighten its set screw. Glue the plate into its seat in the cover, and glue the black sponge
   pad to the foot of the post inside the cover. Glue in the monitor photodiode now too (see Laser monitor).
   Close the STATUS window in the cover: stick tape over it from outside, lay the cover on its front and fill the hole with clear epoxy. No laser light should reach that place, and the epoxy also keeps dust and fingers out.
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
6. Base: solder the probe socket to its cable (see Temperature and humidity probe), put it through the left end wall from inside and tighten its nut. Lay the cable along the floor at the front.
   Fit the trap switch and the front cover switch to the front post, and the other cover switch to the rear post, with their cables soldered on. Lower the block straight down and screw it on from below with four countersunk screws. Push the
   clock battery (CR1220, plus side up) into its holder, then slip the main board onto its peg, low at the left end, and fix it with three screws. Clamp the ring of the inlet's ground wire under the board screw nearest DETECTOR. The front cover switch plugs into COVER FRONT (J5) and the rear one into COVER REAR (J10), never the other
   way round. The cables of the trap switch and the front cover switch share a post, so tie each to its own pair of holes in the tab beside the post, one low and one high.
   Put the front cover switch's cable in its own braided sleeve, right from its plug to at least 20 mm past the pump cable, because their plugs are neighbours.
   Tie the rear switch's cable to its post in the same way, and lead it between the cooling plate and the block, never across the slanted screws. Tie the laser cable to the tab on top of the board's frame. The ties keep wires off metal edges and take the pull off the plugs. Turn the head of every tie away from the cover, because at the laser cable there is only about 0.4 mm of room behind the tab. With the plugs
   swapped, one crushed spot in both cables could bypass all three switches.
7. Set all three switches now, before any laser runs. Put a 0.5 mm feeler gauge under the cover. With a meter on each cover switch, slide it up until it
   just clicks, then tighten it. It should open again before the cover has lifted 1 mm. The trap is already glued in, so set its switch by sliding it toward the trap's
   ear until it just clicks, then 0.5 mm further.
8. Do all the light work now: focusing, centring and setting the mirror (see Focusing the laser and Setting the mirror). The pumps, deck and
   manifold cover the four mirror screws later, so set the mirror first. The slanted screws and the focus wheel can still be reached with the cover off.
9. Pumps, on the bench. Solder a 100 nF capacitor and two wires to the terminals of each pump. Twist the wires together, put them in the second braided sleeve and crimp the plug: the lower pump's plus wire to pin 1,
   the upper pump's plus wire to pin 2, both minus wires to pin 3. Both pumps turn the way the maker marks them. Seen from the ports, with the foot down, the air goes in at the right port and comes out at the left one.
   Lay the spacer between the two pump heads, hook it round them and pull one long cable tie round both heads. Join them at the ports with the pump link and its two 11.6 mm hoses.
10. Manifold: glue in the four steel tubes with a little epoxy round each one where it goes through a wall. Keep glue off their ends. Look through each tube when the glue is hard, then glue the lid on all the way round. Close the lower
    of the two small barbs with a finger and pull on the long barb of the lower filter with a syringe and a piece of hose. When you let go, the plunger should spring back slowly. Join the manifold to the pumps with the two 20.1 mm hoses.
    Lay the lower foam pads on the floor, one under the pump head and one under the motor, and glue the four bumpers to the walls. Lower pumps and manifold together straight down, with the spacer's two ears in the guides on the
    walls and the wires at the right end. Fix the manifold with one countersunk screw from below. The pumps must hang only on foam and hoses: push them with a finger, and they should move about 1 mm and come back.
    Lead the pump cable along the floor behind the optics block, then under the block to PUMP, and tie it to the tab above its plug.
    Glue the upper foam pads inside the deck. Pull the flow sensor's cable tie through the deck's slots, slide the deck in from the right over the pumps and screw it down with the three 10 mm screws.
11. Filters: push the two 13 mm hoses all the way onto the manifold's long barbs. Press both filters into the stand from the back, one above the other, and slide the hoses back over their stubs. Hold each filter with a cable tie through its two small holes.
    Then fit the 151 mm and 120 mm hoses as listed above.
12. Tie the flow sensor on the deck, lying on its side with its ports to the left. Join its high port to the manifold with the 14 mm hose. The other port stays open. Fit the 13.3 mm hose to the nozzle, plug in the cables and
    do the leak test again.
13. Check all three switches once more, as in step 7, because work on the pumps and tubes can knock a switch or trap a cable.
14. In a dark room, hold a bright torch against the rim of the printed funnel, at the card slot, with no card in it, at the probe socket and at the STATUS window. If light shines through the plastic, print it again, solid or in a darker plastic. Then lower the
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
2. The lower filter pushes straight onto the manifold. Inside it the air passes the first steel tube and a small bottle of about 12 cm3, which together keep the pumps' pulses away from the laser.
3. Two equal pumps in a row move the air, the lower one first. Each does half of the work.
4. The second pump blows through the manifold and the 120 mm hose into the upper filter, which also pushes straight onto the manifold.
5. This filtered air has two ways out. One steel tube leads to the nozzle's side barb and supplies the sheath flow. The other two lead out of the manifold, and the pressure across the last one tells the flow.

The firmware sets both pumps alike and holds the sample flow at 1 cm3/s, read from the one flow sensor. The sheath flow follows by itself, at about 2 cm3/s, because the narrow steel tubes need about 20 mbar.
Whatever hangs on the inlet adds little to that:

| In front of the inlet | Sample (cm3/s) | Air speed in the laser | Load on each pump, of its all-day limit |
| --- | --- | --- | --- |
| Open air | 1.00 | 2.1 m/s | 71% |
| 10 m of hose, 4.8 mm bore | 1.00 | +0.3% | 72% |
| 5 m of thin hose, 3.2 mm bore | 1.00 | +0.9% | 72% |
| Particle filter, for a zero test | 1.00 | +1.3% | 73% |
| Membrane dryer, 1.2 m | 1.00 | +1.2% | 73% |
| Filter, dryer and 5 m of thin hose | 1.00 | +3.3% | 75% |
| The same, with the filter five times clogged | 1.00 | +8.3% | 81% |

The sizes come from the height of the scatter signal, which hardly depends on the speed. `light/analysis/flow_hold.py` has the sums.

If a needle tube's bore is 3% off, the total flow changes by up to 13%, and the flow sensor can't see that. The length of the scatter signals shows it. Compare it with this table, after the laser is focused and the thickness of the light sheet is known.
If the signals are too short, there is too much sheath flow: fit a longer piece of 23 gauge tube in place of the short one. If they are too long, shorten it.

| Clean air (cm3/s), with 1 cm3/s of sample | Speed at the light (m/s) | Length of the scatter signal for a sheet 37 um thick (us) |
| --- | --- | --- |
| 1.5 | 1.7 | 22 |
| 2.0, the goal | 2.1 | 18 |
| 3.0 | 2.9 | 13 |

The speeds are for particles up to 3 um. For another sheet thickness, divide the thickness in um by the speed in m/s. That gives the length of the scatter signal in us.

There is no outside exhaust. The last steel tube ends inside the box, and the filtered air, about 1 cm3/s, leaves through the slots in the floor.
All hoses are in the 3D model. The two long ones bend no tighter than 12.7 mm, which is the limit in the data sheet of a similar 5 x 8 mm hose.

### Pump mount

The pumps are the only parts that shake, so they touch the box only through soft foam and thin hoses. A cable tie and the printed spacer make one block of the two. In normal use the spacer's
ears hang free in their guides, 1 to 1.5 mm from the plastic. In a drop the guides and the bumpers catch the pumps before they can hit the manifold.
Use open-cell foam. Closed-cell sponge is much stiffer and lets the shaking through.

### Laser monitor

A BPW34 on top of the block watches the laser's brightness, so the readings can be corrected when it drifts. It looks through a 3 mm hole at the weak reflection
from the trap glass. That is still a real beam, so **never run the laser with this hole open or closed by putty**.

Glue the diode into its seat, face down, before the laser is ever connected. Its body is clear, so red light passes round the chip. When the glue is hard, fill the printed cap with black silicone and press it over the diode, so that at least 1 mm of silicone
covers its back and 3 mm every edge. The cap also holds the cable, a JST GH lead with a 3-pin plug (GHR-03V-S), which runs under the block to MONITOR (J12). Wire the diode's cathode to pin 1 and its anode to pin 3.
Press the cable into the two clips on the floor.

![The second photodiode sits over the black glass and sees its weak reflection](../images/second-photodiode.png)

### Leak test

The flow meter also counts any air that leaks in through the light chamber, so test it before trusting a count. Do it with the cover off, so that the
switches keep the laser off, and send no laser command. Stick a piece of tape over the end of the steel tube and run the pump. The flow
should read close to zero. Below 0.02 cm3/s is good. If not, wipe soapy water round the seals one at a time and watch the reading.

Then do a zero test with everything closed: put a particle filter in front of the inlet. The count should fall to almost nothing within a minute. If it doesn't, room air leaks into the sample.

### Focusing the laser

The lens is turned through a slot in the top of the block, with the laser left in place. **Only ever turn it with USB unplugged.**

1. Take the mirror cell off, with its O-rings, and take out the sponge rings. Before you fit the camera cap, look into its round seat: the glass must be there, whole, and glued all round, or the beam destroys the camera. Fit the camera cap, with its camera, by three M3 x 8 screws and the camera key by one M3 x 10 screw, taken from the pump deck (see Camera cap). Screws for it may be 12 mm long at most, because the holes behind it are 8 mm deep, so the cell's 16 mm screws are too long. Take out the nozzle and the outlet and fit the two blank plugs with their screws. Close the cover, plug in and take a picture with the laser at 71 mA or less.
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

Screw 3 is the fixed corner. It only turns together with the other three, and only before the pumps go in.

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

`tools/` has the depth gauge, a camera cap with its key, a blank plug (print two), an alignment plug and an adapter for a stand-in laser, as STL, STEP and source.
The adapter holds a 7 x 21 mm class 2 laser in the 12 mm sleeve. Print it in black PETG, front down, 0.2 mm layers, 5 walls, no supports.

### Camera cap

The camera cap replaces the mirror cell, and the blank plugs replace the nozzle and outlet, so a small camera can look at the light sheet with the light path closed. Its chip sits where the filter glass puts the focus, 0.95 mm behind the jet.

![The camera cap taken apart: filter glass, camera, key and blank plugs around the optics block](../images/focusing-camera.png)

1. The cap is drawn for the Arducam B0066-02 with its lens taken out. The height of the lens holder is not in the maker's data. Measure the camera's width, the distance from the rim to the chip and from the chip to the back of the camera, and set
   `head_size`, `chip_depth` and `behind_chip` in `camera_cap.part.txt` and `camera_key.part.txt` before printing. Print cap, key and plugs in black PETG, solid, 5 walls, with the outer flat side down.
   The key grips the narrow part of the cable, which must reach at least 11 mm past the camera.
2. The direct beam can destroy a camera, so glue a second 12.5 mm trap glass (Edmund 16-657) into the round seat with black silicone all round. It passes 0.02 to 0.06% of this red light, more than the 0.01% on its label, which is for green. So start with the shortest exposure.
3. Slide the camera into the slot from outside, chip toward the glass, until it stops. The cable stays outside.
4. Glue an 8 x 8 mm piece of soft black foam, 1 mm thick, to the end of the key. Slip the cable sideways into the key's slit, then push the key in behind the camera. The foam holds the camera's rim against its ledge.
5. Screw the cap to the block with three screws. The fourth, 10 mm long, goes through the key and the cap. Close the slit round the cable with black putty.
6. The outlet's screw holes sit 2 mm further back than the nozzle's. The blank plug has long holes, so it fits both.

The cap fits with the instrument's cover closed, and the cable can leave through the inlet opening. Never hold the cover switches down to use it.

Before any step with the laser on, work through the [laser safety checklist](../../SAFETY.md).

## Keeping particles

The air goes in through a small funnel, almost level with the top of the box, and then down a short steel tube with a
1.75 mm bore. Clean air squeezes it to about 0.8 mm inside a smooth cone, so particles should never reach a narrow wall.

Why a funnel: air is drawn in at only 0.42 m/s. Wind carries large particles straight past a tube that sticks up, because
they are too heavy to turn into it. Along the surface of the box the air is slower, so they can follow the turn.
Share of each size that gets in, by calculation:

| Size (um) | Still air | Wind 0.5 m/s | 1 m/s | 2 m/s | 2 m/s, upright tube |
| --- | --- | --- | --- | --- | --- |
| 1 | 97% | 94% | 87% | 70% | 47% |
| 3 | 97% | 95% | 87% | 62% | 23% |
| 5 | 97% | 95% | 86% | 47% | 4% |
| 10 | 98% | 94% | 77% | 12% | 0% |

These numbers are for smooth wind along a flat top. On the real box the wind lifts off at the front edge and swirls over the inlet,
so choose a sheltered place. In a wind of 2 m/s every size is undercounted, the large particles most.

- Rain falls straight into the funnel, so use the instrument under a roof or in a sheltered place.
- Use 1/8 inch stainless tube with a 0.069 inch (1.75 mm) bore, as sold in hardware shops. Cut it square, deburr it, and wire it to circuit ground.
  Don't use a wider bore with the funnel, because it lets more laser light out.
- Keep the inlet facing up. In a level 3.2 mm tube, 10 cm loses about 9% at 3 um, 23% at 5 um and 74% at 10 um.

### Power, status light and memory card

<img src="../images/openopc-light-ports.png" width="480" alt="The left wall with the USB-C opening, the slot for the memory card and the socket for the temperature and humidity probe, and the status light on the front">

- Power: 5 V on the USB-C port at the left end, from a charger or power bank rated for 3 A.
- Power bank: Light draws about 0.5 A while it measures and less than 0.1 A when idle. Some power banks switch themselves off at such a small current,
  so pick one with a low-current mode. A 10 Ah bank lasts about 12 hours.
- Status light: the small window marked STATUS at the left of the front. Steady blue means that Light is measuring. Blinking yellow means a fault, or that results are not being saved.
  It says nothing about the laser. Treat the laser as on whenever USB is plugged in.
- Memory card: micro-SD. Push it into the slot with a fingernail until it clicks. Push it again and it springs out by 3.4 mm.
- Take the card out, or leave it clicked in, before you lift the cover. A card that has sprung out half way holds the cover down and could break its socket.
- The clock battery is a CR1220 coin cell on the main board. To change it, unplug USB, open the cover and take the board out.

### Temperature and humidity probe

The inside of the box is warmer than the air you measure, so the probe hangs outside. It plugs into the socket marked T/RH on the left end. Air pressure is measured on the main board.

The probe is an SHT30 in a mesh cap on a 1 m cable (Adafruit 4099). Solder a four-contact 3.5 mm plug to it, and one half of a 100 mm Qwiic cable to the socket inside:

| Contact of the plug | Signal | Pin of T/RH (J9) | Qwiic wire |
| --- | --- | --- | --- |
| Tip | supply, 3.3 V | 2 | red |
| First ring | SDA | 3 | blue |
| Second ring | SCL | 4 | yellow |
| Sleeve | ground | 1 | black |

Hang the probe in the shade, at least 20 cm from the box. Light also counts without it, and then leaves the two values empty.

### Connecting a hose

![The funnel and the hose fitting, from outside and cut through the middle](../images/openopc-light-inlets.png)

The funnel and the hose fitting swap from outside, with the cover on.

1. Unplug USB. The open hole is 16 mm wide, and a screw that falls through it could touch the electronics.
   If one does fall in, leave USB unplugged, open the cover and take it out.
2. Lift the funnel out with a fingernail in the hollow behind it.
3. Push the fitting down over the steel tube, with its soft sleeve inside, and hold it with two black M3 x 8 countersunk screws. Never use longer ones.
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
- A filter, a dryer or both can go in the hose. Together with 5 m of thin hose they change the air speed in the laser by about 3%. Stay below 10 mbar in all, because beyond that the pumps pass their all-day limit.
- For a zero test, put a particle filter on the end of the hose. The count should fall to almost nothing.
- A slammed door or a squeeze of the hose spoils less than a tenth of a second of data, by calculation.
- For large particles keep the hose short and upright. The flow holds with a long hose too, but at 1 cm3/s large particles have time to settle in it. For a long line, pull more air through it with a separate pump and sample from a tee.

Share lost, by calculation (`light/analysis/particle_loss.py`):

| Size (um) | In the fitting and steel tube | In each 10 cm of level hose, 4.8 mm bore |
| --- | --- | --- |
| 0.3 | 0.1% | 0.2% |
| 1 | under 0.1% | 2% |
| 3 | 0.2% | 13% |
| 5 | 0.5% | 33% |
| 10 | 1 to 3% | 95% |

## Design checks

These were calculated, or done in the 3D model.

| Check | Result | Script or source |
| --- | --- | --- |
| Parts overlap at the drawn position | Passed. None, with all hoses, cables and screws in place | |
| Mirror screws, one turn in and out, 13 settings | Passed. Nearest part 0.18 mm away, screws 0.27 mm clear of their holes | `tools/mirror_motion.py` |
| Focus wheel, one turn each way | Passed. The key swings 38 degrees and needs 30 | `tools/focus_motion.py` |
| Laser safety, on paper | Passed for this housing, with the funnel and with the hose fitting. By calculation less than 1 uW comes out anywhere except up the air inlet. Nothing came out of the card slot or the USB opening | [safety checklist](../../SAFETY.md) |
| Laser tilted 1 degree in 8 directions | Passed. Nearest part 0.16 mm away | `tools/laser_aim_motion.py` |
| Can the screws make up for printing errors? | 94.5% of 2000 calculated builds stay within the tested travel. The others need the mirror centred again | `light/analysis/alignment_budget.py` |
| Put together in the order above, 37 steps, or 38 with the hose fitting | Passed. Every part has a clear path. Only the funnel's soft lip has to bend, by 0.3 mm. A straight key reaches every screw at its step | `tools/assembly_test.py`, and `checks/mechanical.py light` and `light_hose` |
| Sizes off by up to 0.2 mm for printed and 0.1 mm for bought parts | 26 of 2706 close pairs could touch, and the same number with the hose fitting. Most rest on each other anyway. The sleeve, lens tube, laser, trap glass and the steel tubes in the manifold could get tight, so try them early and sand if needed | `tools/tolerance_test.py` |
| Openings in the air path wider than 0.2 mm | Passed. None in the light chamber, manifold, filters, pump or hoses | 3D air calculation |
| Flow with a hose, filter and dryer in front | Passed. The sample stays at 1 cm3/s and the air speed changes by 3% | `light/analysis/flow_hold.py` |
| Pressure the pumps must make | Passed. 19 mbar each at 40% of full speed, and the limit for all day is 25 mbar | same |
| Pump pulses | Passed. If both pumps' flow swings by 10% in step, the air at the light swings by at most 9.8% at 5 to 30 pulses a second, and 4.2% above that. The limit used is 10% | same |
| Printing without supports | Passed for the parts printed from filament | |
| Dropped flat from 10 cm, on any side | Passed. The parts that hold the pumps are loaded most: 10.9 MPa in the base when the box lands on its front, and 10.9 MPa in the pump deck when it lands upside down. The limit used is 12.5, half of what the plastic should hold, so print the deck solid | `tools/pump_mount_drop.py`, `checks/mechanical.py light` |
| Cover pressed with a thumb | Passed. The front wall bends 1.3 mm | |
| Cover lifted 110 mm in steps, with a memory card left in | Passed. It touches nothing. Its switches open after about 0.5 mm, while it still overlaps the base by 6.5 mm | |
| Plugs pulled with the cover off | Passed, with at least 3.7 mm of room. Cut the laser cable's tie before pulling its plug | |
| O-rings squeezed when parts sit to one side and holes are printed 0.1 mm too large | Passed. Every ring is still squeezed by at least 9% | `tools/parts_loads.py` |
| Springs, hose bends, barbs, posts, tabs, screw seats in the floor and the funnel's snap lip | Passed. The funnel goes in with about 28 N, a firm thumb. A 10 cm drop can still make the laser jump off its aiming screws and back, so check its aim after a drop | same |
| Pull on the hose: 50 N up, or 30 N sideways | Passed for a normal print. The fitting could take 2.4 times as much and moves at most 0.7 mm. A badly printed cover could crack at these sideways loads, so don't carry the box by its hose | [pull_test.txt](tools/results/pull_test.txt) |
| Light coming up the air inlet | Up to 0.6 mW with the funnel, with the hose fitting and no hose, or with neither, in the worst fault. The limit for a blink is 1 mW | `light/analysis/inlet_light.py` |
| Air drawn in from wind | On a flat top with the funnel, it takes in 87%, 87%, 86% and 77% of 1, 3, 5 and 10 um particles at 1 m/s, and 70%, 62%, 47% and 12% at 2 m/s. | 3D air calculation |
| Black glass in the beam trap | Passed. At most 0.03 mW of a 120 mW beam gets through. The plastic round the glass reaches about 48 C in a 25 C room, and 61 C with the pump at full load and the worst board fault. PETG starts to soften near 70 C, so with both of those at once the warmest room is about 34 C | `light/analysis/trap_heat.py` |
| Light from the mirror that reaches the photodiode | 84% when aligned. The nozzles block the rest | `light/analysis/nozzle_shadow.py` |

## Main board

The housing is drawn for main board r9, 82 x 48 mm, which stands beside the laser. Boards r5 and r6 don't fit: their USB-C port sits lower and they have no memory card or status light.
Trim the solder joints on the back of the board, because the housing's frame is only about 0.6 mm from the header pins.

## What sets the size

The box is 176.5 x 88 x 86 mm without its feet and inlet.

- Length: the light path. The 50 mm lens and the laser behind it take most of it.
- Height: the inlet nozzle above the light and the outlet below it. Shortening the nozzle would lose more particles.
- Depth: the optics block, with the main board in front of it and the pumps, manifold and filters behind.

## Estimates behind the design

`light/analysis/housing_checks.py` has the sums. They are rough, to show which problems are large.

- **Pumps:** each works against about 19 mbar, and the limit for long running is 25. If the instrument's own filters get twice as tight, it is 22 mbar with the worst sampling line. They run at about 40% of full speed.
- **If one pump stops:** the other can still hold 98% of the flow, but at 42 mbar, above its limit. Use that to finish a measurement, then replace the pump.
- **Pump pulses:** the first steel tube and the 12 cm3 bottle between the lower filter and the pumps smooth them. A bottle on the outlet side would make things worse.
- **Leaks:** a 0.1 mm gap round the lens could let in as much air as the whole sample. The silicone ring and O-ring are there to stop that.
- **Heat:** the box air should run about 7 K above the room, and the laser about 6 K above that with its cooling plate (16 K without). In the worst case, with 4 W in the
  box and a power-hungry diode, it could reach 23 K above the room. The diode's limit is 75 C, and the firmware should turn it off at 60 C. So in that worst case the laser would
  switch off in a room warmer than about 37 C. In normal use the limit is a room of about 47 C.
- **Warming:** the light moves less than 0.1 mm at the jet.
- **Stray light:** a narrow throat hides the edges of the beam holes from the photodiode, and by ray trace costs no signal. Three slits after the lens stop most of the light the
  lens scatters. The beam should pass them almost untouched. The lens leans 1.5 degrees, so its reflection should come back slightly to one side of the laser diode. Light that goes straight back into the diode can make it flicker.
- **Mirror:** 0.2 mm off to one side should cost about 4% of the light, 0.3 mm about 18% and 0.5 mm more than half.

Keep the pump wires twisted, in their sleeve, and at least 20 mm from the detector cable.

## Safety

The laser is class 3B. The housing and cover switches are meant to keep the light inside. Work through the
[laser safety checklist](../../SAFETY.md) before the laser is connected.

Two cover switches, one at the front right and one at the rear left, are meant to turn the laser off, wired in series in its enable line, so that one stuck
switch does not leave it on with the cover off. The Omron D2F-L lever can trip anywhere in a 3 mm range, so each switch must be set by hand (steps 7 and 13).

A third switch is meant to keep the laser off unless the beam trap is fully in. It senses the trap, not the glass inside it. The trap is meant to be glued in
for good, and a metal plate on the cover is a second stop.

To leave out the second switch, remove the lines named `second_` in `base.part.txt`, `cover.part.txt` and
`main.asm.txt`, and fit the 0 ohm bridge across its connector on the main board.
