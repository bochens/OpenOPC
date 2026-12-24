# OpenOPC Trio: control program

The program for the smaller of Trio's two processors (STM32G474RE). It runs the three lasers, the pump, the air sensors, the
supply of the violet sensor, the fan, the battery and the clock. The [larger processor](../) counts the particles and passes commands on.

Its tests run on simulated electronics and on an emulated processor. Go through the [checks on a new board](#checks-on-a-new-board) before
any laser is plugged in. The program does not replace the cover switches or the current limits of the board, which work without it.

## Try it without hardware

Needs CMake and a C compiler. From this folder:

```sh
cmake -B build/host && cmake --build build/host
ctest --test-dir build/host -j4
```

## Build and load

Install `arm-none-eabi-gcc` with newlib. The first build downloads its [outside code](../../../THIRD_PARTY.md) at fixed versions.

```sh
cmake -B build/board -DCMAKE_TOOLCHAIN_FILE=../../../firmware/board/arm-gcc.cmake
cmake --build build/board
```

**Unplug all three lasers before loading a program.** Load `build/board/control.bin` at address 0x08000000 with a debugger on the
`DEBUG` plug (J32). Settings are kept in the program memory and survive loading.

## Commands

Commands arrive from the larger processor, which gets them over USB. Each is a line of text, and each answer a line of JSON.

**Press button 1 first.** No command switches the lasers on without it, because this processor reads the button itself. For 10 s after the
press a start begins at once. Later starts are announced by the blinking lamps outside the box and begin 10 s after the command. The permission ends with a second press, an
opened cover, a fault or a power cut. A press while the lasers or the pump run stops everything.

| Command | What it does |
| --- | --- |
| `start`, `stop` | Pump and violet sensor supply first, then the lasers, then counting |
| `status` | All readings, and why the lasers are off |
| `laser on GREEN RED VIOLET` | Lasers alone, in mA. 0 leaves one off |
| `laser focus green 60` | One laser for 30 s with its `FULL` jumper off, for focusing |
| `aim green blank`, `aim green height`, `aim green centre` | One reading for [aiming](#guided-calibration): with the blank pin, with the pin for the height, with the centre pin |
| `aim end` | Aiming is finished: don't go on with it after the next power-up. `autostart` works again |
| `flow test` | Runs the pump without the lasers and compares the sample flow with 126 cm³/min |
| `forbid` | Takes back the permission that a press of button 1 gave, and ends a start under way |
| `laser test GREEN RED VIOLET resistors` | For 10 ohm resistors in place of the lasers. Refuses if it sees the temperature sensor of a laser |
| `laser off` | |
| `laser store` | Remember the light of each laser at its present current, seen by the photodiode at the beam trap |
| `laser forget green` | Clear these readings for one laser |
| `laser stray store`, `laser stray clear` | Remember today's stray light as normal, or forget it |
| `laser limit green 110` | Highest current allowed for one laser |
| `laser unlock` | After a repair, see [below](#how-it-works) |
| `pump on`, `pump off` | |
| `time SECONDS` | Set the clock, in seconds since 1970 (`date +%s`). It runs on its own battery |
| `get`, `set NAME VALUE`, `save`, `defaults` | Settings. `save` keeps them after power-off |

Give plain numbers: `80mA` is refused.

## How it works

**When the lasers may be on.** They are off after power-up and after every stop, and only a new command brings them back. Before each start the
program checks that the board can really cut them off: with the enable line low, all three laser supplies must be dead, the clamp on the settings
must hold, no electronic fuse may report a fault, and no cover line may read high. Then the currents rise in small steps, and each
measured current has to follow. The lasers go off, and stay off, when

- a cover switch opens. The switches do this without the program, and the program makes sure that closing them does not bring the light back;
- a current differs by more than 10% (and 4 mA) from what was asked for;
- the light in the beam trap falls by 30% or rises by 40%, or a laser alone gives less than half or more than twice its stored light;
- the stray light on the sensors changes suddenly;
- a laser is below 0 °C or above 60 °C, or its temperature sensor is missing;
- the larger processor delivers no samples;
- the supply falls below 10.5 V;
- the fan stands still for 3 s, the air inside is above 50 °C, or the pump is above 55 °C.

A watchdog resets the chip if the program hangs for 250 ms, and that lets the enable line fall.

**Locked.** Some readings can't come from a sound board, such as a laser supply that stays on after it was cut. After one of these the lasers stay
locked, also after a power cut, until someone has repaired the board and sent `laser unlock`.

**Cover switches.** If the cover was opened while the lasers were on, both switches must have been seen open, or the lasers don't start. If only one
of them opens while the lasers are off, the program can't see it. The board still keeps the lasers off until that switch closes. The program also tests the cut-off while the cover is open: it raises the enable line with all settings at zero, and no laser supply may come up. A new board has to pass this once.

**Starting by itself.** With `set autostart 1` and `save`, the instrument starts to measure 10 s after the power comes on, so no computer is needed. **This
switches the lasers on without a command**, so it is off by default. It needs the stored light of every laser in use and the stored stray light. All checks still apply. It
tries only once, and not after a stop, a dip of the supply or a restart by the watchdog. It also needs the clock and an answer from the battery charger, and it does not start with a
low battery or when the power was away for less than a minute. So a supply that comes and goes can't switch the lasers on. The lamps outside the box blink during those 10 s
and until the lasers come on. **Pull the key and the power plug, and see the green lamp go dark, before you open the box. Put a label on the box: "Starts by itself".**

**Steady light.** Each laser is watched alone once a minute, by switching the other two off for a third of a second. No particles are counted during
that time. Small changes of the current keep the light at its stored value. The current never goes above its limit, nor far past the highest
current at which a reading was stored.

**Air.** The pressure drop at the nozzle gives the air speed at the lasers, and the pump voltage follows it. A second sensor measures the sampled air.
The pump stops if no air moves at 6 V, if full voltage does not reach the speed, or if its sensor stops answering.
A sensor on a cable gives the temperature and humidity of the air outside the box. Without it the results say so, and the temperature inside the box is used
for the flow.

**Opened during a start.** If the cover is opened while the pump gets up to speed, the start ends, and closing the cover brings no light.

**Fan.** It cools the lasers and the charger, so it also turns while the battery charges. If it stands still, lasers and pump go off and charging stops. The program tries again
every 10 minutes, or at the next `start`. It has to turn before the lasers come on. It runs at 40% of its speed in cool air and at full speed from 48 °C inside.

**Battery.** `status` shows its charge and the minutes left. Below 10% the results carry a warning. Below 12.0 V under load the instrument finishes its file and
stops. After that it does not start by itself until button 1 has been pressed.

**Yellow light and laser lamps.** The two lamps outside the box are lit by the laser supplies themselves, whatever the program does. The program can also
light them, together with the yellow light on the board. Blinking means that the lasers are about to come on. Steady means that they are on. The screen shows faults.

### Guided calibration

The screen leads through it, see the [counting program](../counter/README.md#calibrate-on-the-screen). This program does the part with the lasers and the pump, and keeps the results in its
memory, also when the power is off in between.

**Aiming.** Each reading needs its own press of button 1 with the cover closed. One laser comes on at low power: 60 mA green, 95 mA red or 85 mA violet. The program sets this current, so
the `FULL` jumpers stay on. The laser settles for half a second, the photodiode at the beam trap is read for another half, and the laser goes off by itself. It is dark again within
7 s of the press. **Pull the key and see the green lamp go dark before you lift the cover.** Never aim with an open nozzle seat: the blank pin closes it and touches no sheet. The pump and the violet sensor's supply stay off, and the flow sensor need not be fitted. A gauge pin scatters
light and may hide the trap, so changes of stray light and trap light don't stop this one mode. All other checks apply: cover switches, currents,
supplies, fuses, clamp, temperature and fan. Whatever happens, the laser goes off 15 s after the start.
While an aiming step is open, `autostart` does nothing, because a pin may be in.

The sheets are thin, so a small turn takes the height from too high to too low. The program therefore begins with a large turn and makes it smaller each time the height went past the middle:
one hour on a clock face, half an hour, one nudge (about 5 degrees), one nudge of the front screw alone. A height is good when 10 to 90% of the light passes the pin, or when even the last
turn goes past the middle. For the centre 35 to 65% is good, and the reading says how many nudges are missing.

**Air flow.** Passed means that the flow is within 10% of 126 cm³/min and the air speed within 3%.

**Test spheres.** The larger processor works out the spacing of the light sheets and the brightness of each sensor. This program stores them only if they are
plausible: spacing within a quarter of the drawing, brightness within a factor of three. A later aiming reading that is out of range makes them invalid. When the flow test and a
second run with spheres have both passed, results no longer say `not calibrated`.

**Violet sensor.** Its supply rises slowly to the set voltage, and follows the temperature. If the measured voltage is wrong, it goes off.

**The link.** Every 0.1 s the larger processor gets the air speed, flow, currents, light and the time. One wire, `TRIG`, tells it
at which moments the lasers are steady, so that it counts only then. If it stays silent, it gets reset.

| Folder | Content |
| --- | --- |
| `core/` | Laser rules, air, settings, commands. Nothing here touches the chip |
| `board/` | Pins, converters, sensors, link. A new board should need changes only here |
| `bench/` | A separate program that tries to defeat the cover switches, for use with resistors only |
| `tests/` | The simulated instrument and the tests |
| [`../common`](../common) | The link between the two processors |

## What the simulation shows

These numbers show that the code does what it should with calculated signals. They are not measurements.

- **Lasers** (`tests/test_lasers.c`): wrong currents, stuck switches and lines, dead clamps and fuses, trap and stray light faults, heat and supply
  dips. The lasers went off or never came on. In long runs with random commands and faults they never came on without a new command.
- **Whole program** (`tests/test_control.c`): a first start, a day of measuring, an opened cover, faults, a blocked fan, an empty battery, the start button, the guided calibration with faults, a failing supply, power cuts while
  it stores its settings, and random commands.
- **The compiled program on an emulated processor** (`tests/emulate.py`). The parts of the chip around the processor are simple stand-ins there, so this finds
  crashes and forgotten settings, not wrong assumptions about the chip. The answers are in [`tests/emulate_output.txt`](tests/emulate_output.txt).
- The program takes 79 KB of the 124 KB set aside for it and 26 KB of 128 KB of main memory.

## Checks on a new board

**The lasers are not plugged in until the end of step 8.** A 10 ohm resistor of at least 2 W sits in place of each one. The program
`interlock_test.bin` in step 3 drives the laser lines on purpose and must never be loaded on a board with a laser.

1. **Supplies.** `status` shows `input_v`, `supply_9v` and `supply_6v`. Compare them with a meter.
2. **Laser lines at rest.** Cover closed, `FULL` jumpers fitted: the voltage across each resistor must stay below 0.05 V through power-up, reset and
   loading a program.
3. **Cover switches.** Load `interlock_test.bin`. The yellow light blinks slowly for 5 s, then the program drives all lines the wrong way.
   First the control, with every switch closed: the yellow light is steady and there are at least 1.2 V across the green, 1.3 V across the red and 2.5 V across the
   violet resistor. Without it, a dead board would pass this test. Then open each cover switch by itself. All three voltages must fall below 0.05 V each time, and the
   light must blink fast. The program stops after 10 minutes, with one short blink every 2 s. Repeat the control at the end.
4. **The cut-off.** Do the five [bench tests](../../README.md) of the main board with its plugs J5 and J6 and the test pads TP9, TP71, TP81 and TP91.
5. **The normal program and the switches.** Load `control.bin`. Take the cover off once, close it, press button 1 and use `laser test 60 60 80 resistors`. Opening any switch must
   stop all currents, and closing it must not bring them back. `status` names the reason. Compare `laser_ma` with a meter. While the resistors carry
   current, both amber lamps outside the box must be lit, and they must go dark when a switch opens. Then pull the key: all lamps go dark, and TP71, TP81 and
   TP91 fall below 0.5 V.
6. **Watchdog.** Halt the program with the debugger while the resistors carry current. All currents must stop within 0.3 s.
7. **Memory.** `save`, take the power away, `get`. While the resistors carry current, hold one cover switch closed and open the other: the lasers must
   then refuse to start, also after a power cut. Then cut the power many times during `save`. The program must start every time.
8. **Cover off, once.** With the 10 ohm resistors still in place of the lasers and the cover off, put the key in, switch the power on and wait 5 s. No current may flow: `laser_ma`
   stays below 1 for each, and `status` must not say that anything is locked. This is the test of the cut-off that a new board has to pass.
   Only after it has passed, pull the key and the power plug and see the green lamp go dark. Then plug in the lasers, put the key back and repeat the test, with laser glasses for all three colours on and nobody else in the room. Repeat it every year.
9. **With the lasers**, only after the steps in [SAFETY.md](../../../SAFETY.md): cover closed, laser glasses for all three colours on. Raise one laser at a time in the steps that the program allows,
   and send `laser store` at each. With a power meter, look for light around the closed housing. Repeat this for red at 100 mA, because a red laser may only
   start to shine there.
10. **Calibrate.** Go through the five steps on the screen. With a flow meter at the inlet, `flow_scale` can be corrected first.
