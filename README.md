# OpenOPC

Open source optical particle counters built from parts that anyone can buy.
Air is drawn through a thin sheet of laser light. Each particle scatters some of it. The
brightness of this scatter gives its size, and the count divided by the air volume gives
the concentration.

![The four OpenOPC instruments side by side at the same scale, next to a soda can. From left to right: Nano, Micro, Light and Trio](images/lineup.png)

Nano, Micro, Light and Trio at the same scale, as computer renderings.

- **[OpenOPC Nano](nano/README.md)** is a module of 4.3 x 3.3 x 1.2 cm that goes inside other equipment.
- **[OpenOPC Micro](micro/README.md)** covers the widest range of sizes, from fine particles to coarse dust, in a small box. A fan moves the air.
- **[OpenOPC Light](light/cad/README.md)** counts accurately in a steady, measured air flow. It has a pump, a flow sensor and filtered air around the sample.
- **[OpenOPC Trio](trio/README.md)** sends every particle through three lasers. It sizes them by brightness and by flight time.

## Design specifications

Calculated for ordinary outdoor particles. All four go through the [same size test](checks/sizing/SIZING.md).

| | Nano | Micro | Light | Trio |
| --- | --- | --- | --- | --- |
| **Best for** | building into other devices | a wide size range in a small box | accurate counts, on a desk or in the field | research and the smallest particles |
| **Particles** | | | | |
| Size range | 0.35 to 10 µm | 0.3 to 40 µm | 0.2 to 10 µm | 0.15 to 10 µm |
| Size accuracy | within 8% | within 19% | within 10% | within 4% |
| Signal at 0.3 µm, times the noise | 5 | 10 | 71 | 298 |
| Highest concentration, particles per cm³ | 10,000 | 2,300 | 2,900 | over 10,000 |
| **Air** | | | | |
| Air sampled per minute | 20 cm³ | 160 cm³ | 60 cm³ | 25 cm³ |
| Volume lit by the laser | 0.006 mm³ | 0.03 mm³ | 0.02 mm³ | 0.0002 mm³ for each laser |
| Air moved by | fan | fan | rotary vane pump | rotary vane pump |
| Air flow measured by | speed of the particles | speed of the particles | flow sensor | flow sensor |
| Filtered air around the sample | no | no | yes | yes |
| **Light** | | | | |
| Laser | red | red | red | green, red and violet |
| Laser power at the air | 2 mW | 7 mW | 54 mW | 25, 45 and 120 mW |
| Light sensors | 1 | 1, with a curved mirror | 1, with a curved mirror | 6, at different angles |
| **Data** | | | | |
| Counts by size | 7 classes | 23 classes | 11 classes | a size for every particle |
| Signal of every particle | yes | yes | yes | yes, in three colours |
| Also measures | | temperature, humidity | temperature, humidity, air pressure | temperature, humidity, air pressure |
| Connection | USB or serial | USB-C or serial | USB-C | USB-C |
| Data goes to | computer or host device | memory card, computer or host device | computer | computer |
| **Box** | | | | |
| Size | 4.3 x 3.3 x 1.2 cm | 10.5 x 4.3 x 4.5 cm | 17.7 x 8.8 x 9 cm | 18.4 x 10.4 x 10.8 cm |
| Power | 5 V, 1 W | 5 V, 1 W | 5 V, 2 W | 12 V, 11 W |
| Parts cost | $94 | $265 | $517 plus circuit boards | $3,300 to $4,200 |

Size accuracy is the largest error for ordinary outdoor particles. At the highest concentration, about one particle in ten is missed because
two cross the light together. Prices are for the parts of one instrument, in US dollars, from December 2026.

## What it looks like

These pictures are computer renderings of the 3D model of OpenOPC Light, not photos.

<img src="light/images/closed.png" width="560" alt="The closed instrument, a black box 17.7 cm long, 8.8 cm deep and 9 cm tall on its feet, next to a soda can">

The box is about 18 x 9 x 9 cm, shown next to an ordinary 355 ml soda can. Air goes in through the small funnel on top.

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
| Size range | 0.2 to 10 µm. By calculation, half of ordinary outdoor particles are still counted at 0.18 µm. |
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
- `trio/`: OpenOPC Trio: 3D model, counting code, calculations and parts list
- `electronics/`: KiCad detector board and main board for Light, see its
  [README](electronics/README.md)
- `checks/`: independent tests of the drawings, circuits and firmware, see
  [checks/README.md](checks/README.md)
- `firmware/`: program for Light's main board, see its [README](firmware/README.md)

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
