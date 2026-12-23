# Firmware

The program for the main board (STM32G474CE, revisions 6 to 9) with detector board
revision 3. It finds the pulses, sizes and counts them, holds the air flow and
controls the laser. From main board revision 7 on it also saves the results on a
memory card, with date and time, so that no computer is needed. From revision 9 on
it reads a temperature and humidity sensor outside the box.

Its tests run on a computer, with signals calculated from the design. On a
new board, go through [these checks](#checks-on-a-new-board) before you
connect a laser. The code does not replace the cover switches or the hardware
current limit.

## Try it without a board

You need CMake and a C compiler, and Python with `pyserial` for the last step.

```sh
cd firmware
cmake -B build/host && cmake --build build/host
ctest --test-dir build/host -j4          # all tests, about 30 seconds
build/host/simulate 300                  # a simulated counter in 300 particles/cm3 (Linux, macOS)
```

`simulate` prints the name of a serial port. A file name after the 300 also gives it a
memory card, saved as an image in that file. In a second terminal:

```sh
python tools/openopc.py --port NAME send set monitor 2
python tools/openopc.py --port NAME log data --pulses raw
```

`set monitor 2` switches off the check of the laser monitor photodiode, which saves you the
setup steps here. **Use it only with `simulate`, never on a board with a laser fitted.**

## Build and load

Install `arm-none-eabi-gcc` with newlib. The first build downloads three
libraries at fixed versions, listed under [Outside code](#outside-code).

```sh
cmake -B build/board -DCMAKE_TOOLCHAIN_FILE=board/arm-gcc.cmake
cmake --build build/board
```

1. **Unplug USB, then unplug the laser from J6**, then plug USB back in. Never
   plug or unplug the laser while the board has power: it can kill the diode.
   The chip's built-in loader uses some of the same pins as this board's laser
   enable and cover lines.
2. Hold BOOT, press and release RESET, release BOOT.
3. `dfu-util -a 0 -s 0x08000000:leave -D build/board/openopc.bin`
4. Press RESET and check that `status` answers. Then unplug USB, plug in the
   laser, and plug USB back in.

Settings, and the memory of a stuck cover switch, are kept in the last 4 KB of
the first 128 KB of program memory. They survive this.

## Commands

The counter shows up as a serial port. Each command is a line of text, and each
answer is one line of JSON. `help` prints the list.

| Command | What it does |
| --- | --- |
| `start`, `stop` | Pump, laser, settling, then one result every `interval` seconds |
| `zero [MINUTES]` | Zero test with a particle filter on the inlet, 10 minutes if you don't say how long. See [below](#zero-test) |
| `status` | All readings, and why the laser is off |
| `laser on MA` | Laser alone, with all checks |
| `laser focus MA` | 25 to 71 mA for 30 s, JP1 must be off |
| `laser test MA resistor` | For a resistor in place of the laser. Refuses if it sees the laser's temperature sensor |
| `laser off` | |
| `laser limit MA [MW]` | Highest current. Above 130 mA it wants the light power measured at that current, 40 to 90 mW |
| `laser stray store` or `clear` | Remember the present stray light as normal |
| `laser monitor store` or `clear` | The same for the photodiode at the beam trap |
| `pump on`, `pump off` | Both pumps, without the laser |
| `pump store` | Remember the present pump voltage as normal, see [below](#how-it-works) |
| `pulses off`, `list`, `raw` | Send every pulse; `raw` adds its samples |
| `burst` | 8192 samples in a row, 8 ms |
| `time SECONDS` | Set the clock, in seconds since 1970 (`date +%s`) |
| `get`, `set NAME VALUE`, `save`, `defaults` | Settings. `save` keeps them after power-off |

### Zero test

In perfectly clean air the counter should count nothing. To check this, put a
particle filter (HEPA, 0.3 µm or finer) on the inlet and send `zero`. The program
starts the pump and the laser, lets clean air flow through for a minute, counts for
the given time and then switches both off. The answer is one line with
`"type":"zero"`: `pass`, `false_counts`, `allowed_counts`, the measured flow, and
everything else an ordinary result has. `python tools/openopc.py zero` does the same
from a computer.

One false count in 5 minutes is allowed. The test also fails if the flow is off by
more than 5%, or if noise hides the smallest particles, because then a zero proves
nothing. If it counts too much, look for a leak between the filter and the inlet
first. `bins_per_cm3` tells the size: false counts from noise are all in the
smallest class.

The pump works harder to keep the sample flow at 1 cm³ a second through a filter.
`pump_v` shows how much, and a warning comes when there is little left.

### Cover switches

Each time the cover stops the laser, the program checks that both cover switches
really opened. If one did not, it refuses to start, also after a reset or a
power cut, until it has seen both open. A new board starts out this way: open
and close the cover once before the first start. Opening the cover while the
pump starts up ends that start, so closing it never brings the laser on. The program can't notice a
cover that is opened while the power is off, and a power cut in the few
milliseconds after the cover opens can still make it forget. The yearly hand
test of the switches covers both cases.

Settings can't be changed while the laser is on. Give plain numbers: `80mA` is
refused.

The housing always has the laser monitor photodiode, at the beam trap. Before the
laser may go above 71 mA you must confirm that it is fitted, with `set monitor 1`.
**Never send `set monitor 2` with a laser fitted**: it switches the monitor's check
off. Then store its signal on the way up, together with section 7 of `SAFETY.md`:

1. With the laser off, `set monitor 1`, `set hold_light 0` and `save`, so that
   nothing trims the current.
2. `laser on 71`. Search for leaking light. Only when that has passed, send
   `laser monitor store`.
3. Do the same in steps of 10 mA, up to 130 mA. Let the laser warm up for
   10 minutes before the last few.
4. `laser off`, `set hold_light 1`, `set laser_ma 120`, `save`.

Why 120 and not 130: the firmware then has 10 mA of room to keep the light
steady (see [How it works](#how-it-works)). The calculated size table is for
130 mA, and at 120 mA the light is about 15% weaker. Until you calibrate with
spheres, `set size_scale 0.85` corrects for that.

**After changing the laser diode or its holder**, run `laser limit 130`,
`laser stray clear`, `laser monitor clear`, then `save`. The stored values
belong to the old diode.

`tools/openopc.py` saves results, pulses and bursts as CSV files.

## Without a computer

This needs main board revision 7, with its card slot and clock battery. Revision 6
has neither. There the program works as before and says `"card":"none"`.

**Memory card.** Put a card in the slot (FAT32, up to 32 GB). Every result and
every message then also goes into a file on it, `OPC00001.TXT` and so on, a new
file after each power-up. Data reach the card every 10 s, so a power cut costs
about 10 s at most. Pulses are not saved: they need USB. A card that is missing, full or broken never stops the
measurement. The program says so and looks for a card again every 10 s; after a
full card it needs a new power-up. A result is about 1 KB, so one every 10 s
makes 8 MB a day. A file holds 4 GB at most.

To make tables of the files, one row for each result:

```sh
python tools/openopc.py table OPC00001.TXT OPC00002.TXT
```

**Clock.** Set it once, with the battery fitted: `python tools/openopc.py clock`.
`log` sets it too. The battery then keeps it going while the power is off.
Every result and message carries the time twice: as `utc`, and as `unix_s`, the
seconds since 1970. This is always UTC, also in the dates of the files. Expect it
to drift by up to a minute or two in a month. If the clock was never set or its
battery is empty, both stay blank, and the results warn "clock not set".

**Starting by itself.** With `set autostart 1` and `save`, the counter starts to
measure 5 s after the power comes on. **This switches the laser on without a
command**, so it is off by default. Set it only after section 7 of `SAFETY.md` has
passed. The program refuses it until the trap photodiode's signal has been stored
as described above. All checks still apply. After a stop or a fault it does not
try again, and neither after the watchdog has reset the chip, because then
something was wrong. `stop` within the first 5 s holds it back. Use it with USB
power only: a weak battery that sags and recovers looks like a new power-up each
time, and the laser would keep coming back.

**Lights.** Two lights tell the state without a computer. No light at all: no power.

| Light | Meaning |
| --- | --- |
| Blue, a short blink every 3 s | ready |
| Blue, steady | measuring |
| Blue goes off twice for a moment | a result went to the card |
| Yellow, once a second | warning, it goes on: the card is full or stopped working, or a sensor for the air does not answer. With `autostart` also: no card, or the clock is not set |
| Yellow, fast | fault, it has stopped. `status` tells why |

There is no red light, because laser glasses block red, and it could hide a laser leak.

## How it works

**Pulses.** Both detector channels are read a million times a second. The
steady level is a running median that also follows how fast the level rises or
falls, so slow swings of the stray light don't hide small particles. The noise is
measured all the time. A
filter as long as a pulse looks for anything above 6 times its noise. The
height comes from the high-gain channel, or from the low-gain one when the
first is full. Pulses too short or too long to be a particle are counted
separately and not sized.

**Smallest size.** The threshold follows the measured noise, down to `min_na`
(0.2 nA). `smallest_um` in every result is the size at which about half of the
particles are found, 0.18 µm in the simulation. The size classes and `per_cm3` start at
0.2 µm; anything smaller is counted in `below`. A
warning appears when noise hides particles above 0.2 µm, and another when many
pulses are rejected as too short to be particles.

**Size classes.** There are 20, from 0.2 to 10 µm, and `edges_um` in every result lists
their edges. No class is narrower than two sizes that the
[sizing test](../checks/sizing/SIZING.md) can tell apart 90% right. That is why they are fine
at some sizes and wide at others.

**Outside air.** `air_c` and `humidity` come from a sensor on a cable, plugged into J9: a Sensirion SHT30 or an
SHT4x. The program finds out by itself which one it is. The sensor hangs
outside, because the box is warmer than the air. `pressure_hpa` and `board_c` come from the
sensor on the main board, and `flow_c` from the flow sensor. Without the outside sensor
the counter works on, `air_c` and `humidity` are `null`, and every result says
"no temperature and humidity: is the outside sensor plugged in?".

**Size.** The height is compared with a calculated table made from
`light/analysis/pulse_height_table.csv`, times `size_scale`. How bright a
particle is depends on its size and also on its refractive index, which says how
strongly it bends light. So there are two tables, and `particles` picks one:

| `set particles` | Table | Use it for |
| --- | --- | --- |
| `1` (default) | refractive index 1.50 | ordinary outdoor and room air |
| `0` | polystyrene spheres, 1.59 | checking the sizes with calibration spheres |

Every result names its table in `size_table`. With the table for spheres,
ordinary particles look too small, and city air is counted 5 to 22% too low.
`size_scale` belongs to the instrument and holds for both tables.

No table fits all air, because the counter can't see what a particle is made of.
[What the simulation shows](#what-the-simulation-shows) lists the errors that
remain.

**Concentration.** Counts are divided by the measured air volume and by the
share of time in which the detector was free to see a new particle.

**Steady light.** The current is trimmed slowly, by 0.2 mA per second at most, so
that the reading of the monitor photodiode stays at the stored value. This makes up for the laser getting weaker as it warms or ages. It doesn't need to
know the true power. The reading also falls when dust settles on the trap glass,
and more current would then be wrong. So the trim adds at most 10 mA, and never
passes the current limit or the highest current at which you stored a reading.
Added current is taken back if the reading is more than 20% too low or 25% too
high. `status` and the results show `light` (1 = as stored) and
`laser_trim_ma`. A trim that keeps growing over weeks means: clean the glass, or
the laser is ageing. `set hold_light 0` switches this off.

**Pumps.** The two pumps get the same voltage, and one flow sensor measures what
they move together, so the program treats them as one. The voltage rises to `pump_start` in one second and then further, until
air flows. If nothing moves within 2 s of reaching `pump_start`, they are
switched off. They are also switched off if the 5 V supply sags below 4.3 V during
the start. After that the voltage follows the measured flow. A rising
`pump_v` at the same flow means the filters are filling up, and a warning comes
above 4.2 V.

If one pump fails or its fuse opens, the other still moves some air, and the
voltage rises to win back the flow. One pump would then work far harder than it
should. So everything is switched off when full voltage (4.7 V) is not
enough for 5 s, or when the voltage stays more than 0.8 V above the one you stored
with `pump store`. Without a stored voltage only the first of the two works. Store it when all is well,
and again after you add or remove a filter, a dryer or a long hose. A new `flow` setting clears it.

**Stray light.** The high-gain channel has little room, so BASE_SET follows the
steady level and keeps the channel near its lower end.

**Laser.** It is off after power-up and after every stop, and only a new command
brings it back (or `autostart`, [see above](#without-a-computer)). Before each start the program checks that the enable line is
really low, and that no cover switch is remembered as stuck. The current then
rises in 5 mA steps, and the measured current has to follow. While on, it
switches off if a cover opens, the current is wrong, the laser is below 0 or
above 60 °C or its sensor is missing, the stray light jumps by 30%, the beam
trap signal halves or doubles, or detector samples stop. A watchdog resets the
chip if the program hangs for 250 ms.

| Folder | Content |
| --- | --- |
| `core/` | Everything that doesn't touch the chip: pulses, sizes, flow, laser rules, commands |
| `board/` | Pins, converters, USB, card, clock. A new board should need changes only here |
| `bench/` | A separate program that tries to defeat the cover switches, for use with a resistor only |
| `tests/` | Tests and the simulated instrument |
| `tools/` | Program for the computer, and the maker of the size table |

## What the simulation shows

These numbers show that the code does what it should with the calculated
signals (noise 0.23 nA, pulses of 5.2 nA at 0.3 µm). They are not measurements.

- Of single-size particles from 0.2 to 10 µm, 99.6 to 100.3% were found, with
  the median size within 1% (3% at 0.2 µm). At 0.2 µm some fall below the first size
  class, because that is its edge.
- The table for outdoor air was tried on made-up city air whose particles have
  another refractive index. The error in the count above 0.2 µm:

  | Particles | Table for outdoor air (1.50) | Table for spheres (1.59) |
  | --- | --- | --- |
  | very moist, 1.40 | -16% | -31% |
  | moist, 1.45 | -6% | -22% |
  | 1.50 | +5% | -13% |
  | dry, 1.53 | +10% | -8% |
  | dry, 1.55 | +13% | -5% |
  | pure soot, 1.75 + 0.5i | +52%, sizes wrong | +33%, sizes wrong |

  Published values for dry outdoor particles are mostly
  [1.49 to 1.55](https://doi.org/10.5194/amt-14-4517-2021). Moist particles have
  taken up water (1.33) and lie lower. The sum hides larger errors in single classes: of the
  moist particles above 0.3 µm, about a fifth is missing.
- Smallest size, with the calculated noise: 91% of 0.18 µm calibration spheres
  are found, and 33% of outdoor particles of that size. At 0.20 µm all are found.
  Laser flicker and stray light will decide this on the real instrument.
- While the stray light swings by 3 nA, 20 to 200 times a second, 98 to 99% of particles
  of 0.20 µm are still found, with no false count in 60 s.
- One false count in 2 hours of filtered air, spread over 7 cases with more stray
  light, laser flicker, 100 Hz hum or amplifier noise.
- Of 595 particles/cm³ it reports 594, of 5020 it reports 4924.
- 538 of 538 electrical spikes were rejected.
- The laser stopped in every simulated fault: covers, a stuck switch, wrong
  current, heat, stray light, missing trap glass, lost samples. In 2 simulated
  hours of random commands and faults it never came on without a new command.
- Simulated memory cards: none, a slow one, an old one, a full one, one without a
  format, one that hangs and one pulled out while counting. No pulse was lost and
  the laser stayed on. `stop` works at once, also while a slow card is busy. The file system passes a check with `fsck.fat`.
- The compiled program, run byte for byte on an emulated processor
  (`tests/emulate.py`, [output](tests/emulate_output.txt)), starts, sets the clock,
  measures, writes its file and stops when the cover opens. USB is not part of that.
- The program takes 98 KB of the 124 KB set aside for it and 99 of 128 KB of
  main memory.

## Checks on a new board

Do these in order. Steps 1 to 6 need no laser.

1. **Clock and USB.** The port appears and `status` answers. The time in the
   results should agree with a clock to 1%: the chip uses its internal
   oscillator, and that error goes straight into the air volume.
2. **Laser line at rest.** With J6 empty and all three switches closed, measure
   LASER_ARM and LASER_SET through power-up and RESET. Both must stay near 0 V.
   Look at them while loading a program too. They may rise there, which is why
   the laser has to be unplugged.
3. **Cover switches, with a 10 ohm, 1 W resistor on J6.** Load
   `interlock_test.bin`, which drives the lines the wrong way on purpose. First
   the control: with all three switches closed and JP1 on, there must be about
   1.5 V across the resistor. Without it, a dead board would pass this test.
   A reading counts only while the blue light is on without blinking: the
   program stops by itself after 10 minutes, and then everything reads 0 V.
   Then open the trap, front cover and rear cover switches, one at a
   time with the other two closed. The current must be zero each time. Repeat
   the 1.5 V control at the end. After that, load the normal program and check
   with `laser test 100 resistor` that opening each switch stops the current,
   and that closing it does not bring it back. Watch LASER_EN on a scope to see
   how fast the program follows.
4. **Current.** Compare `laser_ma` with a meter at 25, 71 and 130 mA, and check
   that JP1 is recognised both ways.
5. **Watchdog.** Use the debugger you will really work with, attached before the
   halt: some set the bit that freezes the watchdog when they halt the chip.
   Halt the program while the resistor carries current. The current must stop
   within about 0.3 s.
6. **Processor load and noise.** TRIG_OUT is high while the program works on
   samples. The estimate from counting instructions is 45% of the time; above
   80% is a problem. Take a `burst` in the dark: the expected noise is 0.23 nA.
   Look for steps every 1 ms, when the slow readings are taken between samples.
7. **Air.** Compare the flow sensor, the pressure sensor and the outside sensor with known
   values. Pull the outside sensor out: `status` must say so. Check that the pump settles. Send `pump on` a few times with a pause in between.
   `pump_turned_v` in `status` is the pump voltage at which air first flowed. It
   reads a little high, because the flow reading comes late. Store the highest
   value with `set pump_start`. Then calibrate `flow_r1` and
   `flow_r2` with a flow meter. A tube bore wrong by 0.01 mm changes the flow by
   about 4%. Last, send `pump on`, wait until the flow is steady, then
   `pump store` and `save`. Now take one pump's plus wire off with the power
   off, and send `pump on` again: the other pump must stop by itself within a minute.
8. **Memory.** `save`, unplug, plug in, `get`. With the resistor on J6, hold one
   cover switch closed while the other opens. `laser test` must then refuse,
   also after a RESET and after unplugging USB, until both have opened.
   Then, with nothing on J6, cut the power many times during `save`. The board
   must start every time, with the last settings that were saved or with the
   defaults. A write that was cut off can leave a page the chip can't read.
9. **USB speed.** `pulses raw` in room air: the warnings "pulses lost" and "USB
   too slow" should not appear, and `results_lost` must stay 0.
10. **Card and clock** (revision 7). `status` must show `"card":"ready"`. Measure for an
    hour with a card, then read its file on a computer. Pull a card out while it
    counts. Set the clock, unplug USB for a day, and compare. Cut the power many times
    while it writes, and check the card on a computer.
11. **With the laser**, only after working through `SAFETY.md`:
    stray light and its flicker, the beam trap photodiode, whether `light` stays
    within 1% of 1 while the laser warms up, the pulse width (about 18 µs
    expected), and then sizes with calibration spheres to set `size_scale`.
    Send `set particles 0` before measuring the spheres, and `set particles 1`
    and `save` afterwards.

Until steps 7 and 11 are done, every result carries the warnings "flow not
calibrated" and "size not calibrated". The USB id 1209:0001 is meant for
testing only and has to be replaced before anyone sells or hands out boards.

## Outside code

Downloaded by the build, not stored here:

| What | Version | Licence |
| --- | --- | --- |
| [TinyUSB](https://github.com/hathach/tinyusb) | 0.18.0 | MIT |
| [ST device files for the STM32G4](https://github.com/STMicroelectronics/cmsis_device_g4) | 1.2.5 | Apache 2.0 |
| [FatFs](https://github.com/STMicroelectronics/stm32-mw-fatfs), files on the card | R0.16 | FatFs licence, BSD-like |
| [Arm CMSIS 6](https://github.com/ARM-software/CMSIS_6) | 6.1.0 | Apache 2.0 |
