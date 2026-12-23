# Work from others

The MIT license in `LICENSE` covers the OpenOPC work: code, housing, boards,
data and documents.

The board files, their outputs, and the board parts in the 3D model (`light/cad` and `micro/cad`) use symbols, footprints and 3D shapes from the
[KiCad libraries](https://www.kicad.org/libraries/license/). Those are licensed
under CC-BY-SA 4.0, with an exception that lets a design using them carry any
license. Anyone who redistributes the library parts as a collection must keep
the CC-BY-SA 4.0 license.

The firmware contains no code from others. Its build downloads TinyUSB (MIT),
ST's device files for the STM32G4 (Apache 2.0) and Arm's CMSIS 6 (Apache 2.0).
A compiled program contains parts of the first two, so anyone who hands out
compiled files must include those licenses.
