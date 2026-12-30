# Laser safety checklist

Work through this list yourself, in order, before you connect the laser and
each time you change something that matters. Every section ends with a clear
rule for when to stop.

**If you can't tick an item, leave the laser unplugged.** You can still build
and test almost everything else, with a resistor or a class 2 practice laser in
its place.

> **What this list can't do.** Its limits and test values come from drawings,
> calculations and simulations, and no independent laser safety specialist has
> checked the design. This list lowers the risk. It doesn't certify the
> instrument or make it a class 1 product.

This list was written for OpenOPC Light. The other three have their own steps:

| Instrument | Laser | Where its steps are |
| --- | --- | --- |
| Nano | red diode, up to 10 mW. Treat an open module as class 3B | [tests before the laser is fitted](nano/README.md#tests-for-builders-before-the-laser-is-fitted) and [firmware checks](nano/firmware/README.md#checks-on-a-new-board) |
| Micro | red diode, up to 10 mW. Treat an open instrument as class 3B | [tests before the laser is plugged in](micro/README.md#tests-for-builders-before-the-laser-is-plugged-in) and [firmware checks](micro/firmware/README.md#checks-on-a-new-board) |
| Trio | three class 3B lasers: green, red and violet. The violet one, up to 200 mW, looks much dimmer than it is | [rules for the lasers](trio/cad/README.md#rules-for-the-lasers). The checklist below helps with each laser, but its test values are for Light. The glasses must cover all three colours |

This project checked the housings of all three, and the boards of Nano and Micro, for laser safety on paper.
No independent specialist has checked them. Some rules that keep these lasers safe are in the firmware,
so do the firmware checks too.

### Nano and Micro eyewear

Before applying power, check the marking on your eyewear. It must show an optical density (OD) of at least 2 over
the whole band below. The bands are wider than the makers' figures at 25 °C, because a red diode's wavelength rises
by about 0.2 nm per °C. Leave the laser unplugged if the marking is missing or doesn't cover the band. Local rules
may ask for more.

- **Nano: 640–670 nm.** It uses the [ADL-65075TL](https://www.arimalasers.com/tw/product/detail/17), specified at 645–660 nm at 25 °C and 7 mW.
- **Micro: 645–680 nm.** It uses the [RLD65NZN5](https://www.rohm.com/products/laser-diodes/red-lasers/rld65nzn5-product), specified at 650–670 nm at 25 °C.

The OD 4 checklist below applies to Light.

## What you are dealing with

The laser is a 658 nm, class 3B diode. It gives about 80 mW at 150 mA, and
100 mW is the most it can stand. These figures assume 120 mW, to be careful.

| Question | Calculated answer |
| --- | --- |
| Most light an eye can take in a blink (0.25 s) | about 1 mW |
| Most light an eye can take for a long time | about 0.38 mW |
| Distance at which the bare laser is still harmful | about 200 m |
| Distance after the instrument's cylindrical lens | about 35 m |
| Light up the air inlet from a white object in the beam | up to 0.6 mW, for about 0.1 s |
| Light up the air inlet from a shiny object in the beam | could be most of the beam |

A blink is too slow to protect you, and a mirror-like reflection is as
dangerous as the beam. The sums are in `laser_safety.py` and `inlet_light.py` in
`light/analysis`.

Something white in the beam, such as a bit of fluff, can send more light up the
inlet than an eye can take for a long time. The firmware turns the laser off about
0.1 s after the stray light jumps. This was tested only in simulation, so don't
look into the inlet.

## 1. Learn the basics

Do at least one course before you buy the laser.

| Course | Cost and access | Length |
| --- | --- | --- |
| [Laser Safety Awareness](https://alison.com/course/laser-safety-awareness), Alison | Free to study with a free account, with adverts. You don't need the certificate, which may cost money | 1.5 to 3 hours |
| [Fundamentals of Laser Safety (LAS202)](https://son-training.sandia.gov/LAS202/intro.html), Sandia National Laboratories | Free. The start page opens without signing in. Written for the laboratory's own workers, so skip its internal rules | about 2 hours |
| [NIH Laser Safety Training](https://ors.od.nih.gov/sr/dohs/Documents/laser-safety-training-slides.pdf), US National Institutes of Health | Free slides, no account. The quiz is only for NIH staff | slides |

Good free reading: the [laser chapter of the OSHA Technical
Manual](https://www.osha.gov/otm/section-3-health-hazards/chapter-6), which is
detailed but cites old standards, and the [RP Photonics article on laser
safety](https://www.rp-photonics.com/laser_safety.html). Links were checked in
December 2026.

- [ ] I finished one course.
- [ ] I can explain what class 3B means, and why a reflection can blind.
- [ ] I can explain what OD 4 means, and why eyewear must match the wavelength.
- [ ] I know what to do after an eye exposure: laser off, then an eye doctor the
      same day, even if my sight seems normal.

**Stop if** any of these is still unclear.

## 2. Check the rules where you live

- [ ] I looked up my local and national rules for owning and using a class 3B
      laser. Some places ask you to register it.
- [ ] If I use it at work, at a school or in a shared building, I asked the
      person responsible for safety there.
- [ ] I will not sell it, give it away or lend it on the strength of this list.
      In the United States, [laser product
      rules](https://www.law.cornell.edu/cfr/text/21/1040.10) apply to
      manufacturers, and other countries have their own.

**Stop if** the rules ask for something you can't do.

## 3. Eyewear and room

- [ ] Everyone who will be in the room has eyewear marked OD 4 or more for
      650 to 665 nm. The marking is on the frame or lens, and nothing is
      scratched or cracked.
- [ ] The room has a door I can close, and a sign on it. No children, pets or
      visitors can walk in.
- [ ] Shiny things near the instrument are covered or removed, and I took off my
      rings and watch.
- [ ] I can pull the USB plug without reaching over the instrument.
- [ ] Another adult knows what I am doing and can get help.

**Stop if** the eyewear has no marking. Sunglasses and unmarked "laser glasses"
don't count.

## 4. Housing, laser unplugged

- [ ] All printed parts round the light are black. In a dark room, a bright
      torch held against the inside of each one shows no glow, also through the
      inlet funnel and the hose fitting, and at the card slot, with no card in
      it.
- [ ] The beam trap has its black glass and aluminium strip. Both are glued, and
      nothing moves when I shake it.
- [ ] The trap is glued into the block and I can't pull it out.
- [ ] The aluminium plate is glued inside the cover, in line with the beam.
- [ ] The laser and its sleeve don't slide when I pull gently.
- [ ] The cover reaches at least 4 mm down past the lip of the base all the way
      round, including behind the pump.
- [ ] All three switches (two for the cover, one for the trap) are soldered to the
      outer lug marked COM and to the **middle** lug (NO). The other outer lug (NC)
      is empty. With a meter on each cable: no connection when the lever is free, a
      connection when it is pressed. A switch on COM and NC works backwards, and
      the laser could run with the cover open.
- [ ] Each cover switch opens before the cover has risen 1 mm, checked with a
      meter on one switch at a time.
- [ ] When I set the trap switch, it closed only as its lever met the glued trap.
      I then moved it 0.5 mm further and tightened it.
- [ ] The front cover switch is plugged into COVER FRONT (J5), the rear one into
      COVER REAR (J10) and the trap switch into TRAP (J11). J10 takes a smaller
      plug than the other two, so the rear cable can't be swapped with them.
- [ ] The cables of the trap switch and the front cover switch each have their own
      sleeve and run down opposite sides of their post.
- [ ] The switch cables are tied down where neither the cover nor the cooling
      strip can crush or cut them.
- [ ] The laser cable (J6) has its own sleeve. It is tied down away from the switch
      cables and from every wire that carries 5 V, 3.3 V or pump power. If a bare
      spot touched one of those, the switches couldn't turn the laser off. The
      switch cables stay away from those wires too.
- [ ] The pump wires are twisted together in their own sleeve and tied down. They
      run at least 10 mm from the switch, laser and monitor cables. Only at the
      plug of the front cover switch do they come closer, so that cable keeps its
      sleeve right up to the plug.
- [ ] The laser monitor photodiode is glued over its hole. I filled its printed cap
      with black silicone and pressed it on, so silicone fills the lead channel
      and shows all the way round the cap. The light that comes up this hole is a
      real beam, so I never run the laser without the photodiode and its cap.
- [ ] The black pad is glued to the post inside the cover. I drew round the
      focus slot with a wet felt pen, closed the cover and opened it again, and
      the ink on the pad goes all the way round the slot.
- [ ] The mirror cell sits on its black sponge ring. The gap to the block is
      between 0.8 and 1.8 mm at all four screws.
- [ ] The two slanted aiming screws press lightly on the laser sleeve, and I know
      how each one is turned when the sleeve sits in the middle. Nothing stops
      them at the end of their range, so I count the turns from there.
- [ ] The edges of the cooling strip are covered, and it touches no other metal.
      I can tick this later if the strip isn't in yet.

**Stop if** any part glows, moves or is missing. Nothing senses missing glass
inside the trap, so this check is the only protection.

## 5. Electronics, with a resistor in place of the laser

Connect a 10 ohm, 1 W resistor between pin 1 or 2 and pin 3 or 4 of J6. Leave
pins 5 and 6 empty. Every 1.0 V across the resistor means 100 mA. Plug and unplug
J6 only while USB is unplugged.

- [ ] The main board is revision 6 or later, and R40 and R44 are empty. Revisions
      6 to 9 passed a check of their drawings and a fault simulation. The tests
      below show whether your own board is sound. On revisions 1 to 5, a single
      fault can keep the laser on with a cover switch open (see
      `electronics/README.md`). Never connect a laser to them, and don't order
      them. If you already have a revision 5, use it only for tests without a laser.
- [ ] With the power off, resistor R18 measures 1 kohm from end to end. If it is
      2 kohm, R18 or R47 is missing. With the three switch cables unplugged, R19
      and R41 each measure above 20 kohm, R42 and R49 above 10 kohm, and R31 above
      0.9 kohm. A lower reading is a short that no other test here shows.
- [ ] With JP1 fitted and the `interlock_test` program from `firmware/` loaded,
      every line of this table is right, from top to bottom. The program stops by
      itself after 10 minutes, and then every line reads 0 V. **So a reading only
      counts while the blue light is on without blinking.** Press RESET to run it
      again. The BOOT line is the one exception, because the program isn't running
      then.

| Test | Voltage across the resistor |
| --- | --- |
| Both cover switches pressed, trap switch closed | 1.4 to 1.5 V. If it is 0 V, the rest proves nothing. First check that each switch is wired to COM and the middle lug (NO) |
| Only the front cover switch pressed | 0 V |
| Only the rear cover switch pressed | 0 V |
| Neither pressed | 0 V |
| Both pressed, trap switch unplugged | 0 V |
| Neither pressed, BOOT held while you tap RESET. Tap RESET alone afterwards | 0 V |
| Both pressed again, trap switch closed, blue light on | 1.4 to 1.5 V. If not, repeat the whole table |

- [ ] In the "neither pressed" and BOOT lines, I also measured the LASER_ARM line
      against ground. Its test point is the end of R47 nearest the board edge with
      J6. It stays below 0.35 V. With both cover switches pressed it reads about
      3 V. If it reads 0 V then too, I am touching the wrong end.
- [ ] In the "neither pressed" line, the red light D4 is dark. I then held a 10 kohm
      resistor between the round pad marked "5V LAS" and ground, and the pad
      measured below 0.5 V. Any ring round a screw hole is ground. With all three
      switches closed, the pad reads about 4.8 V. This finds a power switch that is
      stuck on, which no other line here can show. Without the resistor, a good
      board can read about 1 V for minutes.
- [ ] With JP1 removed and both switches pressed, the resistor shows 0.71 V or
      less.
- [ ] The normal firmware is loaded again. With `laser test 100 resistor`, opening
      each switch stops the current, and closing it doesn't bring it back.
- [ ] After unplugging and plugging in USB, the current stays at zero until I send
      a new command.
- [ ] JP1 is off again.

**Stop if** any line is wrong, even once. Find the cause and start this section
again.

## 6. First light, low power

JP1 stays off, which limits the laser to 71 mA, typically about 6 mW.

- [ ] Sections 1 to 5 are done, and nothing has changed since.
- [ ] I lined up the optics with a class 2 practice laser that I measured at
      under 1 mW, not with the real one.
- [ ] Everyone puts eyewear on before the USB cable goes in.
- [ ] The first time, I plug in USB with the cover off and send no laser command.
      The firmware has to see both cover switches open once. Then I fit the cover
      and all four screws.
- [ ] I start with `laser on 40` and go up in steps of 10 mA, to `laser on 71` at
      most. `laser off` turns it off, and so does pulling the USB plug. `status`
      says why it is off. The STATUS light doesn't tell me whether the laser is on.
- [ ] At each step, in a dark room, I search for leaks with a bare BPW34
      photodiode on a microamp meter: the inlet, the USB opening, the memory card
      slot, the STATUS window, the air sensor socket, the joint round the cover,
      the wall in line with the beam, and the air slots underneath.
- [ ] No reading rises by more than 3 uA over the reading with the laser off.
- [ ] I repeated the search after any part in the light path was changed, for
      example after a focusing camera was taken out.
- [ ] If I focused the laser before the pump, filters and tubes went in, I repeated
      the switch and cable checks from section 4 and this leak search afterwards.
- [ ] I turn the laser's lens only with USB unplugged. Before I close the cover, the
      hex key is out of the focus slot, nothing has fallen in, and the black pad
      is still on its post.
- [ ] With the real laser in, I turn the aiming screws only with JP1 off, and I
      unplug USB before every turn. I never go further than 2/3 of a turn from the
      middle, which tilts the laser by 1 degree. Much further, and the beam misses
      the black glass and lands on plastic inside the block, which it could melt at
      full power.
- [ ] When the light and the mirror are set, the two aiming screws and the mirror's
      four screw heads are locked with nail varnish.

**Stop if** a reading rises by more than 3 uA, if you see red light anywhere, or
if the stray light reading jumps. Switch off, unplug, then look for the cause.

**Never work with the real beam in the open.** Focus the laser with a filtered
camera inside the closed box. If that doesn't work, stop there. Opening the beam
needs a controlled laser area and someone trained to run it.

## 7. Full power

- [ ] Section 6 passed with every part in its final place.
- [ ] The cooling strip is glued in, and USB was unplugged while I fitted JP1.
- [ ] I typed `set monitor 1`, `set hold_light 0` and then `save`, with the laser
      off. The first command tells the firmware that the laser monitor photodiode is
      fitted, because it refuses more than 71 mA until it knows. The second stops
      it from changing the current by itself during these tests. I never type
      `set monitor 2` with a laser fitted, because that turns the monitor's check
      off.
- [ ] I go up from 71 mA in 10 mA steps, with `laser on 80`, `laser on 90` and so
      on to `laser on 130`, and repeat the leak search at each step.
- [ ] I type `laser monitor store` at 71 mA and at each step, but only after the
      leak search there has passed. The firmware may later
      raise the current by itself, up to the highest stored step. For the last few
      steps I let the laser warm up for 10 minutes before I store.
- [ ] I leave the firmware limit at 130 mA. Raising it needs a measurement of the
      open beam, which this list doesn't cover.
- [ ] After one hour the wall in line with the beam isn't warm. With USB
      unplugged and the cover off, no plastic has melted or changed colour.
- [ ] I measured every place from section 6 at 130 mA with a laser power meter
      that is in calibration, reads down to 0.01 mW at 658 nm and has a sensor at
      least 7 mm wide. I started with the laser cold, because it is brightest then.
- [ ] Every reading is below 0.2 mW. That is about half the long-exposure limit,
      to leave room for error.
- [ ] I finished with `laser off`, `set hold_light 1`, `set laser_ma 120` and
      `save`. The firmware then has 10 mA of room to keep the light steady, and
      never goes above the 130 mA I tested.
- [ ] I type `set autostart 1` only after everything above has passed. The laser
      then comes on by itself a few seconds after every power-up. Before I repeat
      any of sections 4 to 7, or change the laser, a switch, a cable or the trap,
      I type `set autostart 0` and `save`.

**Stop if** any reading is 0.2 mW or more.

**No calibrated meter?** Then keep your eyewear on whenever the USB cable is
plugged in, and let nobody else near the instrument without it. The BPW34 is a
rough check and doesn't replace this measurement.

## 8. Every time you use it

- [ ] I unplug USB before I lift the cover. The switches are a backup. If the
      part that cuts the power failed closed, they couldn't turn the laser off.
- [ ] The one exception is when the firmware asks me to open the cover to test its
      switches. Then the laser is off, and I wear eyewear.
- [ ] I never tape or hold down a cover switch with the laser connected.
- [ ] I never look down the air inlet or put anything into it while USB is
      plugged in.
- [ ] I unplug USB before I swap the inlet funnel and the hose fitting. I plug in
      again only when one of them is fully seated. If a screw falls in, I leave
      USB unplugged, open the cover and take it out.
- [ ] I unplug the laser cable (J6), with the power off, before I use the BOOT
      button.
- [ ] I keep it where children and visitors can't open it.

Repeat sections 4 to 7 once a year, and after a fall, a repair, or a new laser,
switch, cable, cover or firmware version.

## What you can't confirm by yourself

Be honest with yourself about these. Passing the list doesn't settle them.

- **Hidden faults on the board.** All three switches act on one shared line and
  one power switch. The response to broken parts was only simulated. No single
  fault on board revisions 6 to 9 left the laser on with a switch open, but some
  pairs of faults did, and a damaged cable can. That is why section 5 is repeated.
- **The real strength of your eyewear.** You rely on the maker's marking.
- **The laser class of the finished box.** Class 1 needs tests set by a standard,
  including tests with faults.
- **Ageing.** Nobody knows how the glue, plastic and trap hold up over years.
- **The limits themselves.** The eye limits here are the commonly published ones.
  They weren't checked against the current edition of the standard.

A second person with laser experience will often see what you missed, so ask one
if you can. If other people will use the instrument, or you want to run it in
public, at work or at a school, have a laser safety specialist check it first.
