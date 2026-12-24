# OpenOPC

OpenOPC is a family of four open source instruments that count and size the particles in air, such as dust, smoke and
haze. Each one draws air through a thin sheet of laser light. A particle that crosses the sheet scatters some of the light. The
brightness of this scatter tells the size of the particle, and the number of particles divided by the volume of air
gives the concentration.

![The four OpenOPC instruments side by side at the same scale, next to a soda can. From left to right: Nano, Micro, Light and Trio](images/lineup.png)

This repository holds the 3D models, circuit boards, firmware, parts lists and building steps, and the calculations
and tests behind the designs. The pictures on this page are computer renderings of the 3D models.

## Design specifications

Calculated for ordinary outdoor particles. All four go through the [same size test](checks/sizing/SIZING.md).

| | [Nano](#openopc-nano) | [Micro](#openopc-micro) | [Light](#openopc-light) | [Trio](#openopc-trio) |
| --- | --- | --- | --- | --- |
| **Best for** | building into other devices | a wide size range in a small box | accurate counts, on a desk or in the field | research: detailed sizes, and clues to what particles are made of |
| **Particles** | | | | |
| Size range | 0.35 to 10 µm | 0.3 to 40 µm | 0.2 to 10 µm | 0.15 to 10 µm |
| Size accuracy (simulated) | within 8% | within 19% | within 10% | within 4% |
| Signal at 0.3 µm, times the noise | 5 | 10 | 71 | 298 |
| Highest concentration, particles per cm³ | 10,000 | 2,300 | 2,900 | over 10,000 |
| **Air** | | | | |
| Air sampled per minute | 20 cm³ | 160 cm³ | 60 cm³ | 25 cm³ |
| Volume lit by the laser | 0.006 mm³ | 0.03 mm³ | 0.02 mm³ | 0.0002 mm³ for each laser |
| Air moved by | fan | fan | two rotary vane pumps | rotary vane pump |
| Air flow measured by | speed of the particles | speed of the particles | flow sensor | flow sensor |
| Filtered air around the sample | no | no | yes | yes |
| **Light** | | | | |
| Laser | red | red | red | green, red and violet |
| Laser power at the air | 2 mW | 7 mW | 54 mW | 25, 45 and 120 mW |
| Light sensors | 1 | 1, with a curved mirror | 1, with a curved mirror | 6, at different angles |
| **Data** | | | | |
| Counts by size | 4 wide classes | 13 classes | 20 classes | a size for every particle |
| Signal of every particle | yes | yes | yes | yes, in three colours |
| Also measures | PM10 | temperature, air pressure | temperature, humidity, air pressure | temperature, humidity, air pressure |
| Connection | USB or serial | USB-C or serial | USB-C | USB-C |
| Data goes to | computer or host device | memory card, computer or host device | memory card or computer | computer |
| **Box** | | | | |
| Size | 4.3 x 3.3 x 1.2 cm | 10.5 x 4.3 x 4.5 cm | 17.7 x 8.8 x 9 cm | 18.4 x 10.4 x 10.8 cm |
| Power | 5 V, 1 W | 5 V, 1 W | 5 V, 2.5 W | 12 V, 11 W |
| Parts cost | $93 | $274 | $645 plus circuit boards | $3,300 to $4,200 |

Size accuracy is the largest error for ordinary outdoor particles. At the highest concentration, about one particle in ten is missed because
two cross the light together. Prices are for the parts of one instrument, in US dollars, from December 2026.

## OpenOPC Nano

**A module that goes inside other equipment**, such as an air purifier, a weather station or a sensor box. It is a plain box of
4.3 x 3.3 x 1.2 cm that lies flat in your device, held by four screws from below. One 8-pin plug carries power and data.

<a href="https://claude.ai/artifact/VdHGTb18e8AyjdnEJPx6jS"><img src="nano/images/module.png" width="720" alt="The closed Nano module from above and from below, a black box with an air inlet and an outlet on one side"></a>

**[Open the 3D model of Nano](https://claude.ai/artifact/VdHGTb18e8AyjdnEJPx6jS)**

![Two steps: Nano lies flat on the floor of a device with its openings at the side wall, and four screws come up through the floor](nano/images/attach.png)

![Cut through Nano, parallel to the floor, showing the fan, laser, glass rod, brass nozzle and the way of the air](nano/images/install.png)

A small fan pulls air through a brass nozzle with a 0.6 mm hole. A glass rod spreads a 5 mW red laser into a sheet just below the
nozzle, and a photodiode on the circuit board sees the scatter. The time that a particle needs to cross the sheet tells how fast the
air moves, so no flow meter is needed. Used air leaves on the same side, through your equipment's wall.

It counts particles from 0.35 to 10 µm in four wide size classes and reports PM10, which suits watching how dusty the air is.

[Nano's page](nano/README.md) · [3D model](nano/cad/openopc_nano.step) · [circuit board](nano/electronics) ·
[firmware](nano/firmware/README.md) · [parts list](nano/parts.csv)

## OpenOPC Micro

**A small box for a very wide range of sizes**, from 0.3 µm smoke particles to 40 µm coarse dust. It stands on its own or goes inside other
equipment. A small fan moves the air, so it needs no pump.

<a href="https://claude.ai/artifact/2bt9B1JbNZkhzw89rGgCUX"><img src="micro/images/closed.png" width="480" alt="The closed Micro, a flat black box with a round funnel for the air on top"></a>

**[Open the 3D model of Micro](https://claude.ai/artifact/2bt9B1JbNZkhzw89rGgCUX)**

![Upright cut through Micro along the laser, showing the inlet slot, the laser sheet, the main board and the duct to the fan](micro/images/air-path.png)

Air falls through a narrow slot, crosses the laser sheet and lands in a cup that leads to the fan. A curved mirror beside the air
stream sends the scatter to a photodiode. The sensor board splits each signal into three strengths, because the largest particles scatter
thousands of times as much light as the smallest. As in Nano, the time in the light gives the speed of the air.

It sorts particles into 13 size classes and measures air temperature and pressure. Results go to a memory card, a
computer or your own device.

[Micro's page](micro/README.md) · [3D model](micro/cad/openopc_micro.step) · [circuit boards](micro/electronics) ·
[firmware](micro/firmware/README.md) · [parts list](micro/parts.csv)

## OpenOPC Light

**An accurate counter for a desk or the field**, from 0.2 to 10 µm. Two small pumps and a flow sensor keep the air flow
steady, also with a long hose, a filter or a dryer in front. Filtered air around the sample keeps it in the middle of the light. Open air
goes in through a funnel, or through a hose fitting when you connect tubing.

<a href="https://claude.ai/artifact/DCKbmPZxLrd1c6Av4wA1UN"><img src="light/images/closed.png" width="560" alt="The closed Light, a black box 17.7 cm long, 8.8 cm deep and 9 cm tall, next to a soda can"></a>

**[Open the 3D model of Light](https://claude.ai/artifact/DCKbmPZxLrd1c6Av4wA1UN)**

![Cut through Light's optics block, seen from above, showing the laser, lens, curved mirror, photodiode and beam trap](light/images/light-path.png)

The sampled air flows down, away from you in this cut, as a jet 0.8 mm wide with filtered air around it. That keeps every particle in the
brightest part of the laser sheet. A curved mirror gathers the scatter onto a photodiode, and a trap absorbs the rest of the
beam. A second photodiode watches the laser, so that the firmware can keep its brightness steady.

It sorts particles into 20 size classes and gives the signal of every particle on request. A probe outside the box measures temperature and
humidity, and a sensor inside measures air pressure. Results go to a memory card or a computer. It runs from USB-C, also from a power bank.

[Light's page](light/README.md) · [3D model and building steps](light/cad/README.md) · [circuit boards](electronics/README.md) ·
[firmware](firmware/README.md) · [parts list](light/bom/README.md)

## OpenOPC Trio

**A research instrument that sizes and characterizes single particles from 0.15 to 10 µm.** Each particle crosses three lasers in a row, green, red
and violet. Its scatter in three colours and at several angles gives its size, within 4%, and clues about what it is made of. From
about 0.5 µm up, its flight time between the lasers gives a second, independent size.

<a href="https://claude.ai/artifact/YYovkTvBVShBkPWUU4fkpD"><img src="trio/images/closed.png" width="420" alt="The closed Trio, a black box with the air inlet on top"></a>

**[Open the 3D model of Trio](https://claude.ai/artifact/YYovkTvBVShBkPWUU4fkpD)**

![Cut through Trio's optics, seen from above: three lasers, four mirrors, two lenses, the crossing point and six light sensors](trio/images/light-path.png)

A pump pulls the air through a tiny nozzle at 80 m/s, into the page in this cut. Each particle crosses the three laser sheets one after the other, 0.2 mm
apart. Six sensors look from different angles, so every particle leaves a pattern of brightness over angle and colour.
That pattern depends on its size and its material. Heavy or large particles also lag behind the fast air, which is why the time from the first laser to
the last tells their size too.

It is designed to keep the signals of every particle, for machine learning.

[Trio's page](trio/README.md) · [3D model](trio/cad/openopc_trio.step) · [building steps](trio/cad/README.md) ·
[counting code](trio/firmware/README.md) · [parts list](trio/parts.csv)

## How the designs were checked

Every figure here is calculated or simulated from the drawings and circuits. Each instrument's page has more.

### How much light each particle scatters

![Four charts of scatter signal against particle size, for Nano, Micro, Light and Trio](images/response.png)

A larger particle scatters more light, and this curve, the response function, turns the signal back into a size. The ripples are real physics: light
waves going through and around a round particle add up or cancel. The grey lines are the edges of the size classes. They are placed so that ripples
and flat stretches cause few mix-ups. The shaded band shows how the signal changes with where a particle crosses the light. For Trio, one
detector is shown for each of its three lasers.

All four go through the [same size test](checks/sizing/SIZING.md), with the same particles, the same air, the same rules and the noise of their own
electronics. The [results](checks/sizing/results/README.md) stand side by side. The light scattering code agrees with a published example and with a
separate program.

### Which particles are counted

![Two charts. Left, share of particles counted against size for all four. Right, share carried from still air to the laser for Nano, Micro and Light](images/counting.png)

On the left, the smallest particles fade into the electronic noise. On the right, the largest ones are too heavy to follow the air into the inlet.
Between the two ends lies the range in which an instrument counts well.

### How the air flows

![Cuts through Nano, Micro and Light, coloured by air speed, with the paths of the sampled air](images/airflow.png)

A 3D airflow simulation (CFD) in the drawn parts shows whether the sampled air really crosses the laser. The colour is the air's speed, the
black lines are paths of the sampled air, and grey is outside the air. In all three, the stream stays narrow and centred where it meets the
laser. The simulation method agrees within 3% with three cases that have known answers: a pipe, a free jet and particles hitting a plate.

### How strong the housing is

![Light and Micro coloured by the stress from a thumb pressing on the top](images/strength.png)

A thumb pushes on the top with 50 N, about the weight of 5 kg. The stress stays below 10 MPa in both, and the limit is 12.5 MPa, half the
strength of the printed plastic. The bending is drawn 7 times larger for Light and 13 times larger for Micro. In truth the top bends by less than 1 mm.

### Parts, light and circuits

The other scripts in [`checks/`](checks/README.md) read the 3D models, the circuits and the firmware's own code. They look for parts that collide,
screws that no key can reach and walls that are too weak. They follow the scattered light through the drawn parts, work out the heat, and break one
electronic part at a time to see whether the laser still stays off with the cover open.

## What the four share

**Firmware.** Nano, Micro and Light use the same code to find and size particles, and each adds its own laser control, air flow and
commands. You can [try Light's program on a computer](firmware/README.md#try-it-without-a-board), without a board.

**Boards.** All boards are drawn in KiCad 9. Nano and Micro follow Light's laser circuit, in which switches under the cover cut the laser's power when it opens.

**Look.** Four black boxes with the same corners and lettering.

## Build one

1. Choose an instrument from the table and read its page.
2. Work through the [laser safety checklist](SAFETY.md). All four have a laser that can injure an eye when the box is open.
3. Get the parts and the circuit boards, and print the housing, or have it machined for Trio.
4. Follow the building steps on the instrument's page. Test the electronics with a resistor in place of the laser first.
5. Aim and focus the laser, then calibrate the air flow with a flow meter and the sizes with particles of known size.

## Join in

Questions, ideas and corrections are welcome as [issues](https://github.com/bochens/OpenOPC/issues), and changes as pull requests. Photos and
measurements from your own build help most of all.

- If you change a housing, run `checks/mechanical.py` on it.
- If you change the light, the air or the electronics, run the [size test](checks/sizing/SIZING.md) again and quote its numbers.
- If you change a laser circuit or anything that keeps light inside, say so in the pull request, because it needs a new safety check.

## Folders

| Folder | What is in it |
| --- | --- |
| [`nano/`](nano/README.md), [`micro/`](micro/README.md), [`trio/`](trio/README.md) | that instrument's own files: 3D model, calculations, code, boards and parts list |
| [`light/`](light/README.md) | Light's 3D model, calculations and parts list |
| [`electronics/`](electronics/README.md) | Light's detector board and main board, whose circuits the others reuse |
| [`firmware/`](firmware/README.md) | Light's program, with the counting code that Nano and Micro share |
| [`checks/`](checks/README.md) | tests for all four |

## Safety

Treat the lasers in all four as class 3B. The [laser safety checklist](SAFETY.md) lists free courses and the steps before a laser is connected, and says
where to find the steps for each instrument.

## Licence

[MIT](LICENSE). The boards use parts from the KiCad libraries, see
[THIRD_PARTY.md](THIRD_PARTY.md).
