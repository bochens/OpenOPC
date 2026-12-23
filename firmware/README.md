# Firmware

The program for the main board (revision 6, STM32G474CE) with detector board
revision 3. It finds the pulses, sizes and counts them, holds the air flow and
controls the laser.

> **It has never run on a real board.** It compiles, and it passes its tests
> on a computer with simulated signals. Those signals come from the calculated
> design, so the tests can't show how the real instrument behaves. Go through
> [the list below](#what-only-the-real-board-can-show) before connecting a
> laser. The code does not replace the cover switches or the hardware current
> limit.

## Try it without a board

You need CMake and a C compiler, and Python with `pyserial` for the last step.

```sh
cd firmware
cmake -B build/host && cmake --build build/host
ctest --test-dir build/host -j4          # all tests, about 20 seconds
build/host/simulate 300                  # a simulated counter in 300 particles/cm3 (Linux, macOS)
```

`simulate` prints the name of a serial port. In a second terminal:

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
| `status` | All readings, and why the laser is off |
| `laser on MA` | Laser alone, with all checks |
| `laser focus MA` | 25 to 71 mA for 30 s, JP1 must be off |
| `laser test MA resistor` | For a resistor in place of the laser. Refuses if it sees the laser's temperature sensor |
| `laser off` | |
| `laser limit MA [MW]` | Highest current. Above 130 mA it wants the light power measured at that current, 40 to 90 mW |
| `laser stray store` or `clear` | Remember the present stray light as normal |
| `laser monitor store` or `clear` | The same for the photodiode at the beam trap |
| `pump on`, `pump off` | |
| `pulses off`, `list`, `raw` | Send every pulse; `raw` adds its samples |
| `burst` | 8192 samples in a row, 8 ms |
| `get`, `set NAME VALUE`, `save`, `defaults` | Settings. `save` keeps them after power-off |

Each time the cover stops the laser, the program checks that both cover switches
really opened. If one did not, it refuses to start, also after a reset or a
power cut, until it has seen both open. A new board starts out this way: open
and close the cover once before the first start. The program can't notice a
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

## How it works

**Pulses.** Both detector channels are read a million times a second. The
steady level is a running median, and the noise is measured all the time. A
filter as long as a pulse looks for anything above 6 times its noise. The
height comes from the high-gain channel, or from the low-gain one when the
first is full. Pulses too short or too long to be a particle are counted
separately and not sized.

**Smallest size.** The threshold follows the measured noise, down to `min_na`
(0.2 nA). `smallest_um` in every result is the size at which about half of the
particles are found. Particles between that and 0.3 µm are counted in `below`.
They are not in `per_cm3`, which starts at the first size class, 0.3 µm. A
warning appears when noise hides particles above 0.3 µm, and another when many
pulses are rejected as too short to be particles.

**Size.** The height is compared with a calculated table made from
`light/analysis/pulse_height_table.csv`, times `size_scale`. How bright a
particle is depends on its size and also on its refractive index, which says how
strongly it bends light. So there are two tables, and `particles` picks one:

| `set particles` | Table | Use it for |
| --- | --- | --- |
| `1` (default) | refractive index 1.50 | ordinary outdoor and room air |
| `0` | polystyrene spheres, 1.59 | checking the sizes with calibration spheres |

Every result names its table in `size_table`. With the table for spheres,
ordinary particles look too small, and city air is counted 15 to 44% too low.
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

**Pump.** The voltage rises to `pump_start` in one second and then further, until
air flows. If nothing moves within 2 s of reaching `pump_start`, the pump is
switched off. It is also switched off if the 5 V supply sags below 4.3 V during
the start. After that the voltage follows the measured flow. A rising
`pump_v` at the same flow means the filters are filling up: a warning comes
above 4.2 V, and another when full voltage (4.7 V) is no longer enough.

**Stray light.** The high-gain channel has little room, so BASE_SET follows the
steady level and keeps the channel near its lower end.

**Laser.** It is off after power-up and after every stop, and only a new command
brings it back. Before each start the program checks that the enable line is
really low, and that no cover switch is remembered as stuck. The current then
rises in 5 mA steps, and the measured current has to follow. While on, it
switches off if a cover opens, the current is wrong, the laser is below 0 or
above 60 °C or its sensor is missing, the stray light jumps by 30%, the beam
trap signal halves or doubles, or detector samples stop. A watchdog resets the
chip if the program hangs for 250 ms.

| Folder | Content |
| --- | --- |
| `core/` | Everything that doesn't touch the chip: pulses, sizes, flow, laser rules, commands |
| `board/` | Pins, converters, USB. A new board should need changes only here |
| `bench/` | A separate program that tries to defeat the cover switches, for use with a resistor only |
| `tests/` | Tests and the simulated instrument |
| `tools/` | Program for the computer, and the maker of the size table |

## What the simulation shows

These numbers show that the code does what it should with the calculated
signals (noise 0.23 nA, pulses of 5.2 nA at 0.3 µm). They are not measurements.

- Of single-size particles from 0.3 to 10 µm, 99.7 to 100.3% were found, with
  the median size within 1%. At 0.3 µm about half fall below the first size
  class, because that is its edge.
- The table for outdoor air was tried on made-up city air whose particles have
  another refractive index. The error in the count above 0.3 µm:

  | Particles | Table for outdoor air (1.50) | Table for spheres (1.59) |
  | --- | --- | --- |
  | very moist, 1.40 | -39% | -58% |
  | moist, 1.45 | -22% | -44% |
  | 1.50 | -1% | -30% |
  | dry, 1.53 | +11% | -21% |
  | dry, 1.55 | +19% | -15% |
  | pure soot, 1.75 + 0.5i | +65%, sizes wrong | +6%, sizes wrong |

  Published values for dry outdoor particles are mostly
  [1.49 to 1.55](https://doi.org/10.5194/amt-14-4517-2021). Moist particles have
  taken up water (1.33) and lie lower.
- Smallest size, with the calculated noise: 91% of 0.18 µm calibration spheres
  are found, and 33% of outdoor particles of that size. At 0.20 µm all are found.
  Laser flicker and stray light will decide this on the real instrument.
- One false count in 2 hours of filtered air, spread over 7 cases with more stray
  light, laser flicker, 100 Hz hum or amplifier noise.
- Of 595 particles/cm³ it reports 594, of 5020 it reports 4924.
- 538 of 538 electrical spikes were rejected.
- The laser stopped in every simulated fault: covers, a stuck switch, wrong
  current, heat, stray light, missing trap glass, lost samples. In 2 simulated
  hours of random commands and faults it never came on without a new command.
- The program takes 80 KB of the 124 KB set aside for it and 89 of 96 KB of
  main memory.

## What only the real board can show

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
7. **Air.** Compare the flow sensor and the BME280 with known values, check that
   the pump settles. Send `pump on` a few times with a pause in between.
   `pump_turned_v` in `status` is the pump voltage at which air first flowed. It
   reads a little high, because the flow reading comes late. Store the highest
   value with `set pump_start` and `save`. Then calibrate `flow_r1` and
   `flow_r2` with a flow meter. A tube bore wrong by 0.1 mm changes the flow by
   about 27%.
8. **Memory.** `save`, unplug, plug in, `get`. With the resistor on J6, hold one
   cover switch closed while the other opens. `laser test` must then refuse,
   also after a RESET and after unplugging USB, until both have opened.
   Then, with nothing on J6, cut the power many times during `save`. The board
   must start every time. A write that was cut off can leave a page the chip
   can't read, and the code that handles this has never run.
9. **USB speed.** `pulses raw` in room air: the warnings "pulses lost" and "USB
   too slow" should not appear, and `results_lost` must stay 0.
10. **With the laser**, only after working through `SAFETY.md`:
    stray light and its flicker, the beam trap photodiode, whether `light` stays
    within 1% of 1 while the laser warms up, the pulse width (about 18 µs
    expected), and then sizes with calibration spheres to set `size_scale`.
    Send `set particles 0` before measuring the spheres, and `set particles 1`
    and `save` afterwards.

Until steps 7 and 10 are done, every result carries the warnings "flow not
calibrated" and "size not calibrated". The USB id 1209:0001 is meant for
testing only and has to be replaced before anyone sells or hands out boards.

## Outside code

Downloaded by the build, not stored here:

| What | Version | Licence |
| --- | --- | --- |
| [TinyUSB](https://github.com/hathach/tinyusb) | 0.18.0 | MIT |
| [ST device files for the STM32G4](https://github.com/STMicroelectronics/cmsis_device_g4) | 1.2.5 | Apache 2.0 |
| [Arm CMSIS 6](https://github.com/ARM-software/CMSIS_6) | 6.1.0 | Apache 2.0 |
