# Electronics

Main board r9 and detector board r3 of OpenOPC Light. Do the tests in section 5 of
[SAFETY.md](../SAFETY.md) before any laser is connected. Any change to the laser page, its
tracks or its plugs needs a new laser safety check.

Two boards, drawn in KiCad 9. Both pass KiCad's rule checks.

- `detector-board/`: 32 × 32 mm, 2 layers. Photodiode and amplifier.
- `main-board/`: 82 × 48 mm, 4 layers. Microcontroller, two gain channels,
  laser driver, pump supply, flow and air sensors, memory card, clock, USB-C.
- `analysis/`: amplifier noise and speed (`frontend.py`, needs numpy) and the
  laser simulations (`laser_driver.cir`, `laser_interlock.cir` and
  `laser_supply_ripple.cir`, run with `ngspice -b`), each with its output.
  `laser_faults.py` breaks one part at a time in the laser circuit, and
  `laser_bridges.py` lists the places where solder could bridge two tracks.
  `pump_supply.py` works out the currents of the two pumps.
- `openopc.kicad_sym`, `openopc.pretty/`: the photodiode symbol and footprints.

Each board's `output/` folder holds a schematic PDF, assembly drawing, parts
list, part positions, factory files (`-gerbers.zip`) and a 3D model. The 3D
models have no bodies for the JST PH and USB-C connectors or the card socket.

The laser circuit was checked from drawings and in simulation.

## Using these circuits on another board

Each instrument has its own main board, but they share circuits. The pages
`laser.kicad_sch`, `power.kicad_sch`, `mcu.kicad_sch` and `air.kicad_sch` in
`main-board/` can be copied.

- Copy the laser page whole and keep its reference numbers. It holds the driver,
  the current limit, the switch chain and the power switch, and they depend on
  each other. It suits only a laser that runs from 5 V at 150 mA or less, with its
  cathode joined to the case.
- Then run `check_block.py` on the two netlists. It must say "identical". It also
  lists where the page meets the rest of the board. Nothing there may be able to
  drive COVER_OK, COVER_MID or LASER_ARM.
- Run `laser_faults.py` on the new board too, with a fresh list of bridges from
  `laser_bridges.py`, because its tracks lie differently. No fault may leave more
  than 5 mA in the laser with a switch open.
- It compares drawings only. The new board's layout, plugs and firmware still need
  their own laser safety check.

## What the fault test covers

`laser_faults.py` reads the netlist, then opens and shorts every part on the laser
page, bridges neighbouring pins and tracks closer than 0.35 mm, and sets each
microcontroller pin high or low. Bridges are looked for on all four copper layers,
filled planes included. For r9 that is 304 single faults, each with every switch
closed and with each switch open. The laser circuit is the same as in r7 and r8.

- With any one switch open, no single fault leaves more than 2.4 mA in the laser.
  It needs tens of mA to lase.
- With everything closed, the worst fault gives about 235 mA instead of 150 mA.
  That can destroy the diode and is brighter than normal, but the switches still
  turn it off.
- A damaged cable can still defeat a switch: if a switch wire touches 5 V or
  3.3 V, or its two wires are crushed together. The laser's own supply wire
  touching 5 V or 3.3 V does the same. Route the switch cables and the laser cable
  away from the others.
- 86 of the single faults go unnoticed by the microcontroller and by the resistor
  test. A second fault on top of one of those was also simulated, 77,916 runs in
  all. 71 pairs leave more than 5 mA with a switch open. 57 of them need U6 stuck
  on plus a second fault in the driver. 13 include a shorted resistor of the switch
  line (R19, R41, or R42 and R49 together), and the second fault is then a bridge or
  a microcontroller pin stuck high. The last one is a short of R31 plus a bridge, and
  gives 35 mA, below the level where the laser starts. All of them are in `analysis/laser_fault_pairs.txt`. The builder's test on
  the "5V LAS" pad finds a stuck U6, so repeat it after any repair.
- The pin of U8 that reports the current can reach 4.7 V if a part breaks. R32
  then limits the current into the microcontroller to about 1.4 mA.
- The part models are simple. They show logic and current, not heat or damage.

## Before building

- Solder the photodiode by hand on the back of the detector board. Fill its
  holes with solder, including an unused one: the board seals the air chamber.
- Leave C2 (detector), R12, R40 and R44 (main) empty. Fit 0 Ω at R40 only if the
  second cover switch is left out, and at R44 only if the beam trap switch is.
- Leave jumper JP1 off until the optics are aligned. Without it the laser gets
  71 mA at most, with it 150 mA.
- Never plug or unplug the laser while the board has power. It can kill the
  diode.
- Two pumps run together from the PUMP plug (J7): pin 1 is the plus of pump 1, pin 2
  the plus of pump 2, and pin 3 the minus of both. The firmware sets one voltage for
  both.
- Each pump has its own resettable fuse on the board (F2, F3). If a pump's wire is
  shorted, its fuse opens and that pump stops. It resets after the power has been off.
  Don't bypass a fuse, and connect no other load to this plug.
  Test it once with no laser connected: short one pump output on purpose. Its fuse must
  open within a few seconds.
- Solder a 100 nF ceramic capacitor across each pump motor's terminals and twist the
  pump wires. No series resistor is needed.
- Keep the pump wires away from the detector cable, and at least 10 mm from the
  switch, laser and monitor cables. They carry up to 4.7 V, enough to feed a damaged
  switch wire.
- Use low-current switches for the cover and the beam trap: Omron D2F-01L-D3, with
  "01" in the name. They carry about 3 mA. The plain D2F-L needs at least 100 mA to
  make reliable contact.
- Solder each switch cable to the outer lug marked COM and to the **middle** lug
  (NO). Leave the other outer lug (NC) empty. With COM and NC the switch works
  backwards: the laser could run with the cover open. Check with a meter before
  you plug it in: no connection when the lever is free, a connection when it is pressed.
- The laser temperature sensor is a 10 kΩ (at 25 °C) NTC thermistor, 1%,
  Vishay NTCLE413E2103F520L. Its beta is 3435 K: use that in the firmware.
- Buy a CR1220 cell that is rated to 85 °C, because the board gets to about 62 °C
  there on a 40 °C day. The holder's open side faces the MONITOR plug. Slide the
  cell out that way, with the lid off and USB unplugged. It keeps only the clock
  running.
- Power it through USB-C from a 5 V supply rated for 3 A. The board takes about 0.5 A in
  normal use and up to 0.9 A with the laser and both pumps at their highest. Two stuck
  pumps can take the total to about 2.5 A until their fuses open or the firmware stops
  them after 3 seconds.
- An ordinary USB power bank works too. At about 2.5 W, one marked 10,000 mAh (37 Wh)
  should last about 12 hours, by calculation. Some power banks switch off when
  little current flows. The board takes 60 to 90 mA with the laser and pump off, so
  try yours.
- The laser is a class 3B part. Test the driver with a resistor in its place
  first, and check that opening each of the three switches stops the current.
- With the power off, measure from the end of R47 nearest the LASER plug to
  ground. That end is LASER_ARM. It should read 1 kΩ. Near 0 Ω means a wrong
  spot or a short. If it is 2 kΩ, R18 or R47 is missing or badly soldered. Do not use the board.
- With the power off and the switch cables unplugged, R19 and R41 each measure
  above 20 kΩ, R42 and R49 above 10 kΩ, and R31 above 0.9 kΩ. A lower value means a
  shorted resistor that nothing else shows. Do not use the board.
- The MONITOR socket (J12) is for the second BPW34, which watches the
  laser. Cathode to pin 1, anode to pin 3. Pin 2 is empty.
- TRAP and COVER FRONT use 2-pin JST PH plugs (2 mm). COVER REAR (2-pin) and
  MONITOR (3-pin) use JST GH plugs (1.25 mm), so neither fits a wrong switch
  socket. Do not change the plugs. Swapping TRAP and COVER FRONT is harmless.
- Unplug each of the three switches in turn, with everything else connected, and
  check that the laser stays off.
- Ground the steel inlet tube with a ring terminal under the board screw next to
  the DETECTOR plug. All four screw pads are ground.
- Trim the solder joints of the DEBUG and EXPANSION headers and JP1 flush on the
  back. Untrimmed pins clear the housing frame by only about 0.6 mm.
- The DEBUG and EXPANSION sockets are for the bench. Plugs there may be too
  tall for the closed box.
- The T/RH plug (J9, 4-pin JST SH) is for the outside temperature and humidity
  sensor: pin 1 ground, 2 supply (3.3 V), 3 SDA, 4 SCL, the order of a Qwiic cable. The sensor is
  an SHT30 or SHT4x at address 0x44. The line has its own pins, a current limit and
  protection against static, so a damaged cable can't stop the other sensors. Keep
  its cable 10 mm from the switch, laser and monitor cables. Pressure is measured
  on the board.
- Solder the status light, D2 (yellow) and D3 (blue), by hand on the back of the
  board. They shine through the STATUS hole in the case. The laser lamp D4 is separate and needs
  no firmware.

## Revisions

This folder holds detector board r3 and main board r9.

- Detector r3: the output rests at 1.0 V and 1 µA of light current adds 0.5 V,
  up to 4.5 µA. Calculated noise is 0.23 nA.
- Main r9: a protected plug for the outside temperature and humidity sensor (J9), and a
  status light on the back (D2, D3). The laser circuit, its power tracks, the outline,
  the holes and the plug positions are the same as in r8.
- Main r8: runs two pumps together from the same plug. The pump supply is now a
  step-down converter (U9 and L1) with a fuse for each pump (F2, F3), and stays cooler with two pumps than the r7
  regulator did with one. Pin 2 of J7, free before, is the second pump's plus. Fuse
  F1 now holds 1.5 A. The laser circuit and its tracks, the outline, holes and plugs are the same as in r7.
- Main r7: a micro-SD socket (J13), a clock crystal (Y1) and a CR1220 cell (BT1),
  so results can be saved with the right time and no computer. Same outline, holes
  and plugs. The laser circuit is the same as in r6, but every track is new, and
  the laser supply's track now stays 0.35 mm or more from almost all other tracks.
  The expansion select line moved from PB12 to PC13.
- Main r6: safer laser circuit. Same outline, screw holes, plugs and
  microcontroller pins as r5. U8 now runs from the switched laser supply, R42
  became two resistors (R42 and R49), and U6 is a switch that also limits the
  current (TPS2553, 175 to 231 mA, set by R39). The tracks of the switch line and
  of the laser stay 0.38 mm or more from other live tracks.
- Main r5: replaced by r6, because breaking one part at a time in simulation showed two
  faults that can leave the laser on with a cover open. Smaller board, 82 × 48 mm, and new plugs for COVER REAR and MONITOR.
  Its circuit, part values and microcontroller pins are the same as r4.
- Main r4: two 2 kΩ resistors (R18, R47) hold the laser off, so one broken
  resistor cannot leave it on after the cover opens.

## Rules for the firmware

- The laser is off at power-up. A watchdog must reset a hung program.
- COVER_OK (PA9) is high only when LASER_EN is high, the beam trap is in place
  and both cover switches are closed. When it goes low, drop LASER_EN. Closing
  the cover must not restart the laser. It needs a new command.
- After the cover opens, set LASER_EN low and read COVER_MID (PB9). High means
  that both cover switches really opened. If it stays low, one of them is
  stuck: refuse to start until COVER_MID has been seen high. This does not test
  the beam trap switch.
- PA9 and PB9 stay inputs, without the internal pull-up or pull-down.
- Limit the laser to 130 mA until its light has been measured with a power
  meter, then store a limit for that diode that keeps it below 100 mW.
- JP1_SENSE (PA2) shows the jumper while current is set. At 25 mA, below the
  level where the diode lases, it reads 0 V with the jumper on and about 0.2 V
  with it off. No internal pull-up or pull-down.
- PWR_MON (PA3) reads the MONITOR photodiode: 2 V per mA, 0 V with no light or
  nothing plugged in. Use it to watch for changes, not as an absolute power.
  It tops out near 3.5 mW. A reading stuck at the top (above about 3.0 V) is a
  fault: the laser may be turned 90 degrees in its holder.
- Turn the laser off when its thermistor reads too hot. The case limit is
  75 °C.
- Before turning the pump on (PUMP_EN), set PUMP_SET to its slowest speed
  (highest voltage). Raise the pump voltage to its starting value in about a
  second, then keep raising it until air flows. If there is still no flow
  3 seconds after switching on, turn the pump off. Start the pump before the
  laser.
- The memory card shares SPI2 (PB13 clock, PB14 in, PB15 out) with the EXPANSION
  header. Its select line is PB12, the header's is PC13. Both have to be high when
  idle.
- The clock crystal needs the medium high drive setting. Never switch on battery
  charging (VBE): the CR1220 is not rechargeable.
- Take the air temperature for the flow from the SDP810, not the BME280, which
  is warmed by the board. Report the outside sensor's temperature and humidity.
- The outside sensor is on PF0 (SDA) and PF1 (SCL). PF1 has no hardware I2C clock, so
  the firmware toggles both pins itself, at 50 kHz or less. If the sensor doesn't
  answer, go on measuring and leave the two values empty.
- The status light is on PB4 (yellow) and PB5 (blue), high for on.
