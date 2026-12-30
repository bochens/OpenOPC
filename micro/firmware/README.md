# OpenOPC Micro firmware

The program for the processor on Micro's main board (STM32G474CE). It counts particles and sizes them by their scatter, keeps the laser's light
steady, and writes results to a memory card, to the host's serial lines and to USB.

Its tests run on simulated electronics and on an emulated processor. Go through the
[checks on a new board](#checks-on-a-new-board) before the laser is plugged in.

It is written for the board with the 8-pin host plug, whose pins 7 and 8 are the host's loop, and with the battery-backed clock.
The air's temperature comes from a thermistor at an opening of the case, the pressure from a sensor on the board.

The code that finds, sizes and reports particles is shared with [OpenOPC Light](../../firmware/). This folder holds what is
different: the laser, the third signal, the air speed, the memory card, the size table, the commands and the pins.

## Try it without hardware

Needs CMake and a C compiler. The first build downloads FatFs, which writes the files on the card. From this folder:

```sh
cmake -B build/host && cmake --build build/host
ctest --test-dir build/host -j4
```

## Build and load

Install `arm-none-eabi-gcc` with newlib. The first build downloads its [outside code](../../THIRD_PARTY.md) at fixed versions.

```sh
cmake -B build/board -DCMAKE_TOOLCHAIN_FILE=../../firmware/board/arm-gcc.cmake
cmake --build build/board
```

**Unplug the laser (J6) before loading a program.** The chip's built-in loader uses some of the pins of the laser circuit.

1. Take all power away, from USB and from the host plug, and unplug J6.
2. Join the test pads TP11 (BOOT0) and TP10 (3.3 V), and plug in USB.
3. `dfu-util -a 0 -s 0x08000000:leave -D build/board/micro.bin`
4. Take the power away, remove the wire from TP11, plug in USB and check that `status` answers.
5. Take the power away again and plug in J6.

A debugger on TP7 (SWDIO), TP8 (SWCLK), TP9 (NRST) and TP6 (ground) works too, also with J6 unplugged. Settings are kept in the program
memory and survive loading.

## Commands

The serial lines run at 115200 baud, 8 data bits, no parity. USB shows up as a serial port. Each command is a line of text
and each answer a line of JSON. The answer goes back to where the command came from, and results go everywhere.

| Command | What it does |
| --- | --- |
| `start`, `stop` | Fan, laser, settling, then one result every `interval` seconds |
| `status` | All readings, and why the laser is off |
| `laser setup MA` | Laser alone at a fixed current, to find the light to store |
| `laser store`, `laser clear` | Remember today's light, current and stray light, or forget them |
| `laser on`, `laser off` | Hold the stored light, with all checks |
| `laser focus MA` | JP1 off: 16 mA at most, for 30 s, to focus the laser. A diode that starts to shine only above 16 mA (the data sheet allows up to 20) shows nothing here: take another one. Only with the cover closed. Turn the focus wheel only with the power unplugged |
| `laser test MA resistor` | For a 47 ohm resistor in place of the laser. Stops if it sees a laser |
| `fan on`, `fan off` | |
| `flow CM3_S` | While measuring: what a flow meter shows at the inlet |
| `time SECONDS` | Set the clock, in seconds since 1970 (`date +%s`). It keeps the time without power, on its own small battery |
| `pulses off`, `list`, `raw` | Send every pulse; `raw` adds its samples and needs USB |
| `burst` | Some samples of all three signals in a row |
| `get`, `set NAME VALUE`, `save`, `defaults` | Settings. `save` keeps them after power-off |

Settings can't be changed while measuring. Give plain numbers: `20mA` is refused.

**Memory card.** If a card is in the slot (FAT32, up to 32 GB), every result and every message is also written to a file, `OPC00001.TXT` and so
on, a new one after each power-up. No computer is needed. Data reach the card every 10 s, so a power cut costs 10 s at most. A
card that is missing, full or broken stops nothing: a message says so, and the program tries again every 10 s.

**Clock.** Results and messages carry the time as `unix_s` and `utc`. Until the clock was set once, or after its battery ran empty, both
are empty and each result says "clock not set". `time_s` counts from the last power-up in any case.

**Air.** `air_c` is the temperature at the opening of the case, `board_c` that of the board, and `pressure_hpa` the air pressure. The board warms the
thermistor a little. The setting `board_warmth` (0.06) takes that off again. If a sensor does not answer, its values are `null`, a warning says so, and
the counting goes on. From 75 °C on the board, until it is below 70 °C, every result says "too hot", and the card is written only once every 10 s, or
sooner if the 8 KB kept for it are nearly full. This spares the clock's battery, which takes 85 °C at most.

**The host's loop.** Pins 7 and 8 of the host plug must be joined, or the laser gets no power. A device can run this loop through a
switch at its own door. When the loop opens, the laser goes off and the message says so. Closing it does not bring the laser back: the
host sends `start` again. The program sees the loop only once the laser has been switched on. A loop that opens and closes again during the 3 s
fan run after `start` does not cancel that start, so a device should send `stop` when its door opens. Micro's cover can stay on. The board has a line that tells the loop from the
switches. If that line itself is broken, the laser stops and the cover must be opened once before it may start again.

**Starting by itself.** With `set autostart 1` and `save`, the instrument starts to measure 5 s after the power comes on. **This switches the
laser on without a command**, so it is off by default. Set it only after step 4 of the [setup](#set-up-a-new-instrument), when every
reading was below 0.2 mW. All checks still apply, and after a stop it does not try again. It does not start by itself after the watchdog
has reset the chip, because then something was wrong.

After the cover was opened, the program checks that its switches really opened. If one did not, it refuses to start, also after a
power cut. A new board starts out this way: open and close the cover once before the first start. A stuck
front switch is noticed when the cover comes off, because the trap's switch stays closed. **A stuck trap switch goes unseen.** The
photodiode at the trap should then still stop normal use, but don't rely on it: test each switch by hand, as in step 3
[below](#checks-on-a-new-board), and again whenever the trap has been out.

## Set up a new instrument

Do this once, at 20 to 25 °C, with the cover on and **after** the checks 1 to 9 below. Every laser is a little different, so
the instrument has to learn its own.

**Cover on and trap in place. Wear [laser eyewear](../../SAFETY.md#nano-and-micro-eyewear) marked for at least OD 2 over 645–680 nm. Don't look into the inlet, and put nothing shiny in it.**

1. Fit JP1. The electronics then allow 35 mA at most. Send `laser setup 10`, then 2 mA more at a time. While the laser is on, a new
   `laser setup` changes the current. Once laser light has begun, `status` shows `laser_threshold_ma`, the current at which it
   began (11 mA is typical). If there is none at 24 mA, stop: check the laser, and the photodiode at the trap.
2. Set the threshold plus 10 mA. By the diode's data sheet this gives 4 to 10 mW, usually 7.5 mW. **10 mW is the diode's limit**, so the program goes no higher
   than 10.5 mA above the threshold.
3. Let the laser and the box warm up for ten minutes, and send `laser setup` once more with the same current. Then `laser store`, `laser off`, `save`. In normal use the program never
   sets more than this stored current. A laser that is later warmer than at this step gives less light, and the sizes are corrected for it.
4. Switch the laser on again (`laser on`) and measure around the box and above the inlet with a laser power meter that
   reads down to 0.01 mW. **Every reading must be below 0.2 mW.** Until then, keep the glasses on.
5. `start`, in ordinary room air. Once the results show `scatter_us`, hold a flow meter to the inlet and send `flow` with its reading in cm³/s. From
   then on the air is worked out from the length of the scatter signals. `save` after `stop`.
6. With calibration spheres, send `set particles 0` and correct `size_scale` until the size is right. Then `set particles 1`,
   `set size_calibrated 1` and `save`. In humid air, above about 75% relative humidity, `set particles 2` picks the table for moist particles.

Until steps 5 and 6 are done, every result says so.

## How it works

**Laser.** It is off after power-up and after every stop, and only a new command brings it back (or `autostart`, see above). Before each start the program
checks that all lines read what they should. The current then rises in small steps. A photodiode beside the light trap sees a
faint reflection from the trap's black glass. It shows where laser light begins and how fast it grows, and both must be near the
stored values.

After that the program holds the light steady by small changes of the current, but never above the stored current. The laser goes off, and stays off, when

- a switch or the host's loop opens. They do this without the program, and the program makes sure that closing them does not bring
  the light back. A cover opened while the fan starts up ends that start;
- the current is above its limit, or is not what was asked for;
- the light in the trap falls below half of the stored value, or jumps by 25%. This takes 30 ms;
- the stray light on the detector jumps, or is far more than was stored;
- the laser's holder is below -5 °C or above 55 °C, or its temperature sensor is missing;
- the detector's samples stop, or a line of the laser circuit reads what it can't.

A watchdog resets the chip if the program hangs for 250 ms, and that lets the enable line fall. The photodiode at the trap does not
protect eyes: it only shows that the light still arrives where it should. While the current rises, for up to 3.5 s, the light in the trap is not watched closely.

**Three signals.** The brightest scatter signal is 10,000 times as bright as the faintest. One amplifier signal serves up to 0.12 µA of photocurrent (particles
up to about 6 µm), the second up to 0.63 µA, and the third beyond. `core/merge.c` joins the last two.

**Air.** The fan is only on or off, and there is no flow meter. A particle crosses a sheet of light of known thickness, so a longer scatter signal means slower
air. The median signal length of 0.35 to 1 µm particles is compared with the one stored by the command `flow`. This needs
500 particles. Until the first estimate, results use the stored flow and `flow_age_s` is `null`. After that, `flow_age_s`
counts seconds since the last pulse used in the estimate. At 60 s the result warns that the flow and concentrations
use an old estimate. Check the fan before interpreting a low count. The `flow` command requires a fresh estimate.

**Size.** The height of a scatter signal is compared with a table for outdoor particles or, on request, for moist ones, and corrected for the present light. Balls of 0.41 to 0.54 µm all give the same
light in this design. No program can sort them, so there is one class from 0.37 to 0.60 µm, and **no edge at 0.5 µm**. There are 13 classes up to 37 µm. No class is narrower than two
sizes that the [sizing test](../../checks/sizing/SIZING.md) can tell apart 90% right. Larger particles are counted in `above`.

| Folder | Content |
| --- | --- |
| `core/` | Laser rules, signals, air, memory card, settings, commands, the numbers of Micro's sensor board |
| `board/` | Pins, converters, both ports, card and air sensor. A new board should need changes only here |
| `bench/` | A separate program that tries to defeat the switches, for use with a resistor only |
| `tests/` | The simulated instrument and the tests |
| `tools/` | Maker of the size table |

## What the simulation shows

These numbers show that the code does what it should with calculated signals. They are not measurements.

- **Laser faults.** 19 tests with a wrong current, stuck switches and lines, the host's loop opened at any moment, a missing or misleading trap photodiode, stray light, heat and
  more. The laser went off, or never came on. In four long runs with random commands and faults it never came on without a new
  command, and no limit was passed. During setup the photodiode at the trap may be nearly dead. The program then stops at 28 mA, which is 23 mW with
  the strongest diode of the data sheet. With all 27 combinations of the best and worst values of the diode's data sheet, the light never passed 10.0 mW.
- **Memory card.** The files were read back by a computer's own tools. A missing, full or broken card, and one pulled out while writing, did not disturb the counting.
- **Particles through the real circuit** (`tests/chain_test.py`): the light of each particle from the [sizing test](../../checks/sizing/SIZING.md),
  the response of the sensor board from its schematic, and this program. The full list is in [`tests/chain_test_output.txt`](tests/chain_test_output.txt).
  - 92% of 0.30 µm particles are found, 64% at 0.28 µm and 9% at 0.25 µm.
  - At the tested sizes from 0.35 to 35 µm, outdoor particles come out within 10% of their size on average, except that 0.5 µm reads 0.43 µm, for the reason above.
  - Made-up city air, smoke and dust are counted 8 to 13% too high above 0.3 µm. Many particles are just below 0.3 µm, and some of them look a little
    larger than they are. The volume of the particles from 0.3 to 2.5 µm, which PM2.5 follows, is 108% of the real one in city air, 127% in smoke and 101% in dust.
  - Particles that are not like the table shift the counts: -9% for moist ones and +26% for sulfate-like ones in the same air.
  - With the table for moist particles, moist air is counted like dry air: 13% too high, with 108% of the real volume. Of the moist 2.5 µm particles, 6% are sized wrong by more than a factor of 1.6.
  - In dust, only three quarters of the particles above 5 µm were counted there. The rest landed in smaller classes, because this dust absorbs some light.
  - No false counts in 5 minutes of air without particles.
  - After a very bright scatter signal the most sensitive signal needs 10 ms to recover. If particles above 20 µm come less than 2 ms apart, 10 to 20% false small counts appear with them.
- **The compiled program on an emulated processor** (`tests/emulate.py`): start, switch check, laser setup, saving, measuring, card, air sensor, an opened cover, an opened loop,
  the clock, a restart by the watchdog and a power cut. The parts of the chip around the processor are simple stand-ins there, and USB is left out, so this
  finds crashes and forgotten settings, not wrong assumptions about the chip. The answers are in [`tests/emulate_output.txt`](tests/emulate_output.txt).
- The program takes 91 KB of the 124 KB set aside for it and 84 KB of 128 KB of main memory. By count of instructions, finding particles takes about 60% of the processor's time.

## Checks on a new board

**The laser is not plugged in for steps 1 to 9.** A 47 ohm, 1/4 W resistor sits in its place, between pins 1 and 3 of J6. The program
`interlock_test.bin` in step 3 drives the laser lines on purpose and must never be loaded on a board with a laser.

1. **Ports.** `status` answers on the serial lines and on USB. `time_s` in the results should agree with a clock to 1%. Set the clock with `time`, take
   the power away for a day and compare `utc`: 5 s off is normal. Its battery charges while Micro has power, and lasts about half a year without.
2. **Laser lines at rest.** Cover and trap closed, pins 7 and 8 of the host plug joined, JP1 fitted: the voltage across the resistor must stay below 0.1 V through power-up, reset and
   loading a program.
3. **Switches.** Load `interlock_test.bin`. The lamp blinks for 5 s, then it is steady and the program drives the lines the wrong way.
   First the control: with all three switches and the loop closed there must be at least 1.3 V across the resistor. Without it, a dead board would
   pass this test. Then open **each of the three switches by itself, and then the loop**: the voltage must fall below 0.1 V every time. A reading counts
   only while the lamp is steady: the program stops after 10 minutes. Repeat the control at the end.
4. **The normal program and the switches.** Load `micro.bin` and use `laser test 15 resistor`. Opening any switch or the loop
   must stop the current, and closing it must not bring it back. `status` names the reason. Open the loop 20 times: it must say "loop" every time,
   and a new command must be enough. After a switch it must ask for the cover.
5. **Current.** Compare `laser_ma` with a meter at 8, 15 and 30 mA. Without JP1, 30 mA must be refused.
6. **Watchdog.** Halt the program with the debugger while the resistor carries current. The current must stop within 0.3 s.
7. **Processor time.** `status` must answer without delay while `pulses list` runs in smoky air, and `pulses_lost` must stay 0.
8. **Memory card.** Try several makes. Pull the card out while it writes, and cut the power many times. The files must open on a computer.
9. **Settings.** `save`, take the power away, `get`. Hold the rear switch down while the others open: `laser test` must then refuse, also after
   a power cut. Then cut the power many times during `save`. The instrument must start every time.
10. **With the laser:** the steps under [Set up a new instrument](#set-up-a-new-instrument). Then watch `light` in the results while the box
    warms up. Take a `burst` in clean air and look for flicker, for steps every 1 ms, and at `noise_na` (0.05 nA expected).
11. **Air.** Cover the inlet by half and check that `flow_cm3_s` follows a flow meter. After half an hour of running, compare `air_c`
    with a thermometer beside the box, and correct `board_warmth` until they agree. Then `save`.

The USB id 1209:0001 is for testing only and has to be replaced before anyone sells or hands out boards.
