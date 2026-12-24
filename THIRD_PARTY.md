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
The firmware of Light, Micro and Trio also downloads FatFs by ChaN, in ST's copy (a license
like BSD with one clause). `firmware/core/ffconf.h` holds FatFs's settings, under the
names that FatFs gives them. A compiled program contains parts of TinyUSB, ST's files and
FatFs, so anyone who hands out compiled files must include those licenses.

Trio's counting program also downloads ST's device files for the STM32N6 (Apache 2.0) and ST's drivers for it (BSD with three clauses). The letters on its
screen, `trio/firmware/counter/core/font.c`, are drawn from the [DejaVu fonts](https://dejavu-fonts.github.io/License.html), whose license allows this.
Trio's radio program is built with Espressif's ESP-IDF (Apache 2.0, with parts under other licenses that ESP-IDF lists).
