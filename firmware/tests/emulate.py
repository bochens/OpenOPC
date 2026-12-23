#!/usr/bin/env python3
"""Runs the compiled program, byte for byte, on an emulated processor (emulator.py) with stand-ins for the laser circuit,
the cover switches, the pump, the detector, the air sensors in and outside the box, the memory card and the battery-backed clock.

USB is not emulated: the five functions of board/usb.c are replaced, and everything else is the real program.

Needs unicorn and numpy.  Build for the board first, then run it from the folder above (about 15 minutes):
    python tests/emulate.py build/board/openopc
"""
import pathlib
import struct
import subprocess
import sys
import tempfile

import numpy as np

from emulator import ADC1, ADC2, ADC3, FLASH, GPIOA, GPIOB, MHZ, RCC, Card, Chip, Clock, OutsideSensor, check, crc, result

ELF = sys.argv[1]
SPI2, I2C1, DAC2 = 0x40003800, 0x40005400, 0x50000C00
USB, LINE = 0x4002F000, 0x30000000      # free addresses, for the replaced functions
T0 = 1800000000                         # 15 January 2027, 08:00:00
LOW_NA = 3.3 / 4095 / 0.000499           # one count of the low-gain channel
DARK_NA = 1.0 / 0.000499                 # the detector's level in the dark

# The functions of board/usb.c, passing everything on to this script
STUBS = {
    "usb_start": "bx lr",
    "usb_poll": "bx lr",
    "usb_line": "movw r3,#0xF000; movt r3,#0x4002; ldr r0,[r3]; bx lr",
    "board_write": "movw r3,#0xF000; movt r3,#0x4002; str r0,[r3,#4]; str r1,[r3,#8]; movs r0,#1; bx lr",
    "board_write_room": "mov.w r0,#8192; bx lr",
}


def assemble(text):
    with tempfile.TemporaryDirectory() as d:
        source = ".syntax unified\n.thumb\n" + text.replace(";", "\n") + "\n"
        subprocess.run(["arm-none-eabi-as", "-mcpu=cortex-m4", "-o", d + "/a.o"], input=source, text=True, check=True)
        subprocess.run(["arm-none-eabi-objcopy", "-O", "binary", d + "/a.o", d + "/a.bin"], check=True)
        return pathlib.Path(d, "a.bin").read_bytes()


class Light(Chip):
    """The instrument around the processor. The circuit is as in sim_board.c."""
    IRQ = {"DMA": 11, "COVER": 23, "TIM7": 55}
    RAM_SIZE = 128 * 1024
    BLOCK = 1024
    COVER_LINE = 9

    def __init__(self, flash=None, seed=1, reset=1 << 27, card=None, clock=None):
        self.trap = self.front = self.rear = True
        self.stray_na, self.per_cm3 = 200.0, 300.0
        self.c29 = self.ma = self.light = self.flow = self.ms = 0.0
        self.sense_driven = 0
        self.card, self.spi_in, self.wire = card or Card(), 0xFF, bytearray()
        self.clock, self.sensor, self.text = clock or Clock(), 0, 0
        self.outside = OutsideSensor()
        super().__init__(ELF, flash, seed)
        self.reg[RCC + 0x94] = reset                           # why the chip started
        self.u.mem_map(LINE, 4096)
        for name, text in STUBS.items():
            self.u.mem_write(self.sym[name] & ~1, assemble(text))
        self.flash_errors = 0

    def written(self, a, v):
        if self.clock.write(self, a, v):
            return
        self.outside.write(self, a, v)
        if a in (GPIOA, GPIOB):
            self.sense_driven += self.mode(GPIOA, 9) == 1 or self.mode(GPIOB, 9) == 1
        elif a == USB + 4:
            self.text = v
        elif a == USB + 8:
            self.out += self.u.mem_read(self.text, v)
        elif a == SPI2 + 0x0C:
            assert self.mode(GPIOB, 13) == self.mode(GPIOB, 14) == self.mode(GPIOB, 15) == 2, "card pins not set up"
            assert self.r(GPIOB + 0x24) >> 20 & 0xFFF == 0x555, "card pins on the wrong part of the chip"
            speed = 170 / (2 if self.r(RCC + 8) >> 10 & 1 else 1) / (2 << (self.r(SPI2) >> 3 & 7))
            if self.card.idle:
                self.card.fastest_start = max(self.card.fastest_start, speed)
            self.cycles += 8 * MHZ / speed
            self.spi_in = self.card.byte(v & 255, self.level(GPIOB, 12) is False)
        elif a == I2C1 + 4 and v & 1 << 13:
            self.talk(v >> 1 & 127, v >> 16 & 255, v >> 10 & 1)
        elif a == I2C1 + 0x28:                                 # a byte to a sensor: for the BME280, where to read
            self.register = v

    def talk(self, address, n, read):
        assert address in (0x25, 0x76), "nobody has address %d on the sensors' wires" % address
        self.cycles += (n + 1) * 90 * MHZ
        if not read:
            return
        if address == 0x25:                                    # the flow sensor, 1006.5 hPa and 25 C
            pa = (37.98 * self.flow + 4.34 * self.flow**2) * 1006.5 / 966
            words = [struct.pack(">h", int(round(x))) for x in (pa * 240, 25 * 200, 240)]
            self.wire = bytearray(b"".join(w + bytes([crc(w, 8, 0x31, 255)]) for w in words))
            return
        # the worked example of the Bosch data sheet
        t, p = 519888, 415148
        cal = struct.pack("<HhhHhhhhhhhh", 27504, 26435, -1000, 36477, -10685, 3024, 2855, 140, -7, 15500, -14600, 6000)
        self.wire = bytearray({0xD0: b"\x60", 0x88: cal + b"\0\x4b", 0xE1: bytes([0x72, 1, 0, 0x13, 0x29, 3, 30]),
                               0xF7: bytes([p >> 12, p >> 4 & 255, p << 4 & 255, t >> 12, t >> 4 & 255, t << 4 & 255,
                                            0x6A, 0])}[self.register])

    def more_read(self, a):
        if a == USB:                                           # usb_line(): a command, or none
            if b"\n" not in self.inbox:
                return 0
            line, _, rest = bytes(self.inbox).partition(b"\n")
            self.inbox = bytearray(rest)
            self.u.mem_write(LINE, line + b"\0")
            return LINE
        if a == OutsideSensor.PORT + 0x10:
            return self.outside.level(self)
        if a == SPI2 + 8:
            return 3                                           # sent and received
        if a == SPI2 + 0x0C:
            return self.spi_in
        if a == I2C1 + 0x18:
            return 0x6A | (4 if self.wire else 0)              # always ready, never an error
        if a == I2C1 + 0x24:
            return self.wire.pop(0) if self.wire else 0
        return self.clock.read(self, a)

    def pins(self, port):
        if port == GPIOA:
            return self.arm << 9
        on = bool(self.level(GPIOA, 8))
        both = self.trap and self.front
        return ((both or not self.rear) if on else (not both and not self.rear)) << 9

    def adc(self, base, channel):
        volts = {(ADC1, 3): 0.002, (ADC1, 4): 1.2 * self.light, (ADC2, 4): 2.5, (ADC3, 12): self.ma / 50 + 0.008,
                 (ADC3, 1): 0.47 * 3.3}[base, channel]
        return int(min(4095, max(0, volts / 3.3 * 4095 + self.rng.normal(0, 0.7))))

    def circuit(self, ms):
        self.ms += ms
        arm = bool(self.level(GPIOA, 8)) and self.trap and self.front and self.rear
        if self.arm and not arm:
            self.edge(9, "COVER")
        self.arm = arm
        volts = self.dac(1)
        aim = max(0.2, volts) / 3 if volts is not None else 0
        self.c29 = self.c29 + (aim - self.c29) * (1 - np.exp(-ms / 31)) if arm else 0
        self.ma = self.c29 / 732 * 100 * 1000
        self.light = max(0, self.ma - 60) / 70
        pump = 0.0
        if self.level(GPIOA, 10):
            set_v = min(3.1, self.r(DAC2 + 8) / 4095 * 3.3)
            pump = 0.6 + 56 * (0.6 / 9.76 - (set_v - 0.6) / 49.2)
        self.flow += (0.5 * max(0, pump - 0.6) - self.flow) * ms / 300

    def samples(self):
        n, t = self.BLOCK, np.arange(self.BLOCK)
        na = np.full(n, DARK_NA + self.stray_na * self.light)
        for _ in range(self.rng.poisson(self.per_cm3 * self.flow * 1e-6 * n)):
            sd = 4.5 / max(self.flow, 0.05)
            na += 20 * self.light * np.exp(-0.5 * ((t - self.rng.uniform(0, n)) / sd)**2)
        na += self.rng.normal(0, 0.2, n)
        low = na / LOW_NA
        return np.maximum(25, 16 * low - 15 * self.r(0x50000808)), low


def last(text):
    return bytes(text).decode(errors="replace").strip().splitlines()[-1]


def main():
    n = Light()
    n.run(1500)
    n.say("status")
    n.run(200)
    check(b'"type":"status"' in n.out, "starts and answers")
    check(b'"memory card","message":"ready"' in n.out,
          "finds the memory card, clock at %.0f kHz at first" % (1000 * n.card.fastest_start))
    check(n.card.fastest_start <= 0.4, "the card starts at 400 kHz or less")
    check(b'"utc":""' in n.out, "says that the clock is not set")
    n.say("time %d" % T0)
    n.run(100)
    check(b"time set" in n.out and b"2027-01-15T08:00:00Z" in n.out, "takes the time")
    check(b"pressure_hpa\":1006.5" in n.out, "reads the air sensor")
    n.run(2000)
    n.out.clear()
    n.say("status")
    n.run(100)
    check(b'"air_c":12.0' in n.out and b'"humidity":60' in n.out and n.outside.readings, "reads the sensor outside the box")
    check(n.outside.shortest >= 9.9, "its clock wire holds each level for %.0f us or more" % n.outside.shortest)
    n.outside.fitted = False
    n.run(2200)
    n.out.clear()
    n.say("status")
    n.run(100)
    check(b'"air_c":null' in n.out and b"is it plugged in?" in n.out, "says so when that sensor is pulled out")
    n.outside.fitted = True
    n.front = n.rear = False
    n.run(400)
    n.front = n.rear = True
    n.run(200)
    n.say("set interval 1")
    n.say("set monitor 1")
    n.run(100)
    for ma in range(71, 141, 10):
        n.out.clear()
        n.say("laser on %d" % min(ma, 130))
        ok = n.until("laser on", 15000)
        n.run(1200)
        n.say("laser monitor store")
        n.run(50)
        n.say("laser off")
        n.run(100)
        check(ok and b'"error"' not in n.out and n.ma < 0.5, "laser on at %d mA, trap signal stored, off" % min(ma, 130))
    n.out.clear()
    n.say("set laser_ma 120")
    n.say("set autostart 1")
    n.run(50)
    n.say("save")
    n.run(300)
    check(b'"error"' not in n.out and n.out.count(b'"ok"') == 3, "settings taken and saved")
    n.out.clear()
    n.say("start")
    ok = n.until('"counting"', 40000)
    check(ok, "pump and laser start: %.1f mA, %.2f cm3/s" % (n.ma, n.flow))
    if not ok:
        print(bytes(n.out).decode(errors="replace"))
        return result()
    n.out.clear()
    n.run(4500)
    print("      ", last(n.out)[:1200])
    check(n.out.count(b'"result"') >= 3, "%d results" % n.out.count(b'"result"'))
    check(b"clock not set" not in n.out and b"pulses lost" not in n.out, "no warning about clock, card or lost pulses")
    n.say("pulses raw")
    n.run(1000)
    n.rear = False
    n.run(3)
    check(n.level(GPIOA, 8) is not True and n.dac(1) is None, "cover opened: both laser pins off within 3 ms")
    n.rear = True
    n.run(12000)
    check(n.ma < 0.5, "stays off when the switch closes again")
    text = n.card.file(1)
    results = [x for x in text.splitlines() if b'"type":"result"' in x]
    seen = [int(x.split(b'"unix_s":')[1].split(b",")[0]) for x in results]
    check(len(results) >= 4 and b"measurement stopped" in text and b'"type":"settings"' in text,
          "%d bytes in the file on the card, %d results" % (len(text), len(results)))
    check(all(b - a in (1, 2) for a, b in zip(seen, seen[1:])), "their times are 1 s apart: %s" % seen)
    entry = n.card.block[n.card.root][:32]
    date = struct.unpack_from("<HH", entry, 22)
    check(date[1] == (2027 - 1980) << 9 | 1 << 5 | 15 and date[0] >> 11 == 8, "the file has today's date")
    left, size = n.stack_left()
    check(left > 1000, "stack: %d of %d bytes never used" % (left, size))
    n.print_times()
    check(n.longest_feed < 125000 * MHZ, "longest time between watchdog signals %.0f ms of 250" % (n.longest_feed / MHZ / 1000))
    check(n.flash_errors == 0, "flash written only where it was erased")
    check(n.sense_driven == 0, "the two sense pins were never outputs")

    # The power comes back, first as after a restart by the watchdog
    n.front = n.rear = False
    n.run(400)
    n.front = n.rear = True
    n.run(200)
    flash = bytearray(n.u.mem_read(FLASH, 128 * 1024))
    n.clock.set_at -= n.ms + 86400e3                           # a day without power: only the battery
    m = Light(flash=bytearray(flash), seed=2, reset=1 << 29, clock=n.clock)
    m.run(8000)
    check(m.level(GPIOA, 10) is False and m.ma < 0.5, "after a restart by the watchdog it does not start by itself")
    check(b'"utc":"2027-01-16T08:0' in m.out, "the clock went on for a day without power")
    m = Light(flash=flash, seed=3, clock=Clock(crystal=False))
    check(m.until('"laser on"', 30000), "after a power cut it does: %.1f mA" % m.ma)
    m.say("time %d" % T0)
    m.run(100)
    check(b"the clock does not run" in m.out, "a board without a crystal still measures, and says so")
    check(n.clock.charging + m.clock.charging == 0, "never charges the battery")
    return result()


if __name__ == "__main__":
    sys.exit(main())
