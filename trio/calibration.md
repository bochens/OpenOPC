# Calibrating OpenOPC Trio

Calibration places the three light sheets under the nozzle, verifies the flows, and ties the size and time-of-flight scales to PSL spheres.
It has four stages. Each stage ends at a reading with a pass criterion, so no screw turn has to be counted or measured.

| Stage | Sets | Method | Tool | Pass criterion |
| --- | --- | --- | --- | --- |
| 1. Camera | Focus of each sheet, coarse position | Beam profile on a bare camera sensor at the crossing | Camera holder, `cad/tools/aim/aim_camera.py` | 1/e² thickness at its goal, position within 22 µm of its goal |
| 2. Gauge pins | Height of each sheet below the nozzle, centring on the jet axis | Knife edge at the nozzle seat, read by the beam-trap photodiode | Five gauge pins, the instrument's screen | Transmission 10 to 90% (height), 35 to 65% (centre) |
| 3. Flow | Nothing to adjust | Sample flow and jet velocity from the two internal sensors | Screen | Flow within 10% of 126 cm³/min, velocity within 3% |
| 4. PSL | Time-of-flight scale (sheet spacing), gain of each detector | Monodisperse PSL spheres of two sizes | Nebulizer, dryer, screen | Optical diameter within 10% in each colour, both flight times within 1.5% |

The numbers on this page are calculated or simulated on the drawing.

Stages 1 and 2 are done during assembly and after a laser is replaced. Stage 2 is repeated after a hard knock. Stages 3 and 4 are the
routine calibration.

## Geometry

The jet leaves a round 0.45 mm nozzle and crosses three sheets in the order green (520 nm), red (658 nm), violet (405 nm).

| Sheet | Centre below the nozzle tip | 1/e² thickness at focus | 1/e² width |
| --- | --- | --- | --- |
| Green | 0.10 ± 0.05 mm | 31 µm | about 250 µm |
| Red | 0.30 mm | 39 µm | about 250 µm |
| Violet | 0.50 mm | 24 µm | about 250 µm |

The 0.05 mm tolerance on the green sheet comes from stray light: at 0.10 mm too high, the edge of the green beam reaches the nozzle. The spacing
between the sheets, nominally 0.20 mm, does not have to be set accurately. Stage 4 measures it with PSL spheres.

## How a laser is moved

Each laser module pivots in a hard spherical ring at its front end. At its back end two M3 set screws press on it from above, 45° either side of
vertical, against a spring-loaded ball from below. A collimated beam that tilts by an angle θ moves by 50 mm × θ at the focus of the sheet lens,
so tilt becomes position at the jet.

![Section through one laser: pivot ring at the front, two aim screws and the spring at the back, focus ring on the collimating lens](images/aim-and-focus.png)

- Each laser has a **front screw** (screen side) and a **back screw** (main board side). Both take a 1.5 mm hex key.
- **Both screws clockwise** by the same angle: the sheet moves **up**, towards the nozzle. Both anticlockwise: down.
- **Front clockwise, back anticlockwise** by the same angle: the sheet moves **to the front**. The reverse: to the back.
- Angles are given in clock terms, with the long arm of the key as the hand. **One hour** is 30°. **A nudge** is the smallest deliberate move, about 5°.
- **Focus**: a 1.5 mm key through the slot in the top tray engages the focus ring on the collimating lens. The slot allows a third of a turn.
  Use the next hole of the ring to go further.

| | Both screws one turn | One hour | One nudge |
| --- | --- | --- | --- |
| Green, violet | 1.44 mm | 0.12 mm | about 0.02 mm |
| Red | 1.91 mm | 0.16 mm | about 0.03 mm |

The aim screws and focus rings carry a thread-locking coating from assembly, so they hold their place without a locking step.

## One round of adjustment

The lasers run only with the cover closed, and the cover cannot be lifted while the key plug is in. So every adjustment is one round, always in
this order:

1. Wait until the amber laser lamps are dark.
2. Pull the key. See the green power lamp go dark.
3. Lift the cover. Turn the screw.
4. Put the cover down, flat on the base all round.
5. Key in. Press button 1. Read.

The instrument keeps the calibration step through the power cut and returns to it. One press of button 1 gives one reading: the laser comes
on at low current, is measured, and goes off by itself within 7 s.

Conditions for stages 1 and 2, from the laser safety review:

- The [bench tests with resistors](firmware/control/README.md#checks-on-a-new-board), steps 1 to 8, are done, including the one with the cover off.
- The instrument runs from its charged battery, with the supply plug out. Wireless and `autostart` are off. The key is then the only plug to pull.
- The cover rests on the base without its foam cord and without screws, and the battery door is off. The cord is fitted after stage 2. For a
  later repeat with the cord in place, hold the cover down with two of its screws at opposite corners.
- Never hold a cover switch down, never bridge one, and never look inside with the key in. If a laser does not start, pull the key before you look.
- Never run a laser with the nozzle seat open: a gauge pin or the nozzle is always in it, on its O-ring and held by two screws.
- Keep eyewear for all three wavelengths (OD 5 or more at 395 to 415 and 505 to 535 nm, OD 3 or more at 650 to 675 nm) within reach, and wear it for the first
  reading of each laser. Run the lasers with eyewear on only at 10 °C or warmer.

## Stage 1: focus and coarse aim with the camera

A bare monochrome camera sensor (3 µm pixels) behind two OD 4 absorptive filters sits where the jet crosses the sheets. Its holder bolts to
the laser arm in place of the optics block, so the cover closes over it and both cover switches work. Making and fitting it:
[building steps, section 4](cad/README.md#4-aiming-core-with-the-camera-holder).

![Top-view section at beam height: three lasers, four fold mirrors, two cylinder lenses, two OD 4 filters and the camera sensor at the common focus; below, the sensor image of one sheet out of focus and in focus, and of all three sheets aligned](images/camera-holder.png)

Conditions: the finished holder with both filters and its metal back plate, its plug wire in J4, the camera lead out through the inlet hole
with black putty around it. The three `FULL` jumpers are **off**. The picture on the computer is the only way to look at the beam.

Setup: `pip install numpy pillow opencv-python pyserial`. Connect the camera and the instrument's USB-C port. With `--port`, the program switches the
laser on with the `laser focus` command, takes the picture and switches the laser off.

1. **Red, focus.** Cover down, key in, button 1, then within 10 s:

       python aim_camera.py red --port COM5

   The program prints the 1/e² thickness of the sheet. Move the focus ring by a small step, take the next picture, and keep the direction that
   makes the sheet thinner. Goal: 39 µm.
2. **Green, aim.** `python aim_camera.py green --port COM5`. The first two rounds are trial turns: one hour on the front screw, then one hour on the back
   screw. From the two pictures the program derives the response of each screw. After that it prints the correction, for example
   `Front screw: 1 hour and 2 nudges clockwise. Back screw: 3 nudges anticlockwise.` Turn, close, run the same line again, until it prints `Close enough`.
3. **Green, focus**, as for red. Goal: 31 µm. Then run the aim line once more.
4. **Violet**, the same. Goal: 24 µm.

Red is the reference in this stage: green is brought to 0.20 mm above it and violet to 0.20 mm below, on one vertical line. The program
measures what each turn really did and corrects its response matrix, so a rough hand is enough. In simulation, with turns that are off by 15% and by
one nudge, it needs 5.4 pictures per laser on average and ends within 28 µm of the goal.

If a picture saturates, lower the exposure or the current (`--ma`). If a picture suddenly brightens or shows a crack, pull the key and
replace both filters.

Afterwards: take the plug wire out and exchange the camera holder for the optics block
([building steps, section 5](cad/README.md#5-optics-block-in-place-of-the-camera-holder)). The wire bridge goes back into J4, and the `FULL` jumpers on, only
with the complete optics block and its beam trap on the arm.

## Stage 2: height and centring with gauge pins

A gauge pin is a solid copy of the nozzle that sits in the nozzle's seat. Its tip is a knife edge at a known distance from the seat. The
photodiode at the beam trap measures the transmitted fraction of one sheet. For a Gaussian sheet, 50% transmission means that the edge is at
the sheet's centre, and the transmission goes from 10 to 90% within 0.64 of the 1/e² thickness, which is 15 to 25 µm here.

![Sections of the nozzle and the gauge pins against the three sheets](images/gauge-pins.png)

| Pin | Mark on its knob | Tip | Measures |
| --- | --- | --- | --- |
| Blank | none | 1.0 mm shorter than the nozzle, clear of all sheets | 100% reference of each laser |
| Green | 1 groove | 0.10 mm longer than the nozzle | height of the green sheet |
| Red | 2 grooves | 0.30 mm longer | height of the red sheet |
| Violet | 3 grooves | 0.50 mm longer | height of the violet sheet |
| Centre | neck | 0.75 mm longer, front half ground away to the nozzle axis | centring of each sheet on the jet axis |

Conditions: the optics block is complete, with all six detectors, their light seals and the beam trap. The clean-air filter, its coil, the flow
sensor and the hoses are not fitted yet, so the pins and all screws are reached from above. The `FULL` jumpers are on: the program sets the low
current for aiming (60 mA green, 95 mA red, 85 mA violet).

On the screen, button 2 leads to the last page, **Calibrate**, a list of five steps. Button 3 opens a step. **Aim green**, **Aim red** and **Aim violet**
each take three readings:

![The calibration pages on the screen: list of steps, height pin, centre pin, flow test, test spheres](images/calibrate-pages.png)

1. **Reference.** Fit the blank pin (no groove). One round. The instrument stores the 100% value.
2. **Height.** Fit the pin of this laser. Each round shows the transmission as a bar and the correction under it:
   - Under 10%: the sheet is too high. Both screws anticlockwise.
   - Over 90%: the sheet is too low. Both screws clockwise.
   - 10 to 90%: done.

   The size of the turn starts at one hour and is reduced each time the direction reverses: one hour, half an hour, one nudge, then one
   nudge on the front screw alone. This bisection ends inside the band.
3. **Centre.** Fit the centre pin. Over 65%: the sheet is too far to the front. Under 35%: too far to the back. The screen gives the number of
   nudges, front and back screw in opposite directions. 35 to 65% is done. If the centre was three nudges or more off, the screen leads back to the
   height reading of the same laser.

"Next step" appears when a reading is done, and a finished laser gets a tick in the list.

Expected accuracy, simulated for a hand that is off by 15% and by 2° on every turn, starting within 0.3 mm:

| | Result |
| --- | --- |
| Rounds per laser for the height | green and red: 5 typical, 8 at the 95th percentile. Violet: 6 and 9 |
| Height error at the end of the bisection | 8 to 12 µm at the 95th percentile, 17 µm at most |
| Height error with the tolerances of pin and seat | 15 µm likely, 29 µm worst case. Limit 50 µm |
| Centring error | 18 µm likely |

## Stage 3: flow

With the key out: the nozzle assembly (nozzle, needle holder, needle and inlet tube, centred and glued on the bench as in
[building steps, section 6](cad/README.md#6-flow-path)) with its O-ring in place of the pin, then the clean-air filter with its coil, the flow
sensor and the hoses. Fit the foam cord, screw the cover on, fit the battery door and the rain hat. Then follow
[building steps, section 8](cad/README.md#8-closing-up-and-first-light): search for light leaks, leak-check the flow path, and do the first run
at full laser current, which needs a computer once per instrument.

The step **Air flow** of the Calibrate list runs the pump alone, waits for a steady speed and averages 5 s. Pass: sample flow within 10% of 126 cm³/min and
jet velocity within 3% of its design value. Both come from the instrument's own sensors, so this finds blocked hoses and leaks, not a wrong
sensor. With a reference flow meter at the inlet, `flow_scale` can be corrected first.

## Stage 4: PSL spheres

Nebulize monodisperse PSL spheres from clean water, dry the aerosol in a diffusion dryer, and lead it to the inlet. Two sizes are used, about
1.0 µm and 0.6 µm. Both give a time-of-flight signal and a scatter signal in all three colours.

1. Open **Test spheres** in the Calibrate list and select the nominal diameter (0.5 to 2.0 µm) with button 2. Wait one minute after starting the nebulizer, then
   press button 1.
2. The run ends after 800 particles that crossed all three sheets, or after 3 minutes. It needs at least 150 spheres, and they must be at
   least 60% of the detected particles. Otherwise it says what was wrong: too few spheres, too much background, or a size that does not
   match the selection.
3. The screen shows the optical diameter found in each colour and the deviation of both flight times.
4. **Store** corrects the sheet spacings and the gain of every detector. The aim may leave the spacing up to about 10% off. Nobody enters
   a spacing by hand.
5. Run again with the second size. Pass: every colour within 10% and both flight times within 1.5%. The `not calibrated` flag in the results
   then clears.

Every run writes a dated record of type `calibration` to the memory card, with the sizes, spacings and gains.

If the scatter signals of all three colours are weak at both sizes, the jet and the sheets do not coincide: repeat the centre reading of stage 2.
If only the wide-angle violet detector is weak, its chip is out of focus: the focal length of its rear lens varies from piece to piece. Change the
number of washers under its board by one, in either direction, and run again. Two to six washers fit, see the [building steps](cad/README.md).

## When to repeat

| Event | Repeat |
| --- | --- |
| Once a year, after cleaning the nozzle, before a campaign | Stages 3 and 4 |
| A hard knock, or a failed stage 4 | Stage 2, then 3 and 4 |
| A laser replaced | Stages 1 to 4. The camera holder goes back in as in the [building steps, section 9](cad/README.md#9-camera-holder-into-a-finished-instrument) |

An aim reading out of range invalidates the stored PSL result, and the instrument reports `not calibrated` again.
