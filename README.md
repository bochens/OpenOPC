# OpenOPC

Open source optical particle counters built from cheap, easy to find parts.
Air is drawn through a thin sheet of laser light. Each particle makes a flash,
the flash height gives its size, and the count divided by the air volume gives
the concentration.

![The four OpenOPC instruments side by side at the same scale, next to a soda can. From left to right: Nano, Micro, Light and Trio](images/lineup.png)

The four designs at the same scale, from Nano to Trio. These are computer renderings. None of them has been built yet,
and the shapes and sizes may still change. Micro is drawn with its new, smaller housing. The files in its folder still
hold the earlier, larger one.

- **OpenOPC Light** is the first instrument and the most complete design. It uses a small
  pump and a built-in flow meter. This page is about Light.
- **[OpenOPC Micro](micro/README.md)** is a concept with a fan instead of a pump and a
  wider size range. Its firmware was tested only on simulated electronics.
- **[OpenOPC Nano](nano/README.md)** is a module of 4.3 x 3.3 x 1.2 cm that goes inside other equipment.
  It has a routed board, and firmware that was tested only on simulated electronics.
- **[OpenOPC Trio](trio/README.md)** has three lasers in a row. It is meant to size particles by their
  flashes and by how long they take to pass from laser to laser. It has a full 3D model, but its board is not finished
  and it has no firmware.

> **Warning: this is an unbuilt design. Do not build or power it yet.**
>
> - Nothing here has been built or tested. Every performance number is calculated.
> - It uses a 100 mW class 3B laser, which can injure an eye instantly. No
>   independent laser safety specialist has checked the design.
> - The boards have been checked only on paper and in simulation, not by an
>   independent engineer. If you order them anyway, test the laser driver
>   with a resistor in place of the laser first.

## The four compared

**These numbers are calculated, and prices are partly estimates. Nothing has been built or measured yet.**
The sizing numbers come from the [same test](checks/sizing/SIZING.md) for all four, in the expected case, for ordinary
outdoor particles.

- **Nano** fits inside other equipment and costs the least. In return it samples the least air, and
  can't tell sizes between 0.45 and 0.9 µm apart.
- **Micro** covers the widest range of sizes and samples the most air, in a small box. In return its size
  errors are the largest, and nothing holds its air flow steady.
- **Light** sizes more accurately than Micro and sees smaller particles. Its flash at 0.3 µm stands 71 times above the noise,
  against 10 times for Micro. A pump and a flow sensor hold its air flow steady. In return it is bigger, costs more and stops at 10 µm.
- **Trio** sees the smallest particles, and it sizes them in two ways: by brightness and by flight time. In return it is the
  largest, needs the most power, costs the most and is the least finished.

| | Nano | Micro ¹ | Light | Trio |
| --- | --- | --- | --- | --- |
| **Instrument** | | | | |
| Outside size, cm | 4.3 x 3.3 x 1.2 | 10.5 x 4.3 x 4.5 | 17.7 x 8.8 x 9 | 18.4 x 10.4 x 10.8 |
| Power | 5 V, under 1 W | 5 V, about 1 W, 1.7 W at most | 5 V, about 2 W, 4 W at most | 12 V, about 11 W, 19 W at most ² |
| Parts cost | about $94 with the board, if you solder it | about $265 with boards | about $508, boards extra | about $3,300 to $4,200 with everything, partly estimated ⁷ |
| **Sizing** | | | | |
| Designed for, µm | 0.35 to 10 | 0.3 to 40 | 0.2 to 10, firmware from 0.3 so far | 0.15 to 10 |
| Smallest particle, half of them counted, µm | 0.31 | 0.26 | 0.18 | 0.11 |
| Flash at 0.3 µm, times the noise (more is better) | 5 | 10 | 71 | 298 |
| Largest size error | 8% | 18% | 10% | 17% |
| Two sizes are told apart if one is larger by | 63% ³ | 51% | 40% | 33% |
| **Air** | | | | |
| Moved by | fan | fan | rotary vane pump | rotary vane pump |
| Flow measured by | length of the flashes | length of the flashes | flow sensor | flow sensor |
| Flow held steady by | adjusting the fan | not held: 130 to 200 cm³ per minute, depending on the fan | adjusting the pump | adjusting the pump, planned |
| Clean air around the sample | no | no | yes | yes |
| Sample volume: air measured per minute, cm³ | 20 | 160 | 60 | 25 |
| Volume lit by the laser at any moment, mm³ ⁴ | 0.006 | 0.03 | 0.02 | 0.0002 for each laser |
| Particles per cm³ at which about 10% are missed ⁵ | 10,000 | 2,300 | 2,900 | far above 10,000 |
| **Light** | | | | |
| Laser, and its power at the air | red, 2 mW | red, 7 mW | red, 54 mW | green 25 mW, red 45 mW, violet 120 mW |
| Flashes are seen by | one bare photodiode | one photodiode with a curved mirror | one photodiode with a curved mirror | six sensors with lenses, at different angles |
| **Data** | | | | |
| Particles per cm³ in | 7 size classes | 23 size classes | 10 size classes | planned |
| Every single flash | yes | yes | yes | planned: three colours, five angles, flight time |
| Temperature, humidity, air pressure | no | temperature and humidity | all three | all three |
| Connection | USB, or serial lines to the host | USB-C, or serial lines to the host | USB-C | USB-C |
| Saves without a computer | no | memory card, but no clock battery | planned: memory card and clock battery ⁶ | planned: memory card and clock battery ² |
| **State** | | | | |
| Circuit boards | drawn | drawn | drawn | being redrawn |
| Firmware | tested in simulation | tested in simulation | tested in simulation | none yet |

None of them reports PM2.5 or any other mass yet, only numbers of particles by size.

1. Micro's column is for its new design. The files in `micro/` still show the older, larger one.
2. From Trio's present main board. The new one will have another processor, so these can change.
3. This fails our own limit of 60%. Nano can't tell sizes between 0.45 and 0.9 µm apart.
4. Cross section of the sampled air times the thickness of the light sheet. The smaller it is, the less often two particles
   are lit at once.
5. Two particles that cross the light together count as one. The firmware corrects for most of this.
6. Not on Light's present board (r6), which needs a computer to save results.
7. The bought parts are about $1,800 of this. The rest, boards and machined parts, has no real quote yet.

## What it looks like

These pictures are computer renderings of the 3D model of OpenOPC Light, not photos.
Nothing has been built yet.

<img src="light/images/closed.png" width="560" alt="The closed instrument, a black box 17.7 cm long, 8.8 cm deep and 9 cm tall on its feet, next to a soda can">

The box is about 18 x 9 x 9 cm, shown next to an ordinary 355 ml soda can. Air goes in through the steel tube on top.

![Inside the instrument, seen from behind, with the main parts labelled](light/images/inside.png)

With the cover off, seen from behind. Every hose and cable is drawn at its real length. Four screws aim the curved
mirror, and two more aim the laser. The laser is focused by turning a small wheel inside the optics block.

![Cut through the optics block, seen from above, showing the light path](light/images/light-path.png)

The light path, cut level and seen from above. A lens flattens the laser beam into a
sheet of light. When a particle crosses it, the curved mirror gathers part of the
scattered light onto the photodiode.

<img src="light/images/air-path.png" width="700" alt="Cut through the optics block, seen from the side, showing the air path">

The air path, cut upright through the jet. The laser sheet is drawn thicker than it is.
After the first filter, the air goes through a rotary vane pump and a second filter.
Part of it returns as the clean air around the sample. The rest goes through the flow tube,
which ends inside the box, and leaves through slots in the floor. The box has no exhaust pipe.

## OpenOPC Light targets

| | Target |
| --- | --- |
| Size range | 0.2 to 10 µm. By calculation, half of ordinary outdoor particles are still counted at 0.18 µm. The firmware's size classes start at 0.3 µm so far |
| Sample flow | 1 cm³/s, measured to within 5% |
| Concentration | up to about 600 particles/cm³ |
| Parts cost, without the assembled board | about $517 for the first one |

## What is here

- `light/`: everything that belongs to OpenOPC Light only
  - `cad/`: 3D model of the whole instrument, as STEP and editable source, with printing and
    assembly steps in its [README](light/cad/README.md)
  - `bom/`: [parts list](light/bom/README.md) with prices from December 2026
  - `analysis/`: calculations for the light, signal, noise, air, heat and laser safety, with their
    output. `instrument_model.py` estimates the whole instrument and makes the pulse height
    table used by the firmware
- `micro/`: the OpenOPC Micro concept: calculations, 3D model, firmware and parts list
- `nano/`: OpenOPC Nano: 3D model, board, firmware, calculations and parts list
- `trio/`: OpenOPC Trio: 3D model, calculations and parts list
- `electronics/`: KiCad detector board and main board for Light, see its
  [README](electronics/README.md)
- `checks/`: independent tests of the drawings, circuits and firmware, see
  [checks/README.md](checks/README.md)
- `firmware/`: program for Light's main board, tested only on simulated signals, see
  its [README](firmware/README.md)

### Run the model

The scripts in `light/analysis/` need Python 3.12 or newer with numpy. The scattering
scripts, `feasibility.py` and `instrument_model.py`, also need the
`sizedistmerge` package, and `instrument_model.py` needs miepython. Each script's
saved output is next to it.

```sh
python light/analysis/instrument_model.py   # a few minutes
```

## Safety

The planned laser is a 100 mW class 3B part. It can injure an eye instantly.
Read the warning at the top, then work through the
[laser safety checklist](SAFETY.md) before you connect the laser. It also lists
free laser safety courses.

## Licence

[MIT](LICENSE). The boards use parts from the KiCad libraries, see
[THIRD_PARTY.md](THIRD_PARTY.md).
