# Building OpenOPC Trio

- `openopc_trio.step`: the whole assembly, 374 bodies, with the boards as exported from KiCad
- `source/`: the editable source, in Partdown, the text format of Claude's 3D Builds page. `main.asm.txt` holds the assembly
- `tools/`: the camera holder, the gauge pins and the switch gauge, the camera program, and the scripts that test the drawing.
  See [Testing the drawing](#testing-the-drawing)

Coordinates: the origin is where the jet crosses the red sheet. The lasers sit at -X, the screen at -Y (front), the main board at +Y, the
battery and the connector panel at the -X end. Air flows down, -Z.

The steps below follow the order that was tested on the drawing: 164 steps, none blocked, and a driver reaches every one of the 101 screws.
Calibration is part of the build. Its four stages are described in [calibration.md](../calibration.md), and the steps here say when each one is due.

## Rules for the lasers

The three lasers are class 3B. The housing is meant to enclose them completely. Read the [laser safety checklist](../../SAFETY.md) first.

- A laser runs only with the cover closed. Two cover switches in series cut the laser supply, and the cover cannot be lifted while the key plug is in.
- Before you lift the cover: wait until the amber laser lamps are dark, pull the key, and see the green power lamp go dark. If it stays lit with the key out, do not open: pull the supply plug and the battery plug and find the fault.
- Never hold a cover switch down, never bridge one, and never look inside with the key in.
- Never run a laser with the beam trap, a detector, a light seal, one of the two M6 side plugs or the base vent missing, or with the nozzle seat open.
  The seat holds the nozzle or a gauge pin, on its O-ring and with at least two screws.
- The focus slots are closed with black foil tape, except during stage 1 of the calibration with the camera holder in place.
- The cover must be aluminium. A printed cover is not a laser enclosure and does not carry the heat.
- Pull the key before you take off the rain hat or a hose at the inlet. Put nothing into the inlet and do not look into it.
- Eyewear: OD 5 or more at 400 to 410 and 515 to 525 nm, and OD 3 or more at 650 to 665 nm, marked on the frame or lens. Wear it whenever a laser can run and the search for light leaks in section 8 is not done.

## Making the parts

| Part | How |
| --- | --- |
| Base, cover, battery door, core block, laser arm, rear plate, monitor frame, needle holder, violet lens tube and cap, pump cradle and stop | milled from 6061-T6, black anodised. The base is 4 mm thick |
| Nozzle | turned and ground from 304 stainless. Bore 0.45 mm, round. Funnel and bore are ground in one setting, concentric within 0.01 mm: the funnel centres the sample needle (section 6) |
| Three pivot rings | turned from PEEK, with a spherical outside |
| Service frame (battery box and cooling channel), fan lid, card holder, card door, hood lid, probe rain cap | printed in black ASA |
| Top tray, connector panel, screen panel, screen clamp, inlet collar, rain hat, filter rest | printed in black PETG |
| Three focus rings | printed in black resin |
| Liner of the probe slot | printed in TPU 95A |
| Four spacer rings | sawn from brass tube, blackened inside |
| Heat plate of the power board | cut and bent from 1.6 mm 5052 sheet |
| Trap tube | cut from 304 tube |
| Tools: camera holder, press frame, switch gauge | printed, see `tools/` |
| Tools: five gauge pins | turned and ground from 304 stainless, see `tools/gauge_pins/` |

Holes in the printed parts are drawn at their finished size: the makers' mounting holes for sockets, lamps, buttons and fan, and clearance holes for
screws. A printed hole comes out up to 0.2 mm small on each side, so ream or drill each one to the drawn size, and trim the screen window to its recess.

Measure before the parts are machined: the battery pack (its data sheet allows ±4 mm, the box inside is 75 x 39 x 71.5 mm), the ports of the pump, and how deep
the diodes sit in their holders. The drawing assumes the nominal values.

The gauge pins set the height of the sheets, so three of their dimensions matter: the length from the seat to the tip (nozzle length +0.10, +0.30,
+0.50 mm for the height pins), the flatness of the tip, and the fit in the seat. Have these ground, not turned, and measured.

## Screws

All outside screws are black countersunk M3 (ISO 10642) and sit flush. Put thread sealant on the screws that pass through the base.

| Where | Screw |
| --- | --- |
| Cover, from below | 4 x M3 x 10 countersunk |
| Service frame, connector panel, screen panel, card holder, filter rest, cradle and stop, from below | 18 x M3 x 8 countersunk |
| Rear plate, from below | 2 x M3 x 8 and 3 x M3 x 6 countersunk |
| Pump clip, from below | 1 x M3 x 10 countersunk |
| Battery door | 2 x M3 x 12 and 1 x M3 x 10 countersunk |
| Card door | 1 x M3 x 6 countersunk |
| Core onto its three posts, from below | 3 x M4 x 20 cap screws |
| Laser arm to block, nozzle | 4 x M3 x 10, 4 x M3 x 8 |
| Heat sink, fan lid, main board | 4 + 2 + 4 x M3 x 6 |
| Top tray, cap of the violet lens tube, flow sensor | 4 x M2.5 x 5, 4 x M2.5 x 8, 2 x M2.5 x 14 |
| Detector boards, power board, hood lid | 10 x M2 x 6 and 2 x M2 x 5 (violet), 4 x M2 x 6, 2 x M2 x 6 |
| Monitor, screen clamp, card board, cover switches | 2 x M2 x 10, 2 x M2 x 8, 3 x M2 x 4, 4 x M2 x 12 with nuts |
| Aim screws, screws behind the springs | 6 x M3 x 5 set screws with nylon tips, 3 x M3 x 3 set screws |

## 1. Laser arm

1. Glue the four first-surface mirrors into their slots, the coated face against the front wall of each slot.
2. Glue in the width lens, the spacer ring and the sheet lens. Seal the sheet lens all round with UV adhesive: it closes the measuring chamber.
3. Close the two drilled side holes with the black M6 set screws.
4. Press each diode into its brass holder. Glue a focus ring on each lens cell and turn the cell into the holder.
   Coat the lens thread with a removable thread-locking coating (Vibra-Tite VC-3) and let it dry first, so that the focus holds without a lock nut.
5. Push a PEEK pivot ring onto the front of each holder and pack heat putty around the holder behind it. The holders must **not** touch the arm:
   the cans of the diodes are at different potentials, and the green one is at plus.
6. Slide the three holders in from the left end. From below add the nylon ball, the spring and the M3 x 3 set screw behind each. From above add
   the two M3 x 5 aim screws with nylon tips, also coated with VC-3. Turn them in until the holder sits in the middle of its bore.
7. Check with a meter that no holder is connected to the arm.
8. Screw the heat sink under the plate of the arm with heat paste, four M3 x 6 from below.

## 2. Top tray and cover switches

1. Mount cover switch A and B on the tray with their M2 x 12 screws and nuts, loosely. Wire each switch at COM (outer lug) and the **middle** lug (NO).
   The third lug stays empty.
2. Set each switch with the printed gauge (`tools/switch_gauge.stl`, printed lying on its side). Stand the gauge on the tray sheet beside the switch, with its lip
   over the lever. At switch A it stands 5 mm clear of the tray screw. With **SHUT** at the bottom, a meter across the switch must show contact.
   Turn the gauge over so that **OPEN** is at the bottom: the contact must be open. The two ends differ by 1.0 mm. Slide the switch until both hold, then tighten.
3. Each switch cable goes in its own sleeve.

## 3. Box

1. **Service frame.** Glue the dust screen over the mouth of the cooling channel, from below. Lay the heat plate of the power board on its four bosses and glue the pin
   fins under its foot with heat-conducting adhesive, so that they hang in the channel.
2. **Connector panel.** Fit the power socket, the key socket (from behind), the USB-C socket with its gasket, the probe socket with its foam ring, and the three
   lamps: two amber laser lamps, each with 100 Ω in its plus lead, and the green power lamp. Glue the lamps in with black epoxy.
3. Slide the connector panel onto the service frame from the front, on the bench. The two hook into each other. Lower both onto the base and fix them from below:
   three screws for the panel, six for the frame.
4. Fan into the channel, its arrow towards the back wall. Fan lid, two screws.
5. Power board with its 0.5 mm heat pad onto the heat plate, four M2 x 6. Two of them need a ball-end driver.
6. Pump cradle and stop with their soft pads, three screws from below. Lay the pump in, with the vacuum port away from the laser arm. Clip, rubber washer and nut,
   one screw from below, and a cable tie around pump and cradle.
7. Filter rest, two screws from below. Snap the jet filter into it.
8. **Screen panel.** Measure the bar and the flat cable of the front light on the screen in hand first: the maker's drawing of this type is preliminary. Glue the
   window into the panel all round. Stick the screen board to the back of the screen, beside the bar of the front light. Push the screen's flat cable into J2. Fold the
   flat cable of the front light twice in the slot under the glass: down by 2 mm, along the lower edge to J3, and up into J3, which opens downwards. Clamp the board with
   the bar and two M2 x 8, fit the three
   buttons, and stick the antenna to the back of the panel. Lower the panel onto the base, two screws from below.
9. **Card holder.** Card and radio board, three M2 x 4. Hood lid, two M2 x 6. Holder onto the base, two screws from below.
10. **Rear plate.** Trim the pins on the back of the main board to under 1.5 mm. Stick the 2.5 mm gap filler on the plate behind the laser drivers and the processor,
    and screw the board on with four M3 x 6. Hold the plate 40 mm above its place behind the fan, plug in the cables already in the box (section 7), then lower
    it. Five screws from below.
11. Screw the vent into the base and stick on the five feet.

## 4. Aiming core with the camera holder

The camera holder takes the place of the optics block for stage 1 of the calibration. It has the outline of the block, so it goes into the finished
box the same way.

![The camera holder in place of the optics block, with the cover left out](../images/camera-holder.png)

**Make the holder.** Print `tools/camera_holder/camera_holder.stl` in black, front face down, and `press_frame.stl`. Saw the back plate, 40 x 33.5 mm, from 2 mm
aluminium. Melt in the brass inserts.

1. Unscrew the lens of the camera (Waveshare OV9281 USB camera, monochrome, 3 µm pixels). The bare sensor looks at the beams.
2. Glue two absorptive filters (Edmund 36-272, OD 4, 12.5 mm) into the front bore, one behind the other, with black silicone all round.
3. Camera, press frame with a dot of soft foam on each leg, back plate, four screws. **Never use the holder without both filters and the back plate.** The plate
   stops a beam if a filter breaks.
4. The holder has its own plug wire, tied to its rib. It replaces the wire bridge in J4, and it is too short to reach J4 unless the holder is screwed in.

**Assemble the core.**

1. On the bench: laser arm onto the camera holder, four M3 x 10 with a ball-end driver, which leans by 10 to 20°. With the core in the box these four
   screws are not reachable, so arm and block, or arm and holder, are always joined on the bench.
2. Top tray onto the arm, four M2.5 x 5.
3. Lower the core onto its three posts. The heat sink goes into the cooling channel. Three M4 x 20 from below.
4. Plug switch A into J3 and switch B into J6. J5 gets its wire bridge, J4 the plug wire of the holder. Lead the camera cable out through the inlet hole of
   the cover and close the hole around it with black putty.

**Before any laser is plugged in.**

1. Put a 10 Ω, 1 W resistor in place of each laser and do steps 1 to 8 of the [checks on a new board](../firmware/control/README.md#checks-on-a-new-board).
   They include the cover switches, the cut-off, the watchdog, and the test with the cover off.
2. Lay the cover on two strips 1 mm thick: no current may flow in any resistor. Take the strips out: the currents return after a press of button 1.
3. Pull the key: the green lamp must go dark.
4. Only then plug the three lasers into J71, J81 and J91, each cable in its own braided sleeve. The pin order and the polarity test are in the
   [electronics README](../electronics/README.md).

**Stage 1.** Take the three `FULL` jumpers off. Before the first picture, search for light leaks with the holder in place, as in section 8. Then focus and
coarse-aim the three lasers: [calibration, stage 1](../calibration.md#stage-1-focus-and-coarse-aim-with-the-camera). The clean-air filter, its coil and
the flow sensor are not on the tray yet: they would cover the focus slots.

## 5. Optics block in place of the camera holder

**Build the optics block** on the bench:

1. Lower the trap tube with its silicon chip in from above. Stick the white PTFE patch in place, fit the monitor frame and the monitor board with two M2 x 10, and the
   outlet tube from below. Close both with a bead of black silicone.
2. For each of the five photodiode channels (forward ring, 45°, 90°, 135°, out of plane): UV adhesive on the seat, front lens, spacer, rear lens, tube, silicone
   washer, detector board, two M2 x 6.
3. Violet channel: wide lens glued into its tube, then ring, BG25 filter, two more rings and the second lens, pressed home by the O-ring. Epoxy the tube into the block.
   Cap with four M2.5 x 8, then the avalanche photodiode board on four M2 washers (0.3 mm) under each of its two M2 x 5 screws. The washers set the focus: two to six fit, and each moves the chip by 0.3 mm. With two or three washers, use M2 x 4 screws, because longer ones reach the lens tube.

**Exchange.** Key out, green lamp dark, supply plug out, battery unplugged. The battery goes back in last. Take the plug wire of the holder out of J4. Unplug the lasers and switches at the main board, take the core out (three
screws from below), and the camera holder off the arm. The top tray stays on: the ball-end driver reaches all four screws past it. Put the
15 x 1.5 mm O-ring between arm and block and join them with the four M3 x 10. Close the three focus slots with black foil tape. Core back onto its
posts, cables back in. Measure each cover switch plug with a meter before it goes in: open with the lever free, closed with the lever pressed by hand.
Plug in the six detector cables, the 184 V lead in its silicone sleeve, and the monitor cable. The wire bridge goes back into J4 only now, with the
complete optics block and its beam trap on the arm. Fit the three `FULL` jumpers.

**Stage 2.** With a gauge pin in the nozzle seat, on the nozzle's O-ring (13.4 x 1.3 mm) and held by two M3 x 8, set the height and the centring of each
sheet: [calibration, stage 2](../calibration.md#stage-2-height-and-centring-with-gauge-pins). Nothing lies above the seat at this stage, so a pin lifts
straight out and the next one drops in.

## 6. Flow path

Sample air enters through the needle on the axis of the nozzle. Filtered sheath air enters the nozzle from the side and surrounds it. The jet crosses the
sheets and leaves through the outlet to the jet filter and the pump. The pump's exhaust passes the clean-air filter and returns as sheath air. Two
capillaries fix the split: 0.51 mm bore, 12.5 mm long, in the clean-air barb, and 0.34 mm bore, 19 mm long, in the outgoing air. The sample flow is the difference, and it is
measured as the pressure drop along the PTFE flow tube (2.4 mm bore, 509 mm) by the differential pressure sensor.

The needle must be within 0.05 mm of the nozzle axis. With the needle 0.05 mm off, the sample stream crosses the sheets up to 38 µm from their middle and
the time of flight of equal particles spreads by 0.29%; at 0.10 mm it is 74 µm and 0.41% (flow simulation). The fits do not hold this: the holder has 0.05 mm of radial
play in the nozzle and the needle 0.036 mm in the holder, which allows 0.17 mm at the tip. So the needle is centred with a pin gauge while the
epoxy cures. A hardened pin through the needle rests with the edge of its end in the funnel of the nozzle. A cylinder in a cone centres itself, and
the needle follows the pin within the clearance of its bore. This leaves the bore of the needle within 0.038 mm of the axis with every error at its
limit, and within 0.01 mm typically (`tools/needle_centring.py`).

1. Nozzle assembly, on the bench, with six pin gauges (class ZZ minus, 0.060 to 0.065 in, 2 in long):
   1. Deburr both ends of the needle. Try the pins in it and keep the largest one that slides through under its own weight.
   2. Fold a flag of tape round the needle, its lower edge 20.0 mm below the upper end. The flag lies across the upper face of the holder and sets
      the height of the needle: the tip ends 4.7 mm above the exit of the nozzle.
   3. Hold the nozzle by its flange, exit down, with the tip free. It never rests on its tip.
   4. Slide the needle into the holder up to the flag and seat the holder dry in the nozzle, flange on the end face. With a toothpick, put a small
      ring of slow epoxy round the needle on the floor of the holder's pocket, on both sides of the flag.
   5. Lower the chosen pin through the needle into the funnel. Press it down lightly with the next smaller pin and turn the holder a few degrees
      back and forth until the pin has settled. Its end then lies about 7.7 mm below the upper end of the needle. Take the second pin away.
   6. Run a bead of epoxy round the seam between the flange and the nozzle. Let it cure in this position, with the pin in place.
   7. Turn the nozzle over and let the pin slide out. Take off the flag and glue the outer inlet tube into the pocket.
2. Nozzle assembly with its O-ring in place of the gauge pin, four M3 x 8.
3. Clean-air filter into its clips on the tray, with the flow tube coiled beside it. Flow sensor on its wall of the tray, two M2.5 x 14, turned with the long leg of a 2 mm ball-end key leaning by 20°. A longer driver meets the optics block.
4. Hoses (silicone, 4 x 8 mm): chamber outlet to jet filter, jet filter to pump, pump to clean-air filter, clean-air filter to tee. From the tee, 3 x 6 mm
   hose to the clean-air barb of the nozzle. Pressure tubes (2 x 4 mm): nozzle to flow sensor, nozzle to board, chamber to board.

## 7. Cables

Wiring, plug numbers and pin orders are in the [electronics README](../electronics/README.md). The routes in the drawing keep these rules, and the test of the
drawing counts cables as parts:

| Cable | Rule |
| --- | --- |
| Three laser cables | each in its own braided sleeve |
| Two cover switch cables | each in its own sleeve. The cable of switch B is tied to the top tray on both sides of switch A, so that it can't slip under the tab of the cover |
| Battery leads with the thermistor wires | in their own braided sleeve, through the rubber grommet of the battery box, 5 mm from other cables where there is room |
| Supply wires, socket to power board and power board to main board | each in its own braided sleeve |
| Key wires | in their own sleeve |
| 184 V lead of the avalanche photodiode | in a silicone sleeve rated for 600 V, 3 mm from the monitor cable |
| All cables | clear of the six key ways above the aim screws and of the space above the three focus slots. Tie them as drawn |

Tape a 10 kΩ thermistor to the battery pack and plug it into J2 of the power board. Without it the pack is not charged.

## 8. Closing up and first light

1. Press the 2 mm silicone foam cord into the groove of the base, and the foam seals onto both doors, the connector panel and the screen panel.
2. Cover straight down, four M3 x 10 from below. The inlet collar with its O-ring (6.3 x 1.8 mm) slides over the inlet tube.
3. Battery in through its door opening. Door onto its two hooks: hold it 2.3 mm high, push it in, let it down, three screws.
4. Card door: hook in at the top, push up, one screw. Rain hat onto the inlet tube. Probe into its socket on top. Key in.
5. **Light leaks.** In a dark room, at low laser current, go along every joint, both doors, the screen window, the grilles, the vent and the inlet with a bare
   BPW34 photodiode on a microammeter. Switch the front light of the screen off first, or the photodiode reads it at the window. Limit for violet: 0.15 µA. Repeat with red at 100 mA. If a reading is higher, pull the key and find the gap.
6. **Flow leaks.** Close the inlet with a finger cot and run the pump with the lasers off. The sample flow must read under 0.02 cm³/s. The chamber runs below ambient
   pressure, so a small leak dilutes the sample. Never put a finger on the needle.
7. **First run at full current,** once per instrument, with a computer: step 9 of the [checks on a new board](../firmware/control/README.md#checks-on-a-new-board).
8. **Stages 3 and 4** of the calibration: [flow check and PSL spheres](../calibration.md#stage-3-flow).

Once a year, and after any work on the cover switches: take the cover off once, put the key in, and confirm that no laser current flows (step 8 of the checks).

## 9. Camera holder into a finished instrument

Stage 1 is repeated after a laser diode or a lens of the laser arm has been replaced. The camera holder then takes the place of the optics block again.
Seven pieces come out, held by 17 screws. The top tray, the cover switches, their cables and all cable ties stay where they are, and no hose joint is added
or cut. `tools/camera_swap.py` checks on the drawing that each piece is free to leave and that a driver reaches each screw.

1. Pull the key, wait until the green lamp is dark, then pull the supply plug. Battery door off (three screws, lift it 2.3 mm, pull it out) and unplug the
   battery at once: its leads are live up to the key switch. Card door off (one screw).
2. Turn the instrument over onto a soft pad. Take out the four cover screws and the three M4 x 20 of the core. Turn it back. Rain hat and air probe off,
   cover straight up.
3. Lift the clean-air filter out of its clips, with the flow tube wound round it, and pull the pump hose off it. Pull the plug of the flow sensor, turn its
   two screws out of the wall (3 mm of thread) and lift the sensor out with them. Filter and sensor stay on their tubes. They hang on the nozzle and leave with the optics block in step 6.
4. At the main board, pull the three laser plugs (J71, J81, J91), the switch plugs (J3, J6), the six detector plugs, the 184 V lead, the monitor cable,
   the two pressure tubes, and the cables that cross above the core (screen, control wires, antenna, flat cable and 5 V lead of the card board).
   The core stays on its posts for this: the plugs face a 20 mm gap between the core and the board, open from above with the cover off. The switch plugs sit 4 mm
   below the top edge of the board, the laser plugs 33, 44 and 56 mm below it.
5. Lift the core straight up, 30 mm, pull the hose off the outlet tube under the block, and lift the core out.
6. On the bench: four M3 x 10 between arm and block, with the ball-end driver leaning by 20°. Block off, with the nozzle, the filter and the flow sensor on it. The O-ring stays
   in the groove of the arm. Camera holder on with the same four screws.
7. Peel the foil tape off the focus slots. Core back onto its posts, three M4 x 20. Before each cover switch plug goes back in, measure it with a meter
   while it is still out: open with the lever free, closed with the lever pressed by hand. This is the only time a switch is pressed by hand. Then plug the
   switches into `COVER SWITCH 1` and `COVER SWITCH 2` as they were, with their cables in their slots and ties and nothing under the rim. Lasers plugged in,
   the plug wire of the holder in J4 in place of the wire bridge, the three `FULL` jumpers off. The key goes in only with core, tray and cover in place,
   and nothing is powered while the core is on the bench. Then [stage 1](../calibration.md#stage-1-focus-and-coarse-aim-with-the-camera) as in section 4,
   under the same rules.
8. Back again in the reverse order, as in the exchange of section 5, with new foil tape on the slots. The plugs of the lasers and the switches come off
   the main board and go back a second time, with the same meter check of both switches. The wire bridge returns to J4 only when the complete optics
   block with its beam trap is on the arm. Then stages 2 to 4 and both leak searches of section 8: the block never returns to exactly the same place,
   and the flow path was open.

## Testing the drawing

Each test below was run once on this version of the drawing. The scripts are in `tools/` and read `openopc_trio.step`. Their results are in `tools/results/`.

| Script | What it does | Result |
| --- | --- | --- |
| `assembly_steps.py` | builds the instrument in 164 steps along straight paths, with everything fitted before still in place, and tries a straight driver, a ball-end driver and an L key on all 101 screws | no step blocked. 92 screws straight, 5 at 10°, 4 at 20° |
| `camera_swap.py` | takes a finished instrument apart for the camera holder, as in section 9: 25 steps | no piece blocked, a driver reaches every screw. The top tray stays on |
| `moving_parts.py` | aim screws to their stops, focus rings over 1.2 turns each way, cover lifted with the key out and in, key plug, both doors, battery | smallest gap 0.05 mm (focus ring at its end stop). With the key in, the cover stops after 1.5 mm |
| `needle_centring.py` | the pin gauge that centres the sample needle: where each pin of the set rests in the funnel, the sum of the errors at their limits, 200,000 random assemblies, and the pin placed in the drawing | needle bore within 0.038 mm of the nozzle axis at worst (limit 0.05), 0.010 mm median. Without the pin the fits allow 0.17 mm |
| `seals.py` | squeeze, stretch and groove fill of the four O-rings and seven foam seals, at the drawn and the worst sizes | 11 of 11 within their limits |
| `loads.py` | a fall taken as 100 times the weight (about 10 cm onto a hard desk) in six directions, and a 50 N thumb, as static loads on the service frame, battery door, cover, base and rear plate. The limit is half the yield strength | 13 of 13 cases within the limit. Printed frame at most 12.2 MPa of 12.5, aluminium base at most 104 MPa of 120, rear plate 77 MPa |
| `check_camera_holder.py` | camera holder against the 237 parts that stay in the box, 20,000 rays from the lasers into the holder, switch gauge beside both switches | no clash. All rays end in the first filter, with the second filter, the camera and the back plate behind. Gauge 0.00 and 0.96 mm above the lever |
| `aim/test_aim_camera.py` | the camera program with a simulated rough hand | within 28 µm, 5.4 pictures per laser |
| `aim/pin_loop.py` | the bisection of the gauge pin stage with a simulated rough hand | within 17 µm. 5 rounds typical for green and red, 6 for violet |

A second set of tests, written separately, is in `checks/`.
