# OpenOPC

Open source optical particle counters built from cheap, easy to find parts.
Air is drawn through a thin sheet of laser light. Each particle makes a flash,
the flash height gives its size, and the count divided by the air volume gives
the concentration.

![The four OpenOPC instruments side by side at the same scale, next to a soda can. From left to right: Nano, Micro, Light and Trio](images/lineup.png)

The four designs at the same scale, from Nano to Trio. These are computer renderings. None of them has been built yet,
and the shapes and sizes may still change. The picture shows earlier housings of Trio and Nano.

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
| Size range | 0.3 to 10 µm, and smaller if possible. By calculation, half of ordinary outdoor particles are still counted at 0.18 µm |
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
