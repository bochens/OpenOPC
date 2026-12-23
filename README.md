# OpenOPC

An open source optical particle counter built from cheap, easy to find parts.
Air is drawn through a thin sheet of laser light. Each particle makes a flash,
the flash height gives its size, and the count divided by the air volume gives
the concentration. A built-in flow meter measures that volume.

> **Warning: this is an unbuilt design. Do not build or power it yet.**
>
> - Nothing here has been built or tested. Every performance number is calculated.
> - It uses a 100 mW class 3B laser, which can injure an eye instantly. No
>   qualified laser safety person has checked the design.
> - The boards have been checked only on paper and in simulation, not by an
>   independent engineer. If you order them anyway, test the laser driver
>   with a resistor in place of the laser first.

## Version 1 targets

| | Target |
| --- | --- |
| Size range | 0.3 to 10 µm |
| Sample flow | 1 cm³/s, measured to within 5% |
| Concentration | up to about 600 particles/cm³ |
| Parts cost, without the assembled board | about $434 for the first one |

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
Read the warning at the top. A qualified laser safety person has to approve the
setup before the laser is first switched on.

## Licence

[MIT](LICENSE). The boards use parts from the KiCad libraries, see
[THIRD_PARTY.md](THIRD_PARTY.md).
