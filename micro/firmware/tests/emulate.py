#!/usr/bin/env python3
"""Runs Micro's compiled program, byte for byte, on an emulated processor (firmware/tests/emulator.py) with stand-ins for
Micro's laser circuit, switches, fan, detector, air sensor, memory card and battery-backed clock.

Needs unicorn and numpy.  Build for the board first, then run it from the folder above (about 10 minutes and 1 minute):
    python tests/emulate.py build/board/micro
    python tests/emulate.py build/board/interlock_test
"""
import pathlib
import struct
import sys

import numpy as np

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[3] / "firmware/tests"))
from emulator import ADC1, ADC2, ADC3, ADC4, FLASH, GPIOA, GPIOB, MHZ, RCC, USART3, Card, Chip, Clock, check, crc, result

ELF = sys.argv[1]
SPI1, I2C1 = 0x40013000, 0x40005400


class Micro(Chip):
    """The instrument around the processor. The circuit is as in sim_board.c."""
    IRQ = {"DMA": 11, "COVER": 23, "USART": 39, "TIM7": 55}
    RAM_SIZE = 128 * 1024
    BLOCK = 1024
    USART = USART3
    COVER_LINE = 9

    def __init__(self, flash=None, seed=1, reset=1 << 27, clock=None):
        self.loop = self.trap = self.front = self.rear = True
        self.load = "laser"
        self.stray_na, self.per_cm3 = 20.0, 1000.0
        self.c31 = self.ma = self.mw = self.speed = self.ms = 0.0
        self.sense_driven = 0
        self.bmp_answers = True
        self.bmp, self.register, self.sent, self.measured = {}, 0, 0, 0
        self.card, self.clock, self.spi_in, self.wire = Card(), clock or Clock(), 0xFF, bytearray()
        super().__init__(ELF, flash, seed)
        self.reg[RCC + 0x94] = reset                           # why the chip started

    def written(self, a, v):
        if self.clock.write(self, a, v):
            return
        if a in (GPIOA, GPIOB):
            self.sense_driven += self.mode(GPIOA, 9) == 1 or self.mode(GPIOB, 9) == 1 or self.mode(GPIOB, 6) == 1
        elif a == SPI1 + 0x0C:
            assert self.mode(GPIOB, 3) == self.mode(GPIOB, 4) == self.mode(GPIOB, 5) == 2, "card pins not set up"
            assert self.r(GPIOB + 0x20) >> 12 & 0xFFF == 0x555, "card pins on the wrong part of the chip"
            speed = 170 / (2 if self.r(RCC + 8) >> 13 & 1 else 1) / (2 << (self.r(SPI1) >> 3 & 7))
            if self.card.idle:
                self.card.fastest_start = max(self.card.fastest_start, speed)
            self.cycles += 8 * MHZ / speed
            self.spi_in = self.card.byte(v & 255, self.level(GPIOB, 12) is False)
        elif a == I2C1 + 4 and v & 1 << 13:                    # start of a talk with the pressure sensor
            address, n, read = v >> 1 & 127, v >> 16 & 255, v >> 10 & 1
            assert address == 0x46, "wrong address on the pressure sensor's wires"
            self.sent = 0
            self.cycles += (n + 1) * 90 * MHZ
            if read:
                ready = self.bmp.get(0x37) == 0x82 and self.bmp.get(0x36) == 0x61 and self.cycles - self.measured > 30000 * MHZ
                reading = (31 * 65536).to_bytes(3, "little") + (84530 * 64).to_bytes(3, "little")
                self.wire = bytearray({0x01: b"\x50", 0x27: bytes([ready and self.bmp.get(0x15) == 1]),
                                       0x1D: reading if ready else b"\x7f" * 6}[self.register])
        elif a == I2C1 + 0x28:                                 # a register's address, then what goes into it
            if self.sent:
                self.bmp[self.register] = v
                if self.register == 0x37:
                    self.measured = self.cycles
            else:
                self.register = v
            self.sent += 1

    def more_read(self, a):
        if a == SPI1 + 8:
            return 3                                           # sent and received
        if a == SPI1 + 0x0C:
            return self.spi_in
        if a == I2C1 + 0x18:
            if not self.bmp_answers:
                return 0x10                                    # nobody took the address
            return 0x6A | (4 if self.wire else 0)              # always ready, never an error
        if a == I2C1 + 0x24:
            return self.wire.pop(0) if self.wire else 0
        return self.clock.read(self, a)

    def pins(self, port):
        if port == GPIOA:
            return self.arm << 9
        line = bool(self.level(GPIOA, 8))
        return (line if self.loop and self.trap and self.front else not self.rear) << 9 | (line and self.loop) << 6

    def adc(self, base, channel):
        temp = 0.999 if self.load != "laser" else 0.5
        volts = {(ADC1, 3): 0.0, (ADC1, 4): self.mw * 0.033 + 0.004, (ADC2, 4): 2.51,
                 (ADC2, 3): 0.5 * 3.3, (ADC3, 12): self.ma * 0.086,
                 (ADC3, 1): temp * 3.3}[base, channel]
        return int(min(4095, max(0, volts / 3.3 * 4095 + self.rng.normal(0, 0.7))))

    def circuit(self, ms):
        self.ms += ms
        arm = bool(self.level(GPIOA, 8)) and self.loop and self.trap and self.front and self.rear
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
    for name in ("loop", "trap", "front", "rear"):
        setattr(n, name, False)
        n.run(100)
        check(n.level(GPIOA, 8) is True and n.ma < 0.1, name + (" open" if name == "loop" else " switch open") + ": it still drives, and no current flows")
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
    n.run(1000)
    n.say("time 1800000000")
    n.run(50)
    check(b"time set" in n.out, "sets the clock")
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
    check(b'"air_c":24.2,"board_c":31.0,"pressure_hpa":845.3' in n.out, "reads the thermistor and the pressure sensor")
    check(b'"utc":"2027-01-15T08:0' in n.out, "results carry the date and time")
    n.say("pulses raw")
    n.run(1000)
    n.loop = False
    n.run(3)
    check(n.level(GPIOA, 8) is not True and n.dac(1) is None, "the host's loop opened: both laser pins off within 3 ms")
    n.loop = True
    check(n.until("loop is open", 1500), "says that it was the loop")  # after the pulses that wait in the queue
    n.out.clear()
    n.say("start")
    check(n.until('"counting"', 30000), "starts again without the cover being opened")
    n.bmp_answers = False
    n.out.clear()
    n.run(3500)
    check(b'"air_c":null,"board_c":null,"pressure_hpa":null' in n.out and b"a sensor does not answer" in n.out and n.mw > 5,
          "the pressure sensor stops answering: says so, and measures on")
    n.rear = False
    n.run(3)
    check(n.level(GPIOA, 8) is not True and n.dac(1) is None, "cover switch opened meanwhile: both laser pins off within 3 ms")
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
    check(n.sense_driven == 0, "the three sense pins were never outputs")
    check(n.clock.charging == 0, "the chip never charges the clock's battery")

    # The power comes back, first as after a restart by the watchdog
    n.front = n.rear = False
    n.run(400)
    n.front = n.rear = True
    n.run(200)
    flash = bytearray(n.u.mem_read(FLASH, 128 * 1024))
    m = Micro(flash=bytearray(flash), seed=2, reset=1 << 29)
    m.run(9500)
    check(m.level(GPIOA, 10) is False and m.ma < 0.5, "after a restart by the watchdog it does not start by itself")
    n.clock.set_at -= n.ms + 86400e3                           # a day without power: only the battery
    m = Micro(flash=flash, seed=3, clock=n.clock)
    check(m.until("laser on", 20000), "after a power cut it does, with the stored light: %.2f mW" % m.mw)
    m.say("status")
    m.run(300)
    check(b'"utc":"2027-01-16T08:0' in m.out, "the clock went on for a day without power")
    return result()


if __name__ == "__main__":
    sys.exit(main())
