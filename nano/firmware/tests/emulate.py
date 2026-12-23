#!/usr/bin/env python3
"""Runs Nano's compiled program, byte for byte, on an emulated processor (firmware/tests/emulator.py) with stand-ins for
Nano's laser circuit, lid, fan and detector.

Needs unicorn and numpy.  Build for the board first, then run it from the folder above (about 5 minutes and 1 minute):
    python tests/emulate.py build/board/nano
    python tests/emulate.py build/board/interlock_test
"""
import pathlib
import sys

import numpy as np

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[3] / "firmware/tests"))
from emulator import ADC1, ADC2, EXTI, FLASH, GPIOA, GPIOB, MHZ, TIM3, Chip, check, result

ELF = sys.argv[1]


class Nano(Chip):
    """The module around the processor. The circuit is as in sim_board.c."""

    def __init__(self, flash=None, seed=1):
        self.sw1 = self.sw2 = self.loop = True
        self.load = "laser"
        self.stray_na, self.per_cm3 = 29.0, 300.0
        self.las_v = self.c37 = self.ma = self.mw = self.speed = 0.0
        self.sense_driven, self.floating = 0, False
        super().__init__(ELF, flash, seed)

    def written(self, a, v):
        if a == GPIOB + 0x0C and v >> 30:                      # the wire between open switches keeps its last level
            self.floating = v >> 30 & 3 == 1
        if a in (GPIOA, GPIOB):
            self.sense_driven += any(self.mode(*p) == 1 for p in ((GPIOA, 8), (GPIOB, 9), (GPIOB, 15)))

    def pins(self, port):
        if port == GPIOA:
            return 1 << 8 if self.arm else 0
        line = self.level(GPIOB, 13)
        mid = bool(line) if line is not None and self.loop else not (self.sw1 and self.sw2)
        if self.sw1:
            self.floating = mid
        elif self.sw2:
            self.floating = False
        return mid << 9 | self.floating << 15

    def adc(self, base, channel):
        table = {15: self.ma * 0.066, 4: self.mw * 0.32, 3: self.las_v / 2, 16: 1020 / 4095 * 3.0} if base == ADC1 else {4: 2.51}
        return int(min(4095, max(0, table[channel] / 3.3 * 4095 + self.rng.normal(0, 1))))

    def circuit(self, ms):
        arm = bool(self.level(GPIOB, 13)) and self.loop and self.sw1 and self.sw2
        if self.arm and not arm:
            self.edge(8, "COVER")
        self.arm = arm
        self.las_v += ((5.02 if arm else 0) - self.las_v) * (1 - np.exp(-ms))
        volts = self.dac(1)
        self.c37 = self.c37 + (max(0.2, volts or 0) / 3 * (volts is not None) - self.c37) * (1 - np.exp(-ms / 31)) if arm else 0
        self.ma = self.c37 / 1083 * 100 / 3.3 * 1000 if self.las_v > 3 else 0
        self.mw = max(0, self.ma - 18.5) if self.load == "laser" else 0
        fan = 4.468 - 0.789 * 3.3 * min(1, self.r(TIM3 + 0x34) / (self.r(TIM3 + 0x2C) + 1))
        on = self.r(GPIOB + 0x14) >> 1 & 1
        self.speed += (0.5 * (fan - 1) * on - self.speed) * ms / 300
        if int(self.next_ms) // (1000 * MHZ) % 4 == 0 and self.speed > 0.1:
            self.edge(13, "FAN")

    def samples(self):
        light, n = self.mw / 5, self.BLOCK
        na = self.stray_na * light + self.rng.normal(0, 0.05, n)
        t = np.arange(n)
        sd = np.sqrt((5.25 / max(self.speed, 0.05))**2 + 2.5)
        for _ in range(self.rng.poisson(self.per_cm3 * 0.283 * self.speed * n * 1e-6)):
            na += 5 * light * np.exp(-0.5 * ((t - self.rng.uniform(0, n)) / sd)**2)
        low = 1 + na * 0.00402
        return (low + 15 * (low - (self.dac(0) or 0))) / 3.3 * 4095, low / 3.3 * 4095


def bench():
    """The program that tries to defeat the lid switches"""
    n = Nano()
    n.load = "resistor"
    n.run(4500)
    check(n.ma < 0.1, "waits 5 s before it drives anything")
    n.run(1000)
    check(n.ma > 25 and n.sense_driven > 0, "drives all lines: %.0f mA with everything closed" % n.ma)
    n.sw2 = False
    n.run(100)
    check(n.level(GPIOB, 13) is True and n.ma < 0.1, "one switch open: it still drives, and no current flows")
    n.sw2, n.load = True, "laser"
    n.run(50)
    check(n.level(GPIOB, 13) is not True and n.ma < 0.1, "stops when it sees light from a laser")


def main():
    if "interlock" in ELF:
        bench()
        return result()
    n = Nano()
    n.run(300)
    n.say("status")
    n.run(100)
    check(b'"nano ' in n.out, "starts, and answers on the serial lines")
    n.sw1 = n.sw2 = False
    n.run(400)
    n.sw1 = n.sw2 = True
    n.run(300)
    n.say("set laser_ohm 1083")
    n.run(30)
    n.say("set interval 1")
    n.run(30)
    n.say("laser setup 23.5")
    check(n.until("laser on", 15000), "laser on in setup: %.1f mA, %.1f mW" % (n.ma, n.mw))
    n.run(6000)
    n.say("laser store")
    n.run(100)
    n.say("laser off")
    n.run(100)
    check(n.ma < 0.5, "laser off by command")
    n.say("save")
    n.run(300)
    n.say("start")
    check(n.until('"counting"', 30000), "air and laser start")
    n.out.clear()
    n.run(3500)
    print("      ", bytes(n.out).decode(errors="replace").strip().splitlines()[-1][:300])
    check(b'"result"' in n.out, "gives results, laser at %.2f mW" % n.mw)
    n.say("pulses raw")
    n.run(1500)
    n.sw1 = False
    n.run(3)
    check(n.level(GPIOB, 13) is not True and n.dac(1) is None, "lid switch opened: both laser pins off within 3 ms")
    n.sw1 = True
    n.run(1000)
    check(n.ma < 0.5, "stays off when the switch closes again")
    left, size = n.stack_left()
    check(left > 1000, "stack: %d of %d bytes never used" % (left, size))
    n.print_times()
    check(n.longest_feed < 125000 * MHZ, "longest time between watchdog signals %.0f ms of 250" % (n.longest_feed / MHZ / 1000))
    check(n.flash_errors == 0, "flash written only where it was erased")
    check(n.sense_driven == 0, "the three sense pins were never outputs")

    # power off and on: the settings must be there
    m = Nano(flash=bytearray(n.u.mem_read(FLASH, 128 * 1024)), seed=2)
    m.run(300)
    m.say("get laser_ohm")
    m.run(100)
    check(b"1083" in m.out, "settings are still there after a power cut")
    return result()


if __name__ == "__main__":
    sys.exit(main())
