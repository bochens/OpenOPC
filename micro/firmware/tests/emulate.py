#!/usr/bin/env python3
"""Runs Micro's compiled program, byte for byte, on an emulated processor (firmware/tests/emulator.py) with stand-ins for
Micro's laser circuit, switches, fan, detector, air sensor and memory card.

Needs unicorn and numpy.  Build for the board first, then run it from the folder above (about 10 minutes and 1 minute):
    python tests/emulate.py build/board/micro
    python tests/emulate.py build/board/interlock_test
"""
import pathlib
import struct
import sys

import numpy as np

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[3] / "firmware/tests"))
from emulator import ADC1, ADC2, ADC3, ADC4, FLASH, GPIOA, GPIOB, MHZ, RCC, USART3, Chip, check, result

ELF = sys.argv[1]
SPI1, I2C1 = 0x40013000, 0x40005400


def crc(data, bits, poly, value=0):
    top = 1 << bits - 1
    for byte in data:
        for k in range(8):
            value = (value << 1 & 2 * top - 1) ^ (poly if bool(value & top) != bool(byte << k & 128) else 0)
    return value


class Card:
    """A memory card on SPI, formatted as FAT32"""

    def __init__(self):
        self.block, self.idle, self.tries, self.app = {}, True, 0, False
        self.cmd, self.reply, self.data, self.at = bytearray(), bytearray(), None, 0
        self.fastest_start, self.writes, self.busy = 0, 0, 0
        fat, size = 640, 81920
        boot = bytearray(512)
        boot[0:11] = b"\xeb\x58\x90MSDOS5.0"
        struct.pack_into("<HBHBHHBHHHII", boot, 11, 512, 1, 32, 2, 0, 0, 0xF8, 0, 63, 255, 0, size)
        struct.pack_into("<IHHIHH", boot, 36, fat, 0, 0, 2, 1, 6)
        boot[64], boot[66] = 0x80, 0x29
        boot[82:90] = b"FAT32   "
        boot[510:] = b"\x55\xaa"
        self.block[0] = bytes(boot)
        for k in (32, 32 + fat):
            self.block[k] = struct.pack("<III", 0x0FFFFFF8, 0x0FFFFFFF, 0x0FFFFFFF) + bytes(500)
        self.root = 32 + 2 * fat

    def command(self):
        c, v = self.cmd[0] & 63, int.from_bytes(self.cmd[1:5], "big")
        assert self.cmd[5] == crc(self.cmd[:5], 7, 9) * 2 + 1, "wrong check byte for the card"
        app, self.app, r = self.app, False, bytes([self.idle])
        if c == 0:
            self.idle, r = True, b"\x01"
        elif c == 8:
            r += bytes(self.cmd[1:5])
        elif c == 55:
            self.app = True
        elif c == 41 and app:
            self.tries += 1
            self.idle = self.tries < 4
            r = bytes([self.idle])
        elif c == 58:
            r += b"\xc0\xff\x80\x00"
        elif c == 13:
            r += b"\x00"
        elif c == 17:
            b = self.block.get(v, bytes(512))
            r += b"\xff\xfe" + b + struct.pack(">H", crc(b, 16, 0x1021))
        elif c == 24:
            self.at, self.data = v, bytearray()
        else:
            r = b"\x04"
        self.reply = bytearray(b"\xff" + r)

    def byte(self, out, selected):
        if not selected:
            self.cmd.clear()
            self.reply.clear()
            return 0xFF
        if self.reply:
            return self.reply.pop(0)
        if self.busy:
            self.busy -= 1
            return 0
        if self.data is not None:
            if self.data or out == 0xFE:
                self.data.append(out)
            if len(self.data) == 515:
                b = bytes(self.data[1:513])
                ok = crc(b, 16, 0x1021) == int.from_bytes(self.data[513:], "big")
                self.block[self.at], self.data = b, None
                self.reply = bytearray(b"\x05" if ok else b"\x0b")
                self.writes, self.busy = self.writes + 1, 200
            return 0xFF
        if self.cmd or out & 0xC0 == 0x40:
            self.cmd.append(out)
            if len(self.cmd) == 6:
                self.command()
                self.cmd.clear()
        return 0xFF

    def file(self, number):
        directory = self.block.get(self.root, bytes(512))
        for k in range(0, 512, 32):
            e = directory[k:k + 32]
            if e[:11] == b"OPC%05dTXT" % number:
                first = struct.unpack_from("<H", e, 26)[0] | struct.unpack_from("<H", e, 20)[0] << 16
                size = struct.unpack_from("<I", e, 28)[0]
                # the only file that grows: its blocks follow each other
                return b"".join(self.block.get(self.root + first - 2 + i, bytes(512)) for i in range(size // 512 + 1))[:size]
        return b""


class Micro(Chip):
    """The instrument around the processor. The circuit is as in sim_board.c."""
    IRQ = {"DMA": 11, "COVER": 23, "USART": 39, "TIM7": 55}
    RAM_SIZE = 96 * 1024
    BLOCK = 1024
    USART = USART3
    COVER_LINE = 9

    def __init__(self, flash=None, seed=1, reset=1 << 27):
        self.trap = self.front = self.rear = True
        self.load = "laser"
        self.stray_na, self.per_cm3 = 20.0, 1000.0
        self.c31 = self.ma = self.mw = self.speed = 0.0
        self.sense_driven = self.trigger = 0
        self.card, self.spi_in, self.wire = Card(), 0xFF, bytearray()
        super().__init__(ELF, flash, seed)
        self.reg[RCC + 0x94] = reset                           # why the chip started

    def written(self, a, v):
        if a in (GPIOA, GPIOB):
            self.sense_driven += self.mode(GPIOA, 9) == 1 or self.mode(GPIOB, 9) == 1
        elif a == GPIOB + 0x18 and v & 1 << 6:
            self.trigger += 1
        elif a == SPI1 + 0x0C:
            assert self.mode(GPIOB, 3) == self.mode(GPIOB, 4) == self.mode(GPIOB, 5) == 2, "card pins not set up"
            assert self.r(GPIOB + 0x20) >> 12 & 0xFFF == 0x555, "card pins on the wrong part of the chip"
            speed = 170 / (2 if self.r(RCC + 8) >> 13 & 1 else 1) / (2 << (self.r(SPI1) >> 3 & 7))
            if self.card.idle:
                self.card.fastest_start = max(self.card.fastest_start, speed)
            self.cycles += 8 * MHZ / speed
            self.spi_in = self.card.byte(v & 255, self.level(GPIOB, 12) is False)
        elif a == I2C1 + 4 and v & 1 << 13:                    # start: the air sensor answers 9 ms after a request
            address, n, read = v >> 1 & 127, v >> 16 & 255, v >> 10 & 1
            assert address == 0x44, "wrong address on the air sensor's wires"
            if read:
                t, h = struct.pack(">H", 0x6378), struct.pack(">H", 0x6872)
                self.wire = bytearray(t + bytes([crc(t, 8, 0x31, 255)]) + h + bytes([crc(h, 8, 0x31, 255)]))
            self.cycles += (n + 1) * 90 * MHZ

    def more_read(self, a):
        if a == SPI1 + 8:
            return 3                                           # sent and received
        if a == SPI1 + 0x0C:
            return self.spi_in
        if a == I2C1 + 0x18:
            return 0x6A | (4 if self.wire else 0)              # always ready, never an error
        if a == I2C1 + 0x24:
            return self.wire.pop(0) if self.wire else 0
        return None

    def pins(self, port):
        if port == GPIOA:
            return self.arm << 9
        line = bool(self.level(GPIOA, 8))
        return (line if self.trap and self.front else not self.rear) << 9

    def adc(self, base, channel):
        temp = 0.999 if self.load != "laser" else 0.5
        volts = {(ADC1, 3): 0.0, (ADC1, 4): self.mw * 0.033 + 0.004, (ADC2, 4): 2.51, (ADC3, 12): self.ma * 0.086,
                 (ADC3, 1): temp * 3.3}[base, channel]
        return int(min(4095, max(0, volts / 3.3 * 4095 + self.rng.normal(0, 0.7))))

    def circuit(self, ms):
        arm = bool(self.level(GPIOA, 8)) and self.trap and self.front and self.rear
        if self.arm and not arm:
            self.edge(9, "COVER")
        self.arm = arm
        volts = self.dac(1)
        aim = max(0.2, volts) / 3 if volts is not None else 0
        self.c31 = self.c31 + (aim - self.c31) * (1 - np.exp(-ms / 31)) if arm else 0
        self.ma = self.c31 / 732 * 100 / 4.3 * 1000
        self.mw = max(0, self.ma - 11) * 0.75 if self.load == "laser" else 0
        self.speed += (bool(self.level(GPIOA, 10)) - self.speed) * ms / 300

    def samples(self):
        n, t = self.BLOCK, np.arange(self.BLOCK)
        na, noise = np.zeros(n), self.rng.normal(0, 1, (3, n))
        for _ in range(self.rng.poisson(self.per_cm3 * 2.69e-6 * n * self.speed)):
            sd = 6.75 / self.rng.uniform(1.6, 3.8)
            height = 6 if self.rng.random() < 0.98 else 1500    # a few large ones use the third signal
            na += height * self.mw / 7.5 * np.exp(-0.5 * ((t - self.rng.uniform(0, n)) / sd)**2)
        high = np.minimum(3.25, 0.30 + 0.0136 * na + 0.0015 * noise[0])
        low = np.maximum(0.70, 1.65 - 0.00086 * na - 0.001 * self.stray_na * self.mw / 7.5 + 0.0007 * noise[1])
        big = 3.0 - 0.000035 * na + 0.00075 * noise[2]
        return tuple(v / 3.3 * 4095 for v in (high, low, big))


def bench():
    """The program that tries to defeat the switches"""
    n = Micro()
    n.load = "resistor"
    n.run(4500)
    check(n.ma < 0.1, "waits 5 s before it drives anything")
    n.run(1000)
    check(n.ma > 30 and n.sense_driven > 0, "drives all lines: %.0f mA with everything closed" % n.ma)
    for name in ("trap", "front", "rear"):
        setattr(n, name, False)
        n.run(100)
        check(n.level(GPIOA, 8) is True and n.ma < 0.1, name + " switch open: it still drives, and no current flows")
        setattr(n, name, True)
    n.load = "laser"
    n.run(50)
    check(n.level(GPIOA, 8) is not True and n.ma < 0.1, "stops when it sees the laser's thermistor")


def main():
    if "interlock" in ELF:
        bench()
        return result()
    n = Micro()
    n.run(400)
    n.say("status")
    n.run(200)
    check(b'"micro ' in n.out, "starts, and answers on the serial lines")
    check(b'"memory card","message":"ready"' in n.out, "finds the memory card, clock at %.0f kHz at first" % (1000 * n.card.fastest_start))
    check(n.card.fastest_start <= 0.4, "the card starts at 400 kHz or less")
    n.front = n.rear = False
    n.run(400)
    n.front = n.rear = True
    n.run(200)
    n.say("set interval 1")
    n.run(50)
    n.say("laser setup 21")
    check(n.until("laser on", 15000), "laser on in setup: %.1f mA, %.1f mW" % (n.ma, n.mw))
    n.run(5500)
    n.say("laser store")
    n.run(100)
    n.say("laser off")
    n.run(100)
    check(n.ma < 0.5, "laser off by command")
    n.say("set autostart 1")
    n.run(100)
    n.say("save")
    n.run(300)
    n.out.clear()
    n.say("start")
    check(n.until('"counting"', 30000), "air and laser start")
    n.out.clear()
    n.run(3500)
    print("      ", bytes(n.out).decode(errors="replace").strip().splitlines()[-1][:1100])
    check(b'"result"' in n.out, "gives results, laser at %.2f mW" % n.mw)
    check(b'"air_c":23.0,"humidity":45' in n.out, "reads the air sensor")
    check(n.trigger >= 2, "%d pulses on the trigger line" % n.trigger)
    n.say("pulses raw")
    n.run(1000)
    n.rear = False
    n.run(3)
    check(n.level(GPIOA, 8) is not True and n.dac(1) is None, "cover switch opened: both laser pins off within 3 ms")
    n.rear = True
    n.run(12000)
    check(n.ma < 0.5, "stays off when the switch closes again")
    text = n.card.file(1)
    check(text.count(b'"type":"result"') >= 3 and b"a switch opened" in text, "%d bytes in the file on the card, %d results" %
          (len(text), text.count(b'"type":"result"')))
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
    m = Micro(flash=bytearray(flash), seed=2, reset=1 << 29)
    m.run(9500)
    check(m.level(GPIOA, 10) is False and m.ma < 0.5, "after a restart by the watchdog it does not start by itself")
    m = Micro(flash=flash, seed=3)
    check(m.until("laser on", 20000), "after a power cut it does, with the stored light: %.2f mW" % m.mw)
    return result()


if __name__ == "__main__":
    sys.exit(main())
