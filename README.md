# OpenOPC

An open source optical particle counter built from cheap, easy to find parts.
Air is drawn through a thin sheet of laser light. Each particle makes a flash,
the flash height gives its size, and the count divided by the air volume gives
the concentration. A built-in flow meter measures that volume.

> **Warning: this is an unbuilt design. Do not build or power it yet.**
>
> - Nothing here has been built or tested. Every performance number is calculated.
> - It uses a 100 mW class 3B laser, which can injure an eye instantly. No
>   independent laser safety specialist has checked the design.
> - The boards have been checked only on paper and in simulation, not by an
>   independent engineer. If you order them anyway, test the laser driver
>   with a resistor in place of the laser first.

## What it looks like

These pictures are computer renderings of the 3D model of version 1, called OpenOPC Light, not photos.
Nothing has been built yet.

<img src="docs/images/closed.png" width="560" alt="The closed instrument, a black box 17.7 cm long, 8.8 cm deep and 9 cm tall on its feet, next to a soda can">

The box is about 18 x 9 x 9 cm, shown next to an ordinary 355 ml soda can. Air goes in through the steel tube on top.

![Inside the instrument, seen from behind, with the main parts labelled](docs/images/inside.png)

With the cover off, seen from behind. Three screws with springs aim the curved mirror. The laser is focused by
turning a small wheel inside the optics block. The soft air tubes and the wires are not drawn.

![Cut through the optics block, seen from above, showing the light path](docs/images/light-path.png)

The light path, cut level and seen from above. A lens flattens the laser beam into a
sheet of light. When a particle crosses it, the curved mirror gathers part of the
scattered light onto the photodiode.

<img src="docs/images/air-path.png" width="700" alt="Cut through the optics block, seen from the side, showing the air path">

The air path, cut upright through the jet. The laser sheet is drawn thicker than it is.
After the first filter, the air goes through a rotary vane pump and a second filter.
Part of it returns as the clean air around the sample. The rest goes through the flow tube,
which ends inside the box, and leaves through slots in the floor. The box has no exhaust pipe.

## Version 1 targets

| | Target |
| --- | --- |
| Size range | 0.3 to 10 µm |
| Sample flow | 1 cm³/s, measured to within 5% |
| Concentration | up to about 600 particles/cm³ |
| Parts cost, without the assembled board | about $571 for the first one |

## What is here

- `analysis/`: feasibility model (light collection, signal, noise, overlap) and its output
- `analysis/instrument_model.py`: whole-instrument estimate with the chosen parts (jet, laser sheet, noise, sizing, counting error) and the pulse height table used by the firmware
- `cad/opc_single_collection_axis.scad`: first optical layout, in OpenSCAD
- `cad/v1/`: 3D model of the whole version 1 instrument, as STEP and editable source
- `electronics/`: KiCad detector board and main board, see its
  [README](electronics/README.md)
- `firmware/`: program for the main board, tested only on simulated signals, see
  its [README](firmware/README.md)
- `bom/`: parts list with prices from December 2026
- `micro/`: OpenOPC Micro, a second instrument with a fan instead of a pump and a wider size
  range. A calculated concept with a 3D model, see its [README](micro/README.md)

### Run the model

The scripts in `analysis/` need Python 3.12 or newer with numpy. The scattering
scripts, `feasibility.py` and `instrument_model.py`, also need the
`sizedistmerge` package, and `instrument_model.py` needs miepython. Each script's
saved output is next to it.

```sh
python analysis/instrument_model.py   # about 1 minute
```

## Safety

The planned laser is a 100 mW class 3B part. It can injure an eye instantly.
Read the warning at the top, then work through the
[laser safety checklist](SAFETY.md) before you connect the laser. It also lists
free laser safety courses.

## Licence

[MIT](LICENSE). The boards use parts from the KiCad libraries, see
[THIRD_PARTY.md](THIRD_PARTY.md).
