# OpenOPC Nano firmware

The program for the small processor on Nano's board (STM32G431CB). It counts particles and sizes them by their scatter, keeps the
laser's light and the air speed steady, and sends results over the plug's serial lines and over USB.

Its tests run on simulated electronics and on an emulated processor. Go through the
[checks on a new board](#checks-on-a-new-board) before the laser is soldered in.

The code that finds, sizes and reports particles is shared with [OpenOPC Light](../../firmware/). This folder holds what is
different: the laser, the fan, the size table, the commands and the pins.

## Try it without hardware

Needs CMake and a C compiler. From this folder:

```sh
cmake -B build/host && cmake --build build/host
ctest --test-dir build/host -j4
```

## Build and load

Install `arm-none-eabi-gcc` with newlib. The first build downloads three libraries at fixed versions, the same as
[for Light](../../firmware/README.md#outside-code).

```sh
cmake -B build/board -DCMAKE_TOOLCHAIN_FILE=../../firmware/board/arm-gcc.cmake
cmake --build build/board
```

**Open the loop (pins 7 and 8 of the plug) before loading a program.** The laser is soldered in, and the chip's built-in
loader uses some of the pins of the laser circuit.

1. Take the power away, and make sure that pins 7 and 8 are not joined.
2. Join the test pads TP5 (BOOT0) and TP1 (3.3 V), and plug in USB.
3. `dfu-util -a 0 -s 0x08000000:leave -D build/board/nano.bin`
4. Take the power away, remove the wire from TP5, plug in USB and check that `status` answers.
5. Take the power away again and join pins 7 and 8.

A debugger on TP2 (SWDIO), TP3 (SWCLK), TP4 (NRST) and TP6 (ground) works too, also with the loop open. Settings are kept in
the last 4 KB of the program memory and survive loading.

## Commands

The serial lines run at 115200 baud, 8 data bits, no parity. USB shows up as a serial port. Each command is a line of text
and each answer a line of JSON. Commands are taken from both, the answer goes back to where the command came from, and
results go to both.

| Command | What it does |
| --- | --- |
| `start`, `stop` | Fan, laser, settling, then one result every `interval` seconds |
| `status` | All readings, and why the laser is off |
| `laser setup MA` | Laser alone at a fixed current, to find the light to store |
| `laser store`, `laser clear` | Remember today's light and stray light, or forget them |
| `laser on`, `laser off` | Hold the stored light, with all checks |
| `laser focus` | 8 mA for the focus gauge, too little for laser light. Stops after 10 minutes |
| `laser test MA resistor` | For a 100 ohm resistor in place of the laser. Stops if the laser's photodiode gives a signal |
| `fan on`, `fan off` | |
| `pulses off`, `list`, `raw` | Send every pulse; `raw` adds its samples and needs USB |
| `burst` | 1024 samples in a row, 1 ms |
| `get`, `set NAME VALUE`, `save`, `defaults` | Settings. `save` keeps them after power-off |

Settings can't be changed while the laser is on. Give plain numbers: `20mA` is refused.

After the lid was opened, the program checks that both lid switches really opened. If one did not, it refuses to start, also
after a power cut, until one opening shows both. A new board starts out this way: open and close the lid once before the first
start. Opening the host's loop needs nothing afterwards but a new `start`. The program sees the loop only once the laser has been
switched on. A loop that opens and closes again during the 3 s fan run after `start` does not cancel that start, so a device should
send `stop` when its door opens.

## Set up a new module

Do this once, at 20 to 25 °C, with the lid closed and **after** the checks 1 to 8 below. Every laser is a little different, so
the module has to learn its own.

**Lid on and seams sealed. Wear [verified laser eyewear](../../SAFETY.md#nano-and-micro-eyewear) covering at least 645–660 nm at OD 2 or higher. Don't look into the inlet, and put nothing shiny in it.**

1. **Start with R36 left empty.** The electronics then allow 22 mA at most.
2. `laser setup 12`, then 2 mA more at a time. While the laser is on, a new `laser setup` changes the current. Once laser
   light has begun, `status` shows `laser_threshold_ma`, the current at which it began (18.5 mA is typical).
   If there is none at 22 mA, stop, fit 10 kohm as R36, send `set laser_ohm 1304` and go on in steps of 1 mA. If there is
   none at 25 mA, stop: check the wiring.
3. **Choose R36 for this laser.** The usual light needs 5 mA above the threshold, and a warm laser needs up to 6 mA more. For
   a threshold of 18.5 mA that is 29.5 mA. The limit in mA is 33300 divided by R35 and R36 in parallel, in ohm:

   | Threshold | Limit | R36 | `laser_ohm` |
   | --- | --- | --- | --- |
   | 14 mA | 25 mA | 12 kohm | 1333 |
   | 16 mA | 27 mA | 6.8 kohm | 1229 |
   | 18.5 mA | 29.5 mA | 4.7 kohm | 1137 |
   | 20 mA | 31 mA | 3.9 kohm | 1083 |
   | 22 mA | 33 mA | 3.0 kohm | 1000 |

   Take the power away, fit it, and `set laser_ohm` to the value in the table. **Never fit less than 3.0 kohm.** A laser that begins
   above 22 mA is not used.
4. `laser setup` again, at the threshold plus 5 mA. Wait 5 s, then `laser store`, `laser off`, `save`.

   Then switch the laser on again (`laser on`) and measure around the module and above the inlet with a laser power meter that
   reads down to 0.01 mW. **Every reading must be below 0.2 mW.** Until then, keep the glasses on.
5. `start`. Compare the air through the nozzle with a flow meter and correct `sheet_um`: new value = old value x real flow /
   reported flow. Then `set flow_calibrated 1`.
6. With calibration spheres, send `set particles 0` and correct `size_scale` until the size is right. Then `set particles 1`,
   `set size_calibrated 1` and `save`.

Until steps 5 and 6 are done, every result says so.

## How it works

**Laser.** It is off after power-up and after every stop, and only a new command brings it back. Before each start the program
checks that all lines read what they should, with the enable line low and with it let go. The current then rises in small
steps. The laser's own photodiode shows where laser light begins and how fast it grows, and both must be near the stored
values.

After that the program holds the light, not the current. At a fixed current a warm laser would lose most of its light: laser light
begins at about 18.5 mA at 25 °C, but at 30 mA at 70 °C. A current that is allowed to rise is also a risk, so it is limited three
times: by R35 and R36, by the stored current plus 6 mA, and by the module's warmth. The laser may have 1.5 mA more than at setup,
and 0.25 mA for each degree.

The laser goes off, and stays off, when

- the lid or the loop opens. The switches do this without the program, and the program makes sure that closing them does not
  bring the light back. A lid opened while the fan starts up ends that start;
- the current is above its limit, or is not what was asked for;
- the light is 1.3 times the stored value, jumps by 25%, or falls below half;
- there is no signal from the laser's photodiode 3 mA above the stored threshold;
- the stray light on the detector jumps by 30%, or is far more than was stored;
- the processor is above 60 °C, or the detector's samples stop;
- a line of the laser circuit reads what it can't.

A watchdog resets the chip if the program hangs for 250 ms, and that lets the enable line fall.

**Air speed.** There is no flow meter. A particle crosses a sheet of light of known thickness, so the length of its scatter signal gives its
speed. The fan is then adjusted to hold 1.1 m/s. Only particles below 1.5 µm are used, because larger ones overshoot in
the jet and cross the light faster than the air. This needs particles: in very clean air the fan stays where it was, and after
one minute without a new air speed the results carry a warning.

The fan has two wires and no speed signal. It gets 4.4 V for the first second, because a small fan can need more voltage to
start than to run, and 3.4 V (`fan_v`) until the air speed is known. If the fan is stuck, the few particles that drift through the light take
much too long, and the results say that the air stands still. In clean air a stuck fan can't be told from an absence of particles,
and the warning names both.

**Size.** The height of a scatter signal is compared with a table for outdoor particles, and corrected for the present light. There are
four wide classes, 0.35 to 1, 2.5, 5 and 10 µm, and `above` counts the rest. Between 0.45 and 0.9 µm the signals hardly differ in
height, so there is no class edge there.

### PM1, PM2.5 and PM10

These are in µg per m³ of air. Every particle gets a size, and the program adds up the mass of a ball of that size. PM10 is defined by an inlet that lets half of the 10 µm particles through. That size is "aerodynamic": it belongs to a
water drop that falls equally fast. Denser particles reach it earlier, at 7.8 µm for 1.65 g/cm³. The inlet and the nozzle lose
8% of the small particles and 47% at 7.8 µm, and the program adds them back. This holds for a module with its openings sideways,
in still air. Draughts of 0.3 m/s change it by about a tenth.

- `density` is assumed, 1.65 g/cm³ unless you `set density`. If the real one is 10% higher, so is the mass.
- **Particles below 0.35 µm are not seen, and their mass is missing.** That matters little for dust, but in smoke and exhaust
  they hold half of the mass or more. `unseen_mass` can stand in for them. It is 0, which adds nothing. Compare with a trusted
  PM2.5 instrument in the same air, and set it to (its PM2.5 - Nano's PM2.5) / Nano's PM1. It holds only for that kind of air.
- **PM10 needs time.** Nano draws only 0.3 cm³ of air per second, and a few large particles carry most of PM10. `pm10_error`
  is the counting error (one standard deviation). In one minute it can be as large as the value, so there are also `pm1_hour`,
  `pm2_5_hour`, `pm10_hour` and `pm10_hour_error`, over the last hour. `hour_minutes` tells how much of the hour is in them.
- In humid air particles hold water, and Nano weighs that too. Reference instruments dry the air first.

| Folder | Content |
| --- | --- |
| `core/` | Laser rules, fan, settings, commands, the numbers of Nano's amplifier |
| `board/` | Pins, converters, both ports. A new board should need changes only here |
| `bench/` | A separate program that tries to defeat the lid switches, for use with a resistor only |
| `tests/` | The simulated module and the tests |
| `tools/` | Maker of the size table |

## What the simulation shows

These numbers show that the code does what it should with calculated signals. They are not measurements.

- **Laser faults.** 16 tests with a wrong current, a stuck switch, a stuck sense line, a broken photodiode wire, stray light, heat and
  more. The laser went off, or never came on. In four runs of over 2 simulated hours with random commands and faults it never
  came on without a new command, and no limit was passed.
- **Steady light.** 5.05 mW at the start at any temperature from 0 to 50 °C. At 58 °C the current limit is reached and the light falls to 86%;
  the sizes are corrected for that.
- **Counting.** 997 for 1000 particles per cm³. No false counts in 60 s of filtered air.
- **Air speed.** Held at 1.10 m/s with fans that pull 72 to 140% of the expected air. A simulated fan that needs 4 V to start runs at
  2.1 to 3.1 V afterwards, and a stuck one is reported.
- **PM values** in made-up air, for particles of four kinds (`tests/chain_test.py`). True values count all particles, also unseen ones:

  | Air | PM10 true | PM10 reported | PM2.5 true | PM2.5 reported |
  | --- | --- | --- | --- | --- |
  | City | 45 | 31 to 40 | 14 | 6 to 8 |
  | Smoke | 109 | 53 to 74 | 109 | 53 to 73 |
  | Desert dust | 555 | 408 to 544 | 29 | 26 to 27 |

  So PM10 comes out 13 to 31% too low in city air, and PM2.5 only about half as high as it is: use PM10. The calculation is for still
  air and openings that point sideways. With the inlet pointing down or in wind, more of the large particles are lost, and PM10
  reads lower. It is also without counting errors, with `unseen_mass` 0, and with a density that is known. In city air chance
  alone adds about 35% in one minute and 5% in one hour.
- **Sizes**, with scatter signals calculated by [`counting_test.py`](../analysis/counting_test.py) and passed through the amplifier of the schematic: of particles
  of 0.4 to 7 µm, none came out more than one class off. Those near a class edge can land in the next one: of 2 µm particles, 60
  to 100% were in the right class, depending on what they are made of. The full table is in
  [`tests/chain_test_output.txt`](tests/chain_test_output.txt).
- **The compiled program on an emulated processor** (`tests/emulate.py`): start, lid check, laser setup, saving, measuring, an opened lid
  and a power cut. It never used more than 2.2 KB of the 6.4 KB left for its stack. The parts of the chip around the processor are simple
  stand-ins there, and USB is left out, so this finds crashes and forgotten settings, not wrong assumptions about the chip. The answers are in
  [`tests/emulate_output.txt`](tests/emulate_output.txt).
- The program takes 75 KB of the 124 KB set aside for it and 31 of 32 KB of main memory.

## Checks on a new board

**The laser is not fitted in steps 1 to 8.** A 100 ohm, 1/4 W resistor sits in its place, between pads 2 and 3 of J3. The program
`interlock_test.bin` in step 3 drives the laser lines on purpose and must never be loaded on a board with a laser.

1. **Ports.** `status` answers on the serial lines and on USB. The time in the results should agree with a clock to 1%: the chip
   uses its internal oscillator, and that error goes straight into the air speed.
2. **Laser lines at rest.** Lid closed, loop joined: the voltage across the resistor must stay below 0.1 V through power-up, reset and
   loading a program. Here the loop may stay joined while you load, because only the resistor is there.
3. **Switches.** Load `interlock_test.bin`. The lamp blinks for 5 s, then it is steady and the program drives the lines the wrong way.
   First the control: with the lid closed and the loop joined there must be at least 2 V across the resistor. Without
   it, a dead board would pass this test. Then go through tests 1 to 3 of ["Tests for builders"](../README.md#tests-for-builders-before-the-laser-is-fitted).
   A reading counts only while the lamp is steady: the program stops after 10 minutes. Repeat the control at the end.
4. **The normal program and the switches.** Load `nano.bin` and use `laser test 15 resistor`. Opening either switch or the loop must stop
   the current, and closing it must not bring it back. `status` names the reason.
5. **Current.** Compare `laser_ma` with a meter at 8, 15 and 20 mA.
6. **Watchdog.** Halt the program with the debugger while the resistor carries current. The current must stop within 0.3 s.
7. **Processor time.** `status` must answer without delay while `pulses list` runs in smoky air, and `pulses_lost` must stay 0.
   By count of instructions, finding particles takes about half of the time, and more in dense smoke.
8. **Memory.** `save`, take the power away, `get`. Hold one lid switch down while the other opens: `laser test` must then refuse, also after
   a power cut, until both have opened. Then cut the power many times during `save`. The module must start every time.
9. **With the laser:** the steps under [Set up a new module](#set-up-a-new-module). Then watch `light` in the results while the module
   warms up. It should stay within 2% of 1. Take a `burst` in clean air and look for flicker, for steps every 1 ms, and at `noise_na`
   (0.026 nA expected).
10. **Fan.** Send `fan off` and `fan on` ten times, cold and warm: it has to turn every time. Check `air_speed` with the module mounted as it will be used, also with an inlet that is half covered.

The USB id 1209:0001 is for testing only and has to be replaced before anyone sells or hands out boards.
