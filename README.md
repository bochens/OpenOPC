# OpenOPC

Open source optical particle counters built from cheap, easy to find parts.
Air is drawn through a thin sheet of laser light. Each particle scatters some of it. The
brightness of this scatter gives its size, and the count divided by the air volume gives
the concentration.

![The four OpenOPC instruments side by side at the same scale, next to a soda can. From left to right: Nano, Micro, Light and Trio](images/lineup.png)

The four designs at the same scale, from Nano to Trio. These are computer renderings,
and the shapes and sizes may still change.

- **OpenOPC Light** is the first instrument and the most complete design. It uses a small
  pump and a built-in flow meter. This page is about Light.
- **[OpenOPC Micro](micro/README.md)** has a fan instead of a pump and a wider size range, in a box of
  10.5 x 4.3 x 4.5 cm. It has two routed boards, and firmware that was tested only on simulated electronics.
- **[OpenOPC Nano](nano/README.md)** is a module of 4.3 x 3.3 x 1.2 cm that goes inside other equipment.
  It has a routed board, and firmware that was tested only on simulated electronics.
- **[OpenOPC Trio](trio/README.md)** has three lasers in a row. It is meant to size particles by their
  scatter and by how long they take to pass from laser to laser. It has a full 3D model, but its board is not finished.
  Of its firmware, only the code that counts and sizes particles exists.

## The four compared

These numbers are calculated, and prices are partly estimates.
The sizing numbers come from the [same test](checks/sizing/SIZING.md) for all four, in the expected case, for ordinary
outdoor particles.

- **Nano** fits inside other equipment and costs the least. In return it samples the least air, and
  can't tell sizes between 0.45 and 0.9 µm apart.
- **Micro** covers the widest range of sizes and samples the most air, in a small box. In return its size
  errors are the largest, and nothing holds its air flow steady.
- **Light** sizes more accurately than Micro and sees smaller particles. The scatter of a 0.3 µm particle stands 71 times above the noise,
  against 10 times for Micro. A pump and a flow sensor hold its air flow steady. In return it is bigger, costs more and stops at 10 µm.
- **Trio** sees the smallest particles, and it sizes them in two ways: by brightness and by flight time. In return it is the
  largest, needs the most power, costs the most and is the least finished.

| | Nano | Micro | Light | Trio |
| --- | --- | --- | --- | --- |
| **Instrument** | | | | |
| Outside size, cm | 4.3 x 3.3 x 1.2 | 10.5 x 4.3 x 4.5 | 17.7 x 8.8 x 9 | 18.4 x 10.4 x 10.8 |
| Power | 5 V, under 1 W | 5 V, about 1 W, 1.7 W at most | 5 V, about 2 W, 4 W at most | 12 V, about 11 W, 19 W at most ¹ |
| Parts cost | about $94 with the board, if you solder it | about $265 with boards | about $517, boards extra | about $3,300 to $4,200 with everything, partly estimated ² |
| **Sizing** | | | | |
| Designed for, µm | 0.35 to 10 | 0.3 to 40 | 0.2 to 10, firmware from 0.3 so far | 0.15 to 10 |
| Smallest particle, half of them counted, µm | 0.31 | 0.26 | 0.18 | 0.11 |
| Scatter at 0.3 µm, times the noise (more is better) | 5 | 10 | 71 | 298 |
| Largest size error | 8% | 18% | 10% | 4% |
| Two sizes are told apart if one is larger by | 63% ³ | 51% | 40% | 33% |
| **Air** | | | | |
| Moved by | fan | fan | rotary vane pump | rotary vane pump |
| Flow measured by | length of the scatter signal | length of the scatter signal | flow sensor | flow sensor |
| Flow held steady by | adjusting the fan | not held: 130 to 200 cm³ per minute, depending on the fan | adjusting the pump | adjusting the pump, planned |
| Clean air around the sample | no | no | yes | yes |
| Sample volume: air measured per minute, cm³ | 20 | 160 | 60 | 25 |
| Volume lit by the laser at any moment, mm³ ⁴ | 0.006 | 0.03 | 0.02 | 0.0002 for each laser |
| Particles per cm³ at which about 10% are missed ⁵ | 10,000 | 2,300 | 2,900 | far above 10,000 |
| **Light** | | | | |
| Laser, and its power at the air | red, 2 mW | red, 7 mW | red, 54 mW | green 25 mW, red 45 mW, violet 120 mW |
| Scatter is seen by | one bare photodiode | one photodiode with a curved mirror | one photodiode with a curved mirror | six sensors with lenses, at different angles |
| **Data** | | | | |
| Particles per cm³ in | 7 size classes | 23 size classes | 10 size classes | planned |
| Scatter signal of every particle | yes | yes | yes | planned: three colours, five angles, flight time |
| Temperature, humidity, air pressure | no | temperature and humidity | all three | all three |
| Connection | USB, or serial lines to the host | USB-C, or serial lines to the host | USB-C | USB-C |
| Saves without a computer | no | memory card, but no clock battery | planned: memory card and clock battery ⁶ | planned: memory card and clock battery ¹ |
| **State** | | | | |
| Circuit boards | drawn | drawn | drawn | being redrawn |
| Firmware | tested in simulation | tested in simulation | tested in simulation | only the counting code, tested in simulation |

None of them reports PM2.5 or any other mass yet, only numbers of particles by size.

1. From Trio's present main board. The new one will have another processor, so these can change.
2. The bought parts are about $1,800 of this. The rest, boards and machined parts, has no real quote yet.
3. Nano can't tell sizes between 0.45 and 0.9 µm apart, so it has no class edge there.
4. Cross section of the sampled air times the thickness of the light sheet. The smaller it is, the less often two particles
   are lit at once.
5. Two particles that cross the light together count as one. The firmware corrects for most of this.
6. Not on Light's present board (r6), which needs a computer to save results.

## What it looks like

These pictures are computer renderings of the 3D model of OpenOPC Light, not photos. In the two cut views the insides are
drawn light grey, so that the light and the air are easy to follow. The real parts are black. The laser beam is drawn
thicker than it is.

<img src="light/images/closed.png" width="560" alt="The closed instrument, a black box 17.7 cm long, 8.8 cm deep and 9 cm tall on its feet, next to a soda can">

The box is about 18 x 9 x 9 cm, shown next to an ordinary 355 ml soda can. Air goes in through the small funnel on top.
A hose fitting can take its place when you want to connect tubing. Power comes in through the USB-C port, from a
computer, a charger or an ordinary power bank.

![Inside the instrument, seen from behind, with the main parts labelled](light/images/inside.png)

With the cover off, seen from behind. Every hose and cable is drawn at its real length. Four screws aim the curved
mirror, and two more aim the laser. The laser is focused by turning a small wheel inside the optics block.

![Cut through the optics block, seen from above, showing the light path](light/images/light-path.png)

The light path, cut level and seen from above. A lens flattens the laser beam into a
sheet of light. When a particle crosses it, the curved mirror gathers part of the
scattered light onto the photodiode.

![Cut through the optics block, seen from the side. On the left with the funnel, on the right with the hose fitting and a hose](light/images/air-path.png)

The air path, cut upright through the jet. The funnel takes in open air. For tubing, a fitting with a 1/4 inch steel
tube takes the funnel's place. The funnel snaps in, the fitting is held by two screws, and both swap from outside. See
[Connecting a hose](light/cad/README.md#connecting-a-hose).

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
- `micro/`: OpenOPC Micro: 3D model, boards, firmware, calculations and parts list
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

Light's laser is class 3B. Work through the [laser safety checklist](SAFETY.md) before you
connect it. The checklist also lists free laser safety courses, and says where the steps for the
other three instruments are.

## Licence

[MIT](LICENSE). The boards use parts from the KiCad libraries, see
[THIRD_PARTY.md](THIRD_PARTY.md).
