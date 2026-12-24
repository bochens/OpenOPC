# OpenOPC Trio: counting program

The program for the larger of Trio's two processors (STM32N657). It reads the six light sensors, finds and sizes the particles with
the [counting code](../), and looks after the memory card, the USB socket, the screen, the buttons and the radio. The lasers and the
pump belong to the [control program](../control), which runs on a processor of its own.

## Try it without hardware

Needs CMake and a C compiler. From this folder:

```sh
cmake -B build/host && cmake --build build/host
ctest --test-dir build/host -j4
```

The tests run the program with simulated sensors, a simulated control processor and a simulated memory card. They show that the code
does what it should with calculated signals. They are not measurements.

## Build

Install `arm-none-eabi-gcc` with newlib. The first build downloads its [outside code](../../../THIRD_PARTY.md) at fixed versions.

```sh
cmake -B build/board -DCMAKE_TOOLCHAIN_FILE=board/arm-m55.cmake
cmake --build build/board
```

## Load

This processor has no program memory of its own. When the power comes on, it copies its program from a flash chip on the board. The first time,
the program goes in over USB and then stores itself in that chip. Both tools below come with
[STM32CubeProgrammer](https://www.st.com/en/development-tools/stm32cubeprog.html).

1. Add the header that the processor asks for:
   ```sh
   STM32_SigningTool_CLI -bin build/board/counter.bin -nk -of 0x80000000 -t fsbl -hv 2.3 -align -o build/board/counter-signed.bin
   ```
2. Take the cover off, with the lasers unplugged. Hold the button `USB LOAD` on the main board while you switch the power on.
3. Send the program. It starts at once, but is gone after the next power-off:
   ```sh
   STM32_Programmer_CLI -c port=usb1 -d build/board/counter-signed.bin 0x1 -detach
   ```
4. Open the instrument's serial port and send `store program`. After a few seconds it answers `stored, starts by itself from now on`. It has then
   read everything back and compared it.

A new version goes in the same way. If the power fails during step 4, start again at step 2.

## Commands

Each command is a line of text over USB, and each answer a line of JSON. The lines below are for this program. It passes all others on to the
[control program](../control/README.md#commands).

| Command | What it does |
| --- | --- |
| `status` | Its own readings, next to those of the control program: noise, smallest size, memory card |
| `wireless on PASSWORD` | Switches the radio on. The password has 12 to 63 letters, digits or signs, without spaces |
| `wireless off` | |
| `wireless load` | Stops measuring and waits for a new [radio program](../radio) |
| `store program` | Stops measuring and stores the running program in the flash chip |

## Results

While it measures, it sends a line of the type `result` every 10 seconds, or after the time set with `interval`. The most important values are

| Name | Meaning |
| --- | --- |
| `per_cm3`, `per_cm3_error` | Particles per cm³, and the uncertainty from counting alone |
| `edges_um`, `bins_per_cm3` | Size classes and the particles per cm³ in each |
| `pm1`, `pm2_5`, `pm10` | Mass in µg/m³ |
| `density` | Density found from the flight times, in g/cm³ |
| `not_round` | Share of particles from 0.5 µm that don't fit a round ball |
| `counted_s` | Time that was really counted. Concentrations use this time |
| `warnings` | In plain words |

**Memory card.** The same lines go to `OPC00001.TXT`, `OPC00002.TXT` and so on, a new file for each power-up. The raw signals of particles go to
`OPC00001.R01` next to it, described in [`core/raw.h`](core/raw.h).

**Screen and buttons.** Button 1 starts and stops. Button 2 turns the page: counts, sizes, air, instrument, wireless, calibrate. Button 3 switches the screen's light, and the
radio on its own page.

## Calibrate on the screen

The last page is a list of five steps. No computer is needed and there are no numbers to type. Button 2 goes down the list and button 3 opens a step. A finished step gets a tick. After a power cut the
screen goes on where it was.

![Pages of the guided calibration](../../images/calibrate-pages.png)

1. **Aim the green, red and violet laser.** First a reading with the blank pin, which touches no sheet, then the pin for the height, then the centre pin. Close the cover and press button 1:
   the bar shows how much light passes the pin and which range is good. The words say which screw to turn, which way and how far. The laser goes off by itself after each reading.
   **Pull the key and see the green lamp go dark before you lift the cover.** The screen comes back to the same step. Work on battery, with the supply plug out and with wireless and `autostart` off.
2. **Test the air flow.** Button 1 runs the pump for a few seconds. The screen shows the flow and what to look for if it is wrong.
3. **Check with test spheres.** Choose the size on the bottle with button 2, from 0.5 to 2 µm, and press button 1. It counts up to 800 spheres, for 3 minutes at most, and shows the size that
   each colour finds. `Store` corrects the spacing of the light sheets and the brightness of each sensor. A second run checks it, best with another size. Passed means that
   every colour finds the size within 10% and both flight times are right within 1.5%.

If the size on the screen is not the one in the bottle, if there are too few spheres, or if there is too much other dust, it says so and stores nothing. Every run writes a dated line of the type `calibration` to
the memory card. None of this can be started over wireless.

## Wireless

The radio is off after every power-up, and its password is forgotten without power. Set one over USB with `wireless on PASSWORD`. Then join the network
`OpenOPC-Trio` with a phone or computer and open `http://192.168.4.1`. The page shows live results and downloads the result files from the memory card.

The radio is a chip of its own, and this program treats every word from it as coming from a stranger. Only `start`, `stop`, `status`, `get`, setting the clock, and
listing and reading result files get through. Laser currents, limits, settings and new programs do not. A start also needs a press of button 1 on the instrument, which
the control processor reads itself. The lamps outside the box then blink for 10 seconds before the lasers come on.

| Folder | Content |
| --- | --- |
| `core/` | Results, card, pages, buttons, rules for wireless. Nothing here touches the chip |
| `board/` | Converters, clocks, card, USB, screen, serial lines. A new board should need changes only here |
| `tests/` | The simulated instrument and the tests |
| `tools/` | Makes the letters of the screen |

## Checks on a new board

Do these with the lasers unplugged.

1. **Start.** After loading, `status` answers with a line of the type `counter`.
2. **Sensors.** `restarts` stays at the same number and `samples` grows by 3 million a second. This means that all three converters answer their test pattern
   and lose no samples.
3. **Noise.** With the cover closed, compare `noise` of the six sensors with one another. One that is far higher points to its cable or its supply.
4. **Card.** Put a card in, wait a minute, and read the file on a computer.
5. **Store.** After `store program`, switch the power off and on. The instrument must start by itself.
6. **Buttons and screen.** Turn through all six pages.
7. **Radio.** Load its program, switch it on, and download a file. Compare it with the one on the card.
