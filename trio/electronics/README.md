# OpenOPC Trio electronics

> **Not built, not tested, do not order yet.** Every result below comes from drawings and
> simulation. The laser circuit still waits for its safety check on paper, and no independent
> laser safety specialist has looked at it. The lasers are class 3B and can injure an eye instantly.
> There is no firmware yet.

Two boards, drawn in KiCad 9.

- `main-board/`: 120 × 90 mm, 6 layers, 482 parts. Three laser drivers with a shared cover-switch
  chain, six fast signal inputs, pump supply, sensor supply, air and flow sensors, memory card,
  clock and a Raspberry Pi Pico 2 on sockets.
- `sensor-board/`: 2 layers, one light sensor with its amplifier. The instrument needs six.
- `analysis/`: the simulations, each with its output.
- `trio.kicad_sym`, `trio.pretty/`, `trio.3dshapes/`: symbols, footprints and simple bodies.

Each board's `output/` folder holds a schematic PDF, assembly drawing, parts list, part positions,
factory files (`-gerbers.zip`) and a 3D model.

## How it works

Each sensor board turns light into a voltage. On the main board every signal passes a 1 MHz filter
and is measured 3 million times a second with 16 bits. All six channels are measured at the same
moment, so the flight times between the lasers can be compared. The Pico collects the fast signals.
The STM32 processor runs the lasers, the pump, the sensors and the clock.

Each laser has two current limits that work without the processor. The power for all three lasers
passes three electronic fuses that share one enable line, and that line runs through every cover
switch. If any switch opens, all three lasers lose power. A small photodiode behind the beam trap
(`MONITOR` plug) lets the firmware measure each laser in turn and correct its current.

## What was tested

| Test | Result |
| --- | --- |
| Electrical and design rules, both boards | passed: no errors, nothing unconnected. The main board keeps 7 harmless warnings, mostly about printed labels |
| Signal filter | passed: 0.96 to 1.08 MHz over 200 boards with random part errors, 5% overshoot |
| Sensor supply | passed: 99 to 184 V, 98% of the way in 0.33 s, never above 187 V, ripple under 0.1 mV at the plug |
| 12 V, 9 V, 6 V, 5 V and pump supplies | passed: 0.9 A from 12 V in normal use, 1.6 A at most |
| One broken part or one solder bridge, about 370 cases for each laser | passed: at most 2.7 mA with a cover switch open. The lasers need tens of mA to start |
| Two faults at once | not finished |
| Heat in 58 °C air | passed **only with the heat pad**. Without it the Pico gets too hot |
| Laser safety check on paper | not done yet |
| Anything on a real board | nothing yet |

The parts lists name two parts for the signal amplifier and for the sensor supply chip. Either fits.

The simulations use simple part models. They show logic, currents and average heat. They do not
show part damage or radio noise.

**A damaged cable can still defeat a switch.** If a wire of the switch chain or a laser's plus wire
touches a supply wire, the lasers can stay on with a cover open. Keep the switch cables and the
laser cables in their own sleeves, away from everything else.

With everything closed, one broken part can raise a laser's current above its set limit: to about
220 mA for green and red, and 344 mA for violet. This can destroy the diode.

## Before ordering

- Print the footprints 1:1 and lay the real parts on them, above all the pressure sensor `U33`.
  Its footprint was worked out from a drawing, and which port is high pressure is a guess.
- Use a 6-layer board, 1.6 mm, with 0.25 mm holes, 0.125 mm gaps and tracks.
- Buy a CR1220 cell that is rated to 85 °C. The board gets to about 70 °C there on a hot day.

## Before building

- **Heat pad.** The bare copper strip on the back (x 8 to 22 mm, y 28.5 to 81 mm from the top left
  corner, seen from the front) must touch the metal plate through a soft, electrically insulating
  pad: 2.5 mm thick, at least 3 W/m/K. Fill the last 0.1 mm with a thin layer of non-conducting heat putty. Do not use a
  thicker pad: it would bend the board by about 0.3 mm and could crack parts. Leave a gap around the pins of `JP7`.
- **Pins on the back.** The plate sits 2.6 mm behind the board. Trim every pin to under 1.5 mm. Trim the
  184 V plug `J17` to 1 mm and cover its joints with insulating tape.
- **184 V.** The sensor supply stays charged for a while after power-off. Do not touch it. Its copper keeps at
  least 0.45 mm from all other copper on every layer, set by the rule "184 V parts keep 0.45 mm from everything
  else" in `main-board.kicad_dru`. That relies on the solder mask, so clean flux off this corner of the board.
- **Current jumpers.** `FULL G`, `FULL R` and `FULL V` stay off for the first tests and for aiming. The
  current limits are then about 67, 71 and 92 mA instead of 133, 150 and 287 mA.
- **Laser plugs.** Green has 5 pins, red 4 and violet 6, so they cannot be swapped.
- **Switch plugs.** One cover switch goes to `SW1` (J3) and the other to `SW4` (J6). Only `SW2` (J4) and `SW3` (J5) may
  get a plug with a wire bridge. The processor can tell `SW4` apart from the others, so this order lets it notice a
  switch that sticks. If any plug is missing, no laser runs.

### What the firmware must check before every start

A broken part can stay hidden until a second one breaks. These checks find the hidden faults that matter most.
None of this is written yet.

1. With `LASER_EN` low, wait until `G_VMON`, `R_VMON` and `V_VMON` (PB13, PB14, PB15) all read under 0.3 V. If one stays
   higher, its electronic fuse is stuck on. That can be one bad solder joint on U71, U81 or U91.
2. `CLAMP_MON` (PC4) must be high with `LASER_EN` low, and low with `LASER_EN` high.
3. After the cover was open, `COVER_OK` and `COVER_MID` must have shown both switches open.
4. If any check fails, keep the lasers off until a person has looked.

While a laser runs, switch everything off if its measured current is more than 10% above what was asked for.

### Fitting the sensor boards

| Sensor position | Sensor | R2 | C2 | Fit | Leave out |
| --- | --- | --- | --- | --- | --- |
| Ring, 12 to 18° | S5971 | 75 kΩ | 0.8 pF | R7 | R1, wire J2 |
| 45° | S5971 | 200 kΩ | 0.3 pF | R7 | R1, wire J2 |
| 90°, 135° and tilted | S5971 | 499 kΩ | 0.3 pF | R7 | R1, wire J2 |
| Violet | S12053-10 | 200 kΩ | 0.3 pF | R1, wire J2 | R7 |

The parts list shows the 499 kΩ version. The ring and 45° boards must be equally fast (about 60 ns),
because their signals are added to time the flashes. C1 is fitted on all of them. Never fit R1 and R7 together: that would put the 184 V
supply on the 5 V parts.

## Repeating the tests

The laser tests need `ngspice`, the rest Python with numpy and scipy, or a C++ compiler.
Run from this folder:

```
kicad-cli sch export netlist -o main-board.net main-board/main-board.kicad_sch
python3 analysis/laser_bridges.py main-board/main-board.kicad_pcb 0.35 bridges.json   # KiCad's Python
python3 analysis/laser_faults.py green main-board.net bridges.json                    # or red, violet
python3 analysis/board_copper.py main-board/main-board.kicad_pcb copper.json          # KiCad's Python
python3 analysis/board_heat.py copper.json analysis/board_powers_heat_pad.json out
```
