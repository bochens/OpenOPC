#!/usr/bin/env python3
"""Runs the compiled program of Trio's control processor, byte for byte, on an emulated processor
(firmware/tests/emulator.py) with stand-ins for the three laser circuits, cover switches, pump, nozzle, fan, button, charger,
sensors, supplies, clock and the counter at the other end of the serial link.

Needs unicorn and numpy.  Build for the board first, then run it from the folder above:
    python tests/emulate.py build/board/control
    python tests/emulate.py build/board/interlock_test
"""
import pathlib
import struct
import sys

import numpy as np

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[4] / "firmware/tests"))
from emulator import ADC1, ADC2, ADC3, DAC, FLASH, GPIOA, GPIOB, MHZ, RCC, TIM3, Chip, Clock, OutsideSensor, check, crc, result  # noqa: E402

ELF = sys.argv[1]
GPIOC, GPIOD, DAC2 = 0x48000800, 0x48000C00, 0x50000C00
TIM4, GPIOF = 0x40000800, 0x48001400
LPUART, I2C1, DMA1 = 0x40008000, 0x40005400, 0x40020000
RX, TX = DMA1 + 0x30, DMA1 + 0x44                              # DMA channels 3 and 4: control, count, from, to
AIR = "<IIII15fI5f"                                           # link_air_t
YELLOW = (GPIOC, 10)
LASERS = ("green", "red", "violet")
MA_PER_V = (1e5 / 3 / 825, 1e5 / 3 / 732, 1e5 / 3 / 383)
SHINE, SUPPLY = (30, 65, 50), (9.13, 6.17, 9.13)
VMON, TRAP = (133 / 33, 147 / 47, 133 / 33), (0.0040, 0.0055, 0.0025)


class Charger:
    """The charger of the battery, bit by bit on two wires: PA11 data, PA12 clock"""
    ADDRESS, DATA, CLOCK = 0x6B, 1 << 11, 1 << 12

    def __init__(self):
        self.reg = bytearray(256)
        self.reg[0x0F] = 0xA2
        self.volts, self.amps, self.external, self.reads = 15.6, 1.0, True, 0
        self.lines, self.low, self.bits, self.state, self.at = self.DATA | self.CLOCK, False, [], "", 0
        self.last_edge, self.shortest = 0, 1e9

    def level(self, chip):
        out = 0
        for pin in (11, 12):
            driven = chip.mode(GPIOA, pin) == 1
            assert not driven or chip.r(GPIOA + 4) >> pin & 1, "a wire of the charger is driven high"
            out |= (not driven or chip.r(GPIOA + 0x14) >> pin & 1) << pin
        return out & ~(self.DATA if self.low else 0)

    def measure(self):
        self.reg[0x1B], self.reg[0x1C] = (0x0B, 3 << 5) if self.external else (0, 0)
        if self.reg[0x2E] & 0x80:
            self.reg[0x3B:0x3D] = struct.pack(">h", round(self.volts * 1000))
            self.reg[0x33:0x35] = struct.pack(">h", round(self.amps * 1000) if self.external or self.reg[0x14] & 0x20 else 0)

    def step(self, chip):
        old, new = self.lines, self.level(chip)
        self.lines = new
        if (old ^ new) & self.CLOCK:
            self.shortest = min(self.shortest, (chip.cycles - self.last_edge) / MHZ)
            self.last_edge = chip.cycles
            if new & self.CLOCK:
                if self.state:
                    self.bits.append(bool(new & self.DATA))
            else:
                self.fall()
        elif new & self.CLOCK and old != new:                  # start or stop
            self.state, self.bits, self.low = "" if new & self.DATA else "address", [], False
        self.lines = self.level(chip)

    def fall(self):
        n = len(self.bits)
        if n == 9:
            byte, refused, self.bits, n = sum(b << 7 - i for i, b in enumerate(self.bits[:8])), self.bits[8], [], 0
            if refused:
                self.state = ""
            elif self.state == "address":
                self.state = "send" if byte & 1 else "pointer"
                self.measure()
            elif self.state == "pointer":
                self.at, self.state = byte, "write"
            elif self.state == "write":
                assert self.at in (0x10, 0x14, 0x2E), "changes register 0x%02x of the charger" % self.at
                self.reg[self.at] = byte
                self.at += 1
            else:
                self.at, self.reads = self.at + 1, self.reads + 1
        byte = sum(b << 7 - i for i, b in enumerate(self.bits[:8]))
        if self.state == "send":
            self.low = n < 8 and not self.reg[self.at] >> 7 - n & 1
        else:
            self.low = n == 8 and (self.state in ("pointer", "write") or self.state == "address" and byte >> 1 == self.ADDRESS)


class Trio(Chip):
    IRQ = {"COVER": 23, "FAN": 40, "TIM7": 55}
    RAM_SIZE = 128 * 1024
    USART = 0x4000F000                                         # not used: the link goes by DMA, below
    COVER_LINE = 9

    def __init__(self, flash=None, seed=1, reset=1 << 27, clock=None):
        self.closed = [True, True]                             # the two cover switches
        self.load, self.input = "laser", 14.4
        self.clamp, self.set, self.supply, self.ma = True, [0.0] * 3, [0.0] * 3, [0.0] * 3
        self.pump, self.bias, self.air, self.ms = 0.0, 0.0, 0.0, 0.0
        self.pump_set = self.bias_set = 3.3
        self.sense_driven = self.resets = 0
        self.outside, self.charger = OutsideSensor(), Charger()
        self.button, self.fan_free, self.fan, self.turned = False, True, 0.0, 0.0
        self.clock, self.wire, self.register, self.address = clock or Clock(), bytearray(), 0, 0
        self.rx_at, self.tx_end, self.stream, self.lines, self.packets = 0, 0.0, bytearray(), bytearray(), []
        self.waiting, self.taken, self.counted, self.alive = bytearray(), 0, 0, True
        super().__init__(ELF, flash, seed)
        self.reg[RCC + 0x94] = reset

    # ---- registers of the parts that only Trio uses ----
    def written(self, a, v):
        if self.clock.write(self, a, v):
            return
        self.outside.write(self, a, v)
        if a in (GPIOC + 0x18, GPIOD + 0x18):
            self.reg[a - 4] = (self.r(a - 4) | v & 0xFFFF) & ~(v >> 16)
            if a == GPIOC + 0x18 and v >> 28 & 1:
                self.resets += 1
        elif a in (GPIOA, GPIOB):
            self.sense_driven += self.mode(GPIOA, 9) == 1 or self.mode(GPIOB, 9) == 1
        elif a == GPIOA + 0x18:                                # after the pins have changed
            self.charger.step(self)
        elif a == TX and v & 1:
            assert self.r(LPUART) & 0xD == 0xD and self.mode(GPIOB, 11) == 2, "serial link not set up"
            assert self.r(LPUART + 0x0C) == 43520, "wrong speed"
            assert self.reg[0x40020808 + 4] == 35 and self.r(TX + 8) == LPUART + 0x28, "wrong DMA request"
            n = self.r(TX + 4)
            self.stream += self.u.mem_read(self.r(TX + 12), n)
            self.tx_end = self.cycles + n * 10 * MHZ           # 1 Mbit/s
            self.unpack()
        elif a == I2C1 + 0x28:
            self.register = v if self.address == 0x76 else self.register
        elif a == I2C1 + 4 and v & 1 << 13:
            self.address, n = v >> 1 & 127, v >> 16 & 255
            if v >> 10 & 1:
                self.wire = bytearray(self.sensor(self.address, n))
            self.cycles += (n + 1) * 90 * MHZ

    def more_read(self, a):
        if a == RX + 4:
            return self.r(RX + 4) - self.rx_at
        if a == TX + 4:
            return 0 if self.cycles >= self.tx_end else 1
        if a == GPIOC + 0x10:
            return self.clamp << 4 | 7 << 7 | (not self.button) << 13
        if a == GPIOF + 0x10:
            return self.outside.level(self)
        if a == I2C1 + 0x18:
            return 0x6A | (4 if self.wire else 0)              # always ready, never an error
        if a == I2C1 + 0x24:
            return self.wire.pop(0) if self.wire else 0
        return self.clock.read(self, a)

    def sensor(self, address, n):
        if address == 0x28:
            pa = 0.5 * 1.12 * self.air**2 + self.rng.normal(0, 3)
            p, t = int((pa + 10000) * 13107.2 / 20000 + 1638.4), int(82 * 2047 / 200)
            return struct.pack(">HH", p, t << 5)
        if address == 0x25:
            words = [struct.pack(">h", x) for x in (int(27 * self.air / 80 * 240), 32 * 200, 240)]
            return b"".join(w + bytes([crc(w, 8, 0x31, 255)]) for w in words)
        assert address == 0x76, "no sensor at this address"
        if self.register == 0xD0:
            return b"\x60"
        if self.register == 0x88:                              # the example in the sensor's data sheet
            return struct.pack("<HhhHhhhhhhhh", 27504, 26435, -1000, 36477, -10685, 3024, 2855, 140, -7, 15500, -14600, 6000) + b"\0\x4b"
        if self.register == 0xE1:
            return bytes((0x72, 0x01, 0, 0x13, 0x29, 0x03, 0x1E))
        p, t = 415148, int(519888 + (32 - 25.08) * 3130)
        return bytes((p >> 12, p >> 4 & 255, p << 4 & 255, t >> 12, t >> 4 & 255, t << 4 & 255, 0x6E, 0))[:n]

    # ---- the other processor ----
    def packet(self, kind, data):
        head = kind + struct.pack("<H", len(data)) + data
        self.waiting += b"\xa5" + head + struct.pack("<H", crc(head, 16, 0x1021, 0xFFFF))

    def say(self, text):
        self.packet(b"C", text.encode())

    def unpack(self):
        while len(self.stream) >= 6:
            assert self.stream[0] == 0xA5, "the link lost its place"
            n = 6 + struct.unpack_from("<H", self.stream, 2)[0]
            if len(self.stream) < n:
                return
            p, self.stream = bytes(self.stream[:n]), self.stream[n:]
            assert crc(p[1:-2], 16, 0x1021, 0xFFFF) == struct.unpack("<H", p[-2:])[0], "damaged packet"
            if p[1:2] == b"L":
                self.out += p[4:-2]
            else:
                self.packets.append((self.ms, p[1:2], p[4:-2]))

    def receive(self, ms):
        """What the counter sends in this ms, into the program's ring by DMA"""
        self.counted += 3000
        if self.alive and int(self.ms) % 10 == 0:
            light = 0.01 + 0.0003 * sum(max(0, m - s) for m, s in zip(self.ma, SHINE)) * (self.load == "laser")
            self.packet(b"S", struct.pack("<IIff", 3, self.counted & 0xFFFFFFFF, light, 0.6 * light))
        if not self.r(RX) & 1:
            self.waiting.clear()
            return
        assert self.reg[0x40020808] == 34 and self.r(RX + 8) == LPUART + 0x24 and self.r(RX) & 0x20, "receiver not set up"
        size, to = self.r(RX + 4), self.r(RX + 12)
        for _ in range(min(100, len(self.waiting))):
            self.u.mem_write(to + self.rx_at, bytes([self.waiting.pop(0)]))
            self.rx_at = (self.rx_at + 1) % size

    # ---- the instrument, as in sim_lasers.c and test_control.c ----
    def pins(self, port):
        if port == GPIOA:
            return self.arm << 9 | self.charger.level(self)
        en = bool(self.level(GPIOA, 8))
        return (en if self.closed[0] else not self.closed[1]) << 9

    def adc(self, base, channel):
        temp = 3.2996 if self.load != "laser" else 0.44 * 3.3
        trap = sum(max(0, m - s) * k for m, s, k in zip(self.ma, SHINE, TRAP)) if self.load == "laser" else 0
        trap += 0.004
        volts = {(ADC1, 1): self.ma[0] * 0.0094, (ADC1, 2): self.ma[1] * 0.0094, (ADC1, 3): self.ma[2] * 0.0094,
                 (ADC1, 4): 0.0488 + trap, (ADC2, 4): 0.0488 + 14.3 * trap, (ADC1, 5): self.supply[1] / VMON[1],
                 (ADC3, 5): self.supply[0] / VMON[0], (ADC2, 15): self.supply[2] / VMON[2],
                 (ADC3, 12): temp, (ADC3, 1): temp, (ADC2, 12): temp, (ADC1, 9): self.input / 6, (ADC1, 7): 9.13 * 33 / 133,
                 (ADC1, 6): 6.17 * 47 / 147, (ADC1, 8): self.pump * 33 / 133, (ADC1, 11): self.bias / 76.11,
                 (ADC2, 11): 0.44 * 3.3}[base, channel]
        return int(min(4095, max(0, volts / 3.3 * 4095 + self.rng.normal(0, 0.7))))

    def pulse_volts(self, channel, pin):
        """Mean of the pulses on PB4 or PB5. Before they start the pin floats, and the filter keeps what it has."""
        if self.mode(GPIOB, pin) != 2 or not self.r(TIM3) & 1:
            return None
        assert self.r(GPIOB + 0x20) >> 4 * pin & 15 == 2 and self.r(TIM3 + 0x20) >> 4 * channel & 1, "pulses not set up"
        return 3.3 * min(1, self.r(TIM3 + 0x34 + 4 * channel) / (self.r(TIM3 + 0x2C) + 1))

    def setting(self, k):
        """Volts of a converter, or None while its output is off"""
        base, second = ((DAC, 0), (DAC, 1), (DAC2, 0))[k]
        on = self.r(base) >> 16 * second & 1
        return max(0.05, self.r(base + (0x14 if second else 0x08)) / 4095 * 3.3) if on else None

    def circuit(self, ms):
        self.ms += ms
        en = bool(self.level(GPIOA, 8))
        arm = en and all(self.closed)
        if self.arm and not arm:
            self.edge(9, "COVER")
        self.arm = arm
        self.clamp = not arm
        for k in range(3):
            self.supply[k] += ((SUPPLY[k] if arm else 0) - self.supply[k]) / (3 if arm else 40)
            aim = 0 if self.clamp else (self.setting(k) or 0) * MA_PER_V[k]
            self.set[k] += (aim - self.set[k]) / (1 if self.clamp else 33.8)
            self.ma[k] = self.set[k] if self.supply[k] > 4 else 0
        for name, channel, pin in (("pump_set", 0, 4), ("bias_set", 1, 5)):
            v = self.pulse_volts(channel, pin)
            if v is not None:
                setattr(self, name, getattr(self, name) + (v - getattr(self, name)) / 10)
        pump = 10.99 - 2.404 * self.pump_set if self.level(GPIOA, 10) else 0
        self.pump += (pump - self.pump) / 20
        bias = 184.2 - 25.79 * self.bias_set if self.level(GPIOC, 6) else 0
        self.bias += (bias - self.bias) / (80 if bias > self.bias else 600)
        speed = 16 * (self.pump - 1) if self.pump > (2.0 if self.air > 5 else 3.6) else 0
        self.air += (speed - self.air) / 300
        slow = self.r(TIM4 + 0x34) / (self.r(TIM4 + 0x2C) + 1) if self.mode(GPIOB, 6) == 2 and self.r(TIM4) & 1 else 0
        self.fan += ((9000 * (1 - slow) if self.fan_free else 0) - self.fan) / 300
        self.turned += self.fan / 60 * 2 * ms / 1000
        if self.turned >= 1:                                   # two pulses for each turn
            self.turned -= 1
            self.edge(11, "FAN")
        self.receive(ms)

    def press(self):
        self.button = True
        self.run(100)
        self.button = False
        self.run(200)

    def samples(self):
        return ()

    def dark(self):
        return self.level(GPIOA, 8) is not True and all(self.setting(k) is None for k in range(3))

    def cover(self, closed, ms):
        self.closed = [closed, closed]
        self.run(ms)


def bench():
    """The program that tries to defeat the switches"""
    n = Trio()
    n.load = "resistor"
    n.run(4500)
    check(max(n.ma) < 0.1, "waits 5 s before it drives anything")
    n.run(1200)
    check(min(n.ma) > 120 and n.sense_driven > 0, "drives all lines: %.0f, %.0f and %.0f mA with everything closed" % tuple(n.ma))
    check(n.level(*YELLOW) is True, "yellow light steady: COVER_OK reads high")
    for k in range(2):
        n.closed[k] = False
        n.run(200)
        lit = set()
        for _ in range(10):
            n.run(20)
            lit.add(n.level(*YELLOW))
        check(n.level(GPIOA, 8) is True and max(n.ma) < 0.1 and lit == {True, False},
              "switch %d open: it still drives, no current flows, and the yellow light blinks" % (k + 1))
        n.closed[k] = True
    n.load = "laser"
    n.run(50)
    check(n.dark() and max(n.ma) < 0.1, "stops when it sees a laser's temperature sensor")


def main():
    if "interlock" in ELF:
        bench()
        return result()
    n = Trio()
    n.run(300)
    n.say("status")
    n.run(200)
    check(b'"control_version"' in n.out, "starts, and answers over the link")
    n.run(1200)
    n.say("time 1800000000")
    check(n.until("time set", 200), "sets the clock")
    n.cover(False, 3000)
    n.cover(True, 700)
    n.say("laser on 66 80 90")
    check(n.until("press button 1", 200) and n.dark(), "no lasers by command before button 1 was pressed")
    n.press()
    n.say("laser on 66 80 90")
    check(n.until("lasers on", 20000), "lasers on: %.0f, %.0f and %.0f mA" % tuple(n.ma))
    n.run(6000)
    n.out.clear()
    n.say("laser store")
    check(n.until('"ok"', 5000), "stores the trap signal of each laser")
    n.say("laser off")
    n.run(100)
    check(n.dark() and max(n.ma) < 0.5, "lasers off by command, all three settings switched off")
    for text in ("set green_ma 66", "set red_ma 80", "set violet_ma 90", "set violet_v 160"):
        n.say(text)
        n.run(20)
    n.run(500)
    n.out.clear()
    n.say("save")
    n.run(200)
    check(b'"ok"' in n.out, "saves its settings")
    n.say("forbid")
    n.run(300)
    n.press()
    n.out.clear()
    n.say("aim red blank")
    check(n.until('"type":"aim"', 9000) and b'"passed":true' in n.out, "one reading for aiming")
    n.run(300)
    check(n.dark() and max(n.ma) < 0.5, "and the laser is off again")
    n.press()
    n.out.clear()
    n.say("start")
    check(n.until('"counting"', 60000), "counts: %.1f m/s, pump %.2f V, violet sensor %.1f V" % (n.air, n.pump, n.bias))
    n.run(1000)
    check(n.level(GPIOD, 2) is True and n.level(*YELLOW) is True, "TRIG high, yellow light on")
    n.packets.clear()
    n.out.clear()
    n.say("status")
    n.run(1000)
    print("      ", bytes(n.out).decode(errors="replace").strip().splitlines()[-1][:1200])
    air = [struct.unpack(AIR, p) for _, kind, p in n.packets if kind == b"A"]
    check(9 <= len(air) <= 11, "%d air packets in a second" % len(air))
    a = air[-1]
    check(a[1] >= 1800000000 and a[3] == 1 and abs(a[4] - 1) < 0.03 and abs(a[6] - 12) < 0.1, "time, air speed and outside temperature are right")
    check(n.outside.readings and n.charger.reads and min(n.outside.shortest, n.charger.shortest) >= 9.9 and a[22] > 2000 and a[23] > 40,
          "outside sensor, fan (%.0f turns a minute) and charger (%.0f%%) answer" % (a[22], a[23]))
    check(abs(a[15] - n.bias) < 1 and all(abs(x - m) < 3 for x, m in zip(a[9:12], n.ma)), "currents and the violet sensor's supply are right")
    check(a[2] & ~256 == 0, "no warning except that it isn't calibrated (flags %d)" % a[2])

    n.closed[1] = False
    n.run(3)
    check(n.dark() and n.level(GPIOD, 2) is False, "a switch opened: lasers and TRIG off within 3 ms")
    n.closed[1] = True
    n.run(8000)
    n.press()
    check(n.dark() and max(n.ma) < 0.5 and n.level(GPIOA, 10) is False, "stays off when it closes again, and the pump stops")
    n.say("start")
    check(n.until("must be seen open first", 30000), "refuses to start until both switches were seen open")
    n.cover(False, 3000)
    n.cover(True, 700)
    n.out.clear()
    n.press()
    n.say("start")
    again = n.until('"counting"', 60000)
    check(again, "counts again after the cover was open")
    if not again:
        print("      ", bytes(n.out).decode(errors="replace").strip()[-1200:])
    n.run(500)
    n.packets.clear()
    n.input = 10.2
    n.run(1500)
    closes = [t for t, kind, _ in n.packets if kind == b"X"]
    check(n.dark() and n.level(GPIOA, 10) is False and len(closes) == 1, "supply at 10.2 V: lasers and pump off, then the card's file is closed")
    n.input = 14.4
    n.run(3000)
    check(n.dark(), "nothing starts by itself when the supply comes back")
    n.alive = False
    n.run(8000)
    check(n.resets >= 1, "resets the counter when that is silent")
    left, size = n.stack_left()
    check(left > 1000, "stack: %d of %d bytes never used" % (left, size))
    n.print_times()
    check(n.longest_feed < 125000 * MHZ, "longest time between watchdog signals %.0f ms of 250" % (n.longest_feed / MHZ / 1000))
    check(n.flash_errors == 0, "flash written only where it was erased")
    check(n.sense_driven == 0, "the two cover pins were never outputs")
    check(n.clock.charging == 0, "the chip never charges the clock's battery")

    flash = bytearray(n.u.mem_read(FLASH, 128 * 1024))
    gone = 86400 + (n.ms - n.clock.set_at) / 1000 + 6          # when it will be asked, in s after the clock was set
    n.clock.set_at -= n.ms + 86400e3                           # a day without power: only the battery
    m = Trio(flash=flash, seed=3, clock=n.clock)
    m.run(6000)
    check(m.dark() and m.level(GPIOA, 10) is False, "after a power cut it waits for a command")
    m.say("get")
    m.run(200)
    check(b'"green_ma":66.0' in m.out and b'"green_trap_ma":[66' in m.out, "settings and stored light survived")
    a = [struct.unpack(AIR, p) for _, kind, p in m.packets if kind == b"A"][-1]
    check(abs(a[1] - 1800000000 - gone) < 5, "the clock went on for a day without power")
    return result()


if __name__ == "__main__":
    sys.exit(main())
