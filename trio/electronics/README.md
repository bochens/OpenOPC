# OpenOPC Trio electronics

Five boards, drawn in KiCad 9.

- `main-board/`: main board r4, 120 × 90 mm, 6 layers, 629 parts. Three laser drivers with a shared cut-off
  line, six fast sensor inputs, a data processor, pump supply, sensor supply, air and flow sensors, clock and USB-C.
- `power-board/`: 55 × 38 mm, 4 layers, 94 parts. Battery charger, key switch, and the supplies for the fan and the radio.
- `card-board/`: 46 × 34 mm, 4 layers, 25 parts. Memory card, Wi-Fi and Bluetooth.
- `screen-board/`: screen board r2, 51 × 38 mm, 4 layers, 17 parts. Sits behind the screen, beside the LED bar of its front light,
  with plugs for three buttons.
- `sensor-board/`: sensor board r2, 14 × 14 mm, 4 layers, one light sensor with its amplifier. The instrument needs six.
- `analysis/`: the simulations, each with its output.
- `trio.kicad_sym`, `trio.pretty/`, `trio.3dshapes/`: symbols, footprints and simple bodies.

Each board's `output/` folder holds a schematic PDF, assembly drawing, parts list, part positions,
factory files (`-gerbers.zip`) and a 3D model.

## How it works

Each sensor board turns scattered light into a voltage. On the main board every signal passes a 1 MHz filter
and is measured 3 million times a second with 16 bits. All six channels are measured at the same
moment, so the flight times between the lasers can be compared.

Two processors share the work.

- **Data processor** (`U31`, STM32N657, 800 MHz). Each sensor has its own serial port into it. It finds and sorts the
  particles, writes the memory card, draws the screen, and talks to a computer over USB-C or radio. It loads its
  program from `U34`.
- **Control processor** (`U30`, STM32G474). It runs the lasers, the pump, the fan, the sensor supply, the air sensors and the
  clock, and reads the charger. It can reset the data processor. The data processor cannot reset it or reach the lasers.

Each laser has two current limits that work without a processor. The power for all three lasers
passes three electronic fuses that share one enable line, and that line runs through every cover
switch. If any switch opens, all three lasers lose power. A small photodiode behind the beam trap
(`MONITOR` plug) lets the firmware measure each laser in turn and correct its current.

**Power.** Trio runs from its battery, or from outside through one socket: 11 to 17 V, 2.5 A or more. A 12 V mains adapter
or a 12 V field supply fits. The outside supply runs the instrument and charges the battery at the same time. USB-C
carries only data.

The key plug carries the whole supply current of the main board. With the key pulled out, neither the battery nor the outside
supply can reach the lasers. Only the charger stays live. The green lamp must go dark when you pull the key. If it stays lit,
the key's contacts are bridged: unplug the supply and the battery, and don't open the cover until the board is repaired. The power board also switches itself off when the battery falls to about 11.2 V,
and stays off until the key is pulled and put back, or the outside supply is plugged in.

**Cooling.** The fan has its own 12 V supply on the power board. The control processor sets its speed and counts its
turns. If the fan stops, the firmware must switch the lasers off and stop charging. The power board lies on an aluminium
plate with fins in the cooling air.

## Calculated and simulated

| Subject | Result |
| --- | --- |
| Electrical and design rules, all boards | no errors, nothing unconnected. Harmless warnings are left: one pin type, printed lines at the board edge, one edited footprint |
| Signal filter | 0.96 to 1.08 MHz over 200 boards with random part errors, 5% overshoot |
| Sensor supply | 99 to 184 V, 98% of the way in 0.33 s, never above 187 V, ripple under 0.1 mV at the plug |
| 9 V, 6 V, 5 V and pump supplies | inside their limits. 8.5 W in normal use, 1.9 A at most from an 11 V supply |
| One broken part or one solder bridge, about 440 cases for each laser, at 11 V and at 17 V, with the laser lamps lit, dark and unplugged | at most 2.8 mA with a cover switch open. The lasers need tens of mA to start |
| The same while a broken 9 V converter passes the full 17 V to the lasers | at most 3.4 mA with a cover switch open |
| Two faults at once, about 70,000 pairs for each laser | 57 to 71 pairs can leave a laser on with a cover switch open. In all but 3 of them, a check before the start finds the first fault |
| Power board, 411 broken parts and solder bridges in six situations | 360 change nothing outside or switch the board off. The others are listed below |
| Power off | the laser supplies are below 0.5 V within 0.2 s, and the 184 V below 60 V within 0.5 s |
| Heat in 58 °C air, with the heat pad | every part inside its limit. The data processor reaches 98 °C (limit 125 °C) and the clock battery 73 °C (limit 85 °C) |
| Heat of the power board on its cooling plate, charging and running, cooling air at 45 °C | plate 68 °C, charger chip 106 °C (limit 125 °C). On battery only, the plate reaches 51 °C |
| Charging with the key out, no fan, 40 °C air | plate 59 °C, charger chip 79 °C |

The parts lists name two parts for the signal amplifier and for the sensor supply chip. Either fits.

The simulations use simple part models. They show logic, currents and average heat, but no part damage or radio noise.

**A damaged cable can still defeat a switch.** If a wire of the switch chain or a laser's plus wire
touches a supply wire, the lasers can stay on with a cover open. Keep the switch cables and the
laser cables in their own sleeves, away from everything else.

With everything closed, one broken part can raise a laser's current above its set limit: to about
220 mA for green and red, and 344 mA for violet. This can destroy the diode.

**Broken parts on the power board.** Most faults leave the board working or switched off. The rest do this:

- **Key.** One solder bridge, between the battery side and the output side of the key, keeps the instrument on with the key
  out. The green lamp then stays lit. The cover switches still work.
- **Low battery.** Ten faults stop the board from switching off at about 11.2 V. The firmware's own limit at 12.8 V and the
  protection inside the pack still apply.
- **Restarting.** With a weak battery, four faults let the output come back up to three times within a second before it stays
  off. One fault makes it start twice when the outside supply is plugged in or pulled. The firmware keeps the lasers off after such short cuts.
- **Wrong voltage.** Faults around the 5 V converter can put up to 15 V on the radio and card board and destroy it. Faults
  around the 12 V converter can give the fan up to 15 V. Neither line feeds the main board.
- **Charger data lines.** Eight faults put 4 to 17 V on these lines to the main board. Resistors of 1 kΩ limit the
  current, but the control processor can be damaged. A processor with every output stuck high cannot switch a laser on with
  a cover open.

In normal use the 3.3 V line of the simple converter model starts with a short peak of 3.7 V, so values up to 4 V in the
list come from the model.

## Before ordering

- Print the footprints 1:1 and lay the real parts on them, above all the pressure sensor `U33`: compare its
  pins and its high-pressure port with the maker's drawing.
- Main board: 6 layers, 1.6 mm, 0.25 mm holes, 0.125 mm gaps and tracks.
- `U31` has 264 solder balls under its body, so the factory has to place it and X-ray it.
- Buy a CR1220 cell that is rated to 85 °C.

## Before building

- **Power board plate.** A 1.6 mm aluminium plate covers the whole back, with an electrically insulating heat pad pressed to about 0.4 mm
  between them. The plate carries fins in the incoming cooling air. Hold it with a plastic that stays stiff at 80 °C or more, such as ASA.
- **Heat pad.** The bare copper strip on the back (x 8 to 22 mm, y 28.5 to 81 mm from the top left
  corner, seen from the front) must touch the metal plate through a soft, electrically insulating
  pad: 2.5 mm thick, at least 3 W/m/K. Fill the last 0.1 mm with a thin layer of non-conducting heat putty. A
  thicker pad would bend the board by about 0.3 mm and could crack parts. Leave a gap around the pins of `JP7`.
  Without the pad the clock battery and the air sensor `U32` get too hot, about 91 °C against a limit of 85 °C.
- **Pins on the back.** The plate sits 2.6 mm behind the board. Trim every pin to under 1.5 mm. Trim the
  184 V plug `J17` to 1 mm and cover its joints with insulating tape.
- **184 V.** The sensor supply takes about half a second to fall to 60 V after power-off, and about 5 seconds if its
  bleed resistor is broken. Wait 10 seconds, then measure before you touch it. Its copper keeps at
  least 0.45 mm from all other copper on every layer, set by the rule "184 V parts keep 0.45 mm from everything
  else" in `main-board.kicad_dru`. That relies on the solder mask, so clean flux off this corner of the board.
- **Current jumpers.** `FULL G`, `FULL R` and `FULL V` stay off for the first tests and for aiming. The
  current limits are then about 67, 71 and 92 mA instead of 133, 150 and 287 mA.
- **Laser plugs.** Green has 5 pins, red 4 and violet 6, so they cannot be swapped. Lead by lead: next section.
- **Switch plugs.** One cover switch goes to `COVER SWITCH 1` (J3) and the other to `COVER SWITCH 2` (J6). Only J4 and
  J5 may get a plug with a wire bridge. The processor can tell J6 apart from the others, so this order
  lets it notice a switch that sticks. If any plug is missing, no laser runs.
- **Switches.** Use low-current ones: Omron D2F-01L-D3, with "01" in the name. Solder each cable to the outer lug
  marked COM and to the **middle** lug (NO). Leave the other outer lug (NC) empty. With COM and NC the switch works
  backwards: the lasers could run with the cover open. Check with a meter before you plug it in: no
  connection when the lever is free, a connection when it is pressed.
- **Lamps** (`J8`). Pin 1 is the plus of the two laser lamps, pin 3 the plus of the power lamp, pin 2 the minus of all. Use plain
  light-emitting diodes, amber for the laser lamps. Wire the two laser lamps in parallel, with a 100 Ω resistor in the plus
  lead of each. The control processor can light them too (`LED_A`), to warn before a remote start. It cannot turn them off. The supplies drive both lamps directly, so
  they work even if a processor hangs.
- **Battery** (`BATTERY` on the power board). Use a 14.4 V lithium-ion pack of four cells in series with its own protection
  circuit. Two wires go to the plus pins and two to the minus pins. Tape a 10 kΩ thermistor (103AT type) to the pack and
  wire it to pins 4 and 5. Without it the charger does not charge. Charging runs at 1 A and stops at 45 °C.
- **Key** (`KEY` on the power board). The key is a cord plug with a wire loop inside, rated for 3 A or more, that
  joins pins 1 and 2 to pins 6 and 7. Pull it before you open the cover. The power lamp must go dark.
- **Flat cable** from `J30` to the card board: 24 ways, 0.5 mm pitch, contacts on the same side at both ends, gold-plated, 76 mm long (Molex 0150200253). The other type
  reverses the order of the wires.
- **Antenna.** Connect one of a type listed in the radio module's certificate. Keep the card board at least 20 mm from the
  laser and switch cables.
- **Programming.** Bridge `DEV BOOT` (JP5) with solder to load test programs through `DEBUG U31`. To load
  the first program over USB, hold `USB LOAD` while you switch the power on.

### Rules for the firmware

**Before every start.** A broken part can stay hidden until a second one breaks. These checks find the hidden faults
that matter most. If one fails, lock the lasers until someone has repaired the board.

1. With `LASER_EN` low, wait until `G_VMON`, `R_VMON` and `V_VMON` (PB13, PB14, PB15) all read under 0.3 V. If one stays
   higher, its electronic fuse is stuck on. That can be one bad solder joint on U71, U81 or U91.
2. `CLAMP_MON` (PC4) must be high with `LASER_EN` low, and low with `LASER_EN` high.
3. With `LASER_EN` low, `G_FLT`, `R_FLT` and `V_FLT` must all be high. If one is low, its line may touch `LASER_ARM`: they
   are neighbouring pins on the fuses. Confirm on the first board that these pins stay high while the fuse is off.
4. With `LASER_EN` low and the cover closed, `COVER_OK` and `COVER_MID` must both be low.
5. After the cover was open, `COVER_OK` and `COVER_MID` must have shown both switches open.

**Self-test of the cut-off, each time the cover has been open.** Hold all three `SET` lines at 0 V. While both cover
switches are open, raise `LASER_EN` for about twice the time a bypassed supply would need to pass 1 V. During the pulse
all three `VMON` must stay under 0.3 V, `COVER_OK` low and `CLAMP_MON` high. Then drop `LASER_EN`. If anything differs, lock.

**While a laser runs.** Its current must stay within 10% of what was asked, its supply within 1 V, all `FLT` lines
high, and `COVER_OK` and `COVER_MID` high. Anything else switches all lasers off and locks them.

**After power comes back** the lasers stay off until someone starts them. The setting `autostart`, off by default, is the
one exception: for instruments that run unattended it starts them again after a power cut of more than a minute.

**When the fan stops,** switch off the lasers and the pump, and stop charging (bit `EN_CHG` of the charger, register 0x0F).
With the charger still running, its chip would reach about 129 °C, over its limit of 125 °C.

These checks have limits. Two faults that both appear during one run are found only when the cover is next opened.
In three pairs of faults per laser, neither fault alone fails a check before the start. They come first in each
`analysis/laser_fault_pairs_*.txt`.
A solder bridge to a digital line that happens to be low during the checks can be missed.

The processor cannot see a broken Q72, Q82 or Q92, the transistors that hold each laser's setting at zero. Only the second
bench test below finds that.

**Fan.** `PC11` counts the turns. No pulses means that the fan is blocked: switch the lasers and the pump off and tell the
charger to stop (`CE` bit over I2C), then shut down. Otherwise the charger chip passes its limit of 125 °C and starts to protect itself. A high level
on `PB6` slows the fan, a low level runs it at full speed.

**Radio and buttons.** Both reach only the data processor. A start over the radio is allowed only after someone has
pressed button 1, which the control processor reads itself on `PC13`. No command can bypass the cover switches.

**Reading the sensors.** Use one trigger for all six receivers, circular buffers and an interrupt every 256 samples. At
start, check each channel with the converter's test pattern. Chip select realigns every reading.

### Bench tests of the cut-off, with no laser connected

Fit a 10 Ω resistor of at least 2 W in place of each laser, never the laser itself. Drive `LASER_EN` and all three `SET` lines high.

1. Open one switch. `TP71`, `TP81` and `TP91` must be below 0.5 V, and the three red LEDs dark.
2. Leave that switch open. Feed 5 V through another 10 Ω into `TP71`, then `TP81`, then `TP91`. The voltage across
   that laser's resistor must stay below 0.05 V. More means that its clamp has failed.
3. Close every switch, then open each cover switch alone. All three currents must stop each time, and the
   processor must read `COVER_OK` as low while `LASER_EN` is still high.
4. Switch the power off and open the switches. `TP9` to ground must read about 1 kΩ. 2 kΩ means that R53 or R54 is
   missing or badly soldered. With the power off, R55 and R56 must each read about 100 kΩ.
5. Power on, `LASER_EN` low, `J5` and `J6` unplugged. Connect 100 kΩ from pin 1 of `J6` to ground and measure across it.
   About 1.6 V is right. About 2.2 V means that R51 or R52 is shorted.

In simulation, test 2 gives at most 0.022 V on a good board and about 1.3 V with a failed clamp
(`analysis/laser_bench_tests.py`). Do not connect a laser if any of these tests fails.

### Fitting the sensor boards

Order six identical bare boards. For assembly use the matching `-bom.csv` and `-positions.csv` pair in
[`sensor-board/output/`](sensor-board/output/). Order one `ring`, one `45`, three `90-135-tilted` and one `violet`.
The shared schematic and assembly drawing show both bias paths. A direct KiCad export includes both resistors.
Regenerate the four pairs with `python sensor-board/assemblies.py` and KiCad 9 on the path.

| Sensor position | Sensor | R2 | C2 | Fit | Leave out |
| --- | --- | --- | --- | --- | --- |
| Ring, 12 to 18° | S5971 | 75 kΩ | 0.8 pF | R7 | R1, wire J2 |
| 45° | S5971 | 200 kΩ | 0.3 pF | R7 | R1, wire J2 |
| 90°, 135° and tilted | S5971 | 499 kΩ | 0.3 pF | R7 | R1, wire J2 |
| Violet | S12053-10 | 200 kΩ | 0.3 pF | R1, wire J2 | R7 |

- The ring and 45° boards must be equally fast (about 60 ns),
  because their signals are added to time the particles. C1 is fitted on all of them.
- **Never fit R1 and R7 together.** With J2 wired, this would feed current into the 5 V rail and could overload R1.
- Push the sensor `D1` down until its can sits flush on the board, then solder it from the back. There is no
  copper under the can, because it is joined to one of the pins.
- `J2` is a solder pad. Wire it by hand only on the violet board after checking that R7 is absent. The 184 V return runs through `J1`.
- The two holes take M2 screws and are 2.8 mm wide, so the board can be shifted to centre the sensor.
  Use washers of at most 4.5 mm: a larger one could touch the plug.

### Fitting the screen board

- Glue the board flat to the back of the screen (Azumo 11103-06), its lower edge level with the lower edge of the glass.
  The LED bar of the front light lies beside the board, 1 mm from it.
- The screen's flat cable folds round the lower edge into `J2`.
- The front light's flat cable leaves the lower edge near the corner. Lead it down 2 mm, fold it flat at 45 degrees, lead it along
  below the glass, fold it at 45 degrees again and push it up into `J3`. Lift the black bar of `J3` first, press it down afterwards.
  `J3` has contacts on both faces and the board accepts either polarity, so the cable works whichever face is towards the board.
- The maker marks the drawing of this front light as preliminary. Measure the cable and the LED bar on the part before you
  glue anything.

## Wiring the lasers

The board feeds each laser's plus lead (anode) and joins its minus lead (cathode) to ground. The thermistor on the
laser's holder goes between `TEMP` and the last pin.

| Laser | Plug | Laser plus (anode) | Laser minus (cathode) | Thermistor | The metal can is |
| --- | --- | --- | --- | --- | --- |
| Green, PLT5 520FB_P | `J71`, 5 pins | lead 2 to pins 1 and 2 | lead 1 to pin 3 | pins 4 and 5 | the **plus** |
| Red, ML101J25 | `J81`, 4 pins | lead 1 to pin 1 | lead 3 to pin 2 | pins 3 and 4 | the minus |
| Violet, SLD3237VF | `J91`, 6 pins | to pins 1 and 2 | to pins 3 and 4 | pins 5 and 6 | find out with the test below |

The green and red leads are from the makers' data sheets, with the lead numbers of their drawings. For the violet laser
no drawing with the leads could be opened, so its leads have to be measured.

- **Green, lead 3** is a small light sensor inside the can. The board has no input for it. Cut it short and cover it with
  heat-shrink tube. A loose wire on it could feed the laser past the cover switches.
- **Red, lead 2** is not connected inside. Cut it short too.
- **Green can.** It is live: it carries the laser's plus. Its metal holder must be insulated from the arm, the screws
  and every other metal part. With the plug out, measure from the can to the housing: more than 1 MΩ. A supply wire that touches this can
  would light the laser with a cover open, so keep the supply, pump and lamp cables away from it and tie them down.
- **Red can.** It is the minus, which is ground. It may touch the housing.
- **Test every laser before soldering**, with a grounded wrist strap on. Connect a small silicon diode (1N4148) across the two
  leads under test, so that the laser never sees more than 0.7 V the wrong way round. Feed the leads from 5 V through a
  10 kΩ resistor, 0.4 mA at most, and measure the voltage across the laser. Laser plus on the feed and minus on ground, with the
  1N4148's ring on the feed side: red reads about 1.6 to 2.2 V, green and violet about 2.3 to 3.5 V. Turned round, or on the
  light sensor of the green laser, it reads about 0.7 V or less. This also tells which violet lead is the plus. Then check with a meter
  which lead has no resistance to the can.
- If the violet can turns out to be the plus, treat it like the green one.

## Repeating the simulations

The laser simulations need `ngspice`, the rest Python with numpy and scipy, or a C++ compiler.
Run from this folder:

```
kicad-cli sch export netlist -o main-board.net main-board/main-board.kicad_sch
python3 analysis/laser_bridges.py main-board/main-board.kicad_pcb 0.35 bridges.json   # KiCad's Python
SUPPLY=17 python3 analysis/laser_faults.py green main-board.net bridges.json          # or red, violet; 11 to 17 V
SUPPLY=17 NINE=17 python3 analysis/laser_faults.py green main-board.net bridges.json  # with a broken 9 V converter
python3 analysis/power_off.py
python3 analysis/board_copper.py main-board/main-board.kicad_pcb copper.json          # KiCad's Python
python3 analysis/board_heat.py copper.json analysis/board_powers_heat_pad.json out
SUPPLY=12 python3 analysis/laser_pair_search.py green main-board.net bridges.json analysis/laser_faults_green.txt pairs.txt   # two faults at once
SUPPLY=12 python3 analysis/laser_pairs.py green main-board.net bridges.json pairs.txt                                       # which check finds each bad pair
kicad-cli sch export netlist -o power-board.net power-board/power-board.kicad_sch
python3 analysis/laser_bridges.py power-board/power-board.kicad_pcb 0.35 power-bridges.json all   # KiCad's Python
python3 analysis/power_faults.py power-board.net power-bridges.json
python3 analysis/board_copper.py power-board/power-board.kicad_pcb power-copper.json  # KiCad's Python
python3 analysis/power_board_heat.py power-copper.json analysis/power_board_heat.json
```
