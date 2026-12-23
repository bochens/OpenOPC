#!/usr/bin/env python3
"""Runs the compiled program for the board, byte for byte, on an emulated Cortex-M4 processor.

The other tests compile the firmware for a computer and leave out board/. This one runs build/board/nano.bin, with small
stand-ins for the parts of the chip around the processor and for Nano's laser circuit, lid, fan and detector. It finds
crashes, endless loops, forgotten pin settings and too little memory. It can't show that the stand-ins behave as the real
chip does, and it leaves out USB. Interrupts come at random moments, also inside each other, as on the chip.

Needs unicorn and numpy.  Build for the board first, then run it from the folder above (about 5 minutes and 1 minute):
    python tests/emulate.py build/board/nano
    python tests/emulate.py build/board/interlock_test
"""
import struct
import subprocess
import sys

import numpy as np
from unicorn import Uc, UcError, UC_ARCH_ARM, UC_HOOK_MEM_INVALID, UC_HOOK_MEM_WRITE, UC_MODE_MCLASS, UC_MODE_THUMB
from unicorn import arm_const as A

ELF = sys.argv[1]
MHZ, CYCLES = 170, 1.4            # clock, and assumed clock cycles per instruction
FLASH, RAM, PAD = 0x08000000, 0x20000000, 0x10000000
RAM_SIZE = 32 * 1024
GPIOA, GPIOB = 0x48000000, 0x48000400
ADC1, ADC2, ADC12 = 0x50000000, 0x50000100, 0x50000300
DAC, TIM3, TIM6, TIM7, USART = 0x50000800, 0x40000400, 0x40001000, 0x40001400, 0x40013800
RCC, FLASH_REG, EXTI, DMA = 0x40021000, 0x40022000, 0x40010400, 0x40020000
IRQ = {"DMA": 11, "COVER": 23, "USART": 37, "FAN": 40, "TIM7": 55}
FREE = 0xA5A5A5A5


def symbols():
    out = subprocess.run(["arm-none-eabi-nm", ELF], capture_output=True, text=True, check=True).stdout
    return {f[2]: int(f[0], 16) for f in map(str.split, out.splitlines()) if len(f) == 3}


class Reset(Exception):
    pass


class Nano:
    """The module around the processor. The circuit is as in sim_board.c."""

    def __init__(self, flash=None, seed=1):
        self.rng = np.random.default_rng(seed)
        self.sym = symbols()
        self.sw1 = self.sw2 = self.loop = True
        self.load = "laser"
        self.stray_na, self.per_cm3 = 29.0, 300.0
        self.las_v = self.c37 = self.ma = self.mw = self.speed = 0.0
        self.arm = False
        self.reg, self.cycles, self.pending, self.active = {}, 0.0, set(), []
        self.out, self.inbox, self.fifo = bytearray(), bytearray(), 0.0
        self.next_ms, self.next_dma, self.half = 0.0, 1e18, 0
        self.fed, self.longest_feed, self.busy = 0.0, 0.0, {}
        self.flash_errors = self.sense_driven = 0
        self.deepest = {}

        u = self.u = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
        u.ctl_set_cpu_model(A.UC_CPU_ARM_CORTEX_M4)
        u.mem_map(FLASH, 128 * 1024)
        u.mem_map(RAM, RAM_SIZE)
        u.mem_map(PAD, 4096)
        u.mem_map(0x1FFF7000, 4096)
        u.mem_write(0x1FFF75A8, struct.pack("<H", 1037))       # a chip's own readings at 30 and 130 C, here 25 C
        u.mem_write(0x1FFF75CA, struct.pack("<H", 1378))
        image = open(ELF + ".bin", "rb").read()
        self.image = flash or bytearray(image + b"\xff" * (128 * 1024 - len(image)))
        u.mem_write(FLASH, bytes(self.image))
        u.mem_write(RAM, struct.pack("<I", FREE) * (RAM_SIZE // 4))
        for base, size in ((0x40000000, 0x30000), (0x48000000, 0x2000), (0x50000000, 0x1000), (0xE0000000, 0x100000)):
            u.mmio_map(base, size, self.read, base, self.write, base)
        u.hook_add(UC_HOOK_MEM_INVALID, self.invalid)
        u.hook_add(UC_HOOK_MEM_WRITE, self.flash_write, begin=FLASH, end=FLASH + 128 * 1024 - 1)
        self.sp0, self.start = struct.unpack("<II", self.image[:8])
        u.reg_write(A.UC_ARM_REG_SP, self.sp0)
        self.pc = self.start

    # ---- registers ----
    def r(self, a):
        return self.reg.get(a, 0)

    def read(self, uc, off, size, base):
        a = base + off
        v = self.r(a)
        if a == 0xE0001004:                                    # the cycle counter; waiting loops go faster
            self.cycles += 40
            return int(self.cycles) & 0xFFFFFFFF
        if a == TIM6 + 0x24:
            self.cycles += 3
            return int(self.cycles) % MHZ
        if a in (GPIOA + 0x10, GPIOB + 0x10):
            return self.pins(a - 0x10)
        if a in (ADC1, ADC2):
            return 0x7FF
        if a == RCC:
            return v | (v & 1 << 24) << 1
        if a == RCC + 8:
            return v & ~12 | (v & 3) << 2
        if a == RCC + 0x98:
            return v | (v & 1) << 1
        if a == FLASH_REG + 0x10 or a == 0x4000300C:           # flash and watchdog: ready
            return 0
        if a == USART + 0x1C:
            return (0x80 if self.fifo < 8 else 0) | (0x20 if self.inbox else 0) | 0x600000
        if a == USART + 0x24:
            return self.inbox.pop(0) if self.inbox else 0
        return v

    def write(self, uc, off, size, v, base):
        a = base + off
        if a in (GPIOA + 0x18, GPIOB + 0x18):
            o = a - 4
            self.reg[o] = (self.r(o) | v & 0xFFFF) & ~(v >> 16)
        elif a in (ADC1 + 8, ADC2 + 8):
            self.reg[a] = v & ~0x80000000
            if v & 8:                                          # start of an extra reading
                self.cycles += 60
                self.reg[a - 8 + 0x80] = self.adc(a - 8, self.r(a - 8 + 0x4C) >> 9 & 31)
        elif 0xE000E100 <= a < 0xE000E120:                     # interrupts are switched on bit by bit
            self.reg[a] = self.r(a) | v
        elif a in (EXTI + 0x14, DMA + 4):
            t = a if a != DMA + 4 else DMA
            self.reg[t] = self.r(t) & ~(v if t != DMA or not v & 1 else 15)
        elif a == 0x40003000 and v == 0xAAAA:
            self.longest_feed = max(self.longest_feed, self.cycles - self.fed)
            self.fed = self.cycles
        elif a == USART + 0x28:
            self.out.append(v & 255)
            self.fifo += 1
        elif a == FLASH_REG + 0x14 and v & 1 << 16:
            page = v >> 3 & 127
            uc.mem_write(FLASH + page * 2048, b"\xff" * 2048)
            self.cycles += 22000 * MHZ
        elif a == 0xE000ED0C and v == 0x05FA0004:
            raise Reset
        else:
            self.reg[a] = v
        if a == TIM7 and v & 1:
            self.next_ms = self.cycles + 1000 * MHZ
        if a == TIM6 and v & 1 and self.next_dma > 1e17:
            self.next_dma = self.cycles + 512 * MHZ
        if a == GPIOB + 0x0C and v >> 30:                      # the wire between open switches keeps its last level
            self.floating = v >> 30 & 3 == 1
        if a in (GPIOA, GPIOB):
            sense = [v >> 16 & 3] if a == GPIOA else [v >> 18 & 3, v >> 30 & 3]
            self.sense_driven += any(m == 1 for m in sense)

    def flash_write(self, uc, access, a, size, v, _):
        now = uc.mem_read(a, size)
        self.flash_errors += any(b != 255 for b in now) or not self.r(FLASH_REG + 0x14) & 1 or a < FLASH + 124 * 1024

    def invalid(self, uc, access, a, size, v, _):
        self.bad = "bad address 0x%08x at pc 0x%08x" % (a, uc.reg_read(A.UC_ARM_REG_PC))
        return False

    # ---- the circuit ----
    def line(self):
        mode = self.r(GPIOB) >> 26 & 3
        return None if mode != 1 else bool(self.r(GPIOB + 0x14) >> 13 & 1)

    def dac(self, channel):
        on = self.r(DAC) >> (16 * channel) & 1
        return self.r(DAC + (0x14 if channel else 0x08)) / 4095 * 3.3 if on else None

    def pins(self, port):
        if port == GPIOA:
            return 1 << 8 if self.arm else 0
        line = self.line()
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
        arm = bool(self.line()) and self.loop and self.sw1 and self.sw2
        if self.arm and not arm and self.r(EXTI) >> 8 & 1:
            self.reg[EXTI + 0x14] = self.r(EXTI + 0x14) | 1 << 8
            self.pending.add("COVER")
        self.arm = arm
        self.las_v += ((5.02 if arm else 0) - self.las_v) * (1 - np.exp(-ms))
        volts = self.dac(1)
        self.c37 = self.c37 + (max(0.2, volts or 0) / 3 * (volts is not None) - self.c37) * (1 - np.exp(-ms / 31)) if arm else 0
        self.ma = self.c37 / 1083 * 100 / 3.3 * 1000 if self.las_v > 3 else 0
        self.mw = max(0, self.ma - 18.5) if self.load == "laser" else 0
        fan = 4.468 - 0.789 * 3.3 * min(1, self.r(TIM3 + 0x34) / (self.r(TIM3 + 0x2C) + 1))
        on = self.r(GPIOB + 0x14) >> 1 & 1
        self.speed += (0.5 * (fan - 1) * on - self.speed) * ms / 300

    def samples(self):
        light, n = self.mw / 5, 512
        na = self.stray_na * light + self.rng.normal(0, 0.05, n)
        t = np.arange(n)
        sd = np.sqrt((5.25 / max(self.speed, 0.05))**2 + 2.5)
        for _ in range(self.rng.poisson(self.per_cm3 * 0.283e-2 * self.speed * 100 * 512e-6)):
            na += 5 * light * np.exp(-0.5 * ((t - self.rng.uniform(0, n)) / sd)**2)
        code = lambda v: np.clip(v / 3.3 * 4095, 0, 4095).astype("<u2").tobytes()
        low = 1 + na * 0.00402
        at = self.half * 1024
        self.u.mem_write(self.r(DMA + 0x14) + at, code(low + 15 * (low - (self.dac(0) or 0))))
        self.u.mem_write(self.r(DMA + 0x28) + at, code(low))
        self.reg[DMA] = self.r(DMA) | (4, 2)[self.half]
        self.half ^= 1
        self.pending.add("DMA")

    # ---- time and interrupts ----
    def happen(self):
        if self.cycles >= self.next_ms:
            self.next_ms += 1000 * MHZ
            self.circuit(1.0)
            self.fifo = max(0, self.fifo - 11.5)
            if self.r(TIM7) & 1:
                self.reg[TIM7 + 0x10] = 1
                self.pending.add("TIM7")
            if int(self.next_ms) // 170000 % 4 == 0 and self.speed > 0.1:
                self.reg[EXTI + 0x14] = self.r(EXTI + 0x14) | 1 << 13
                self.pending.add("FAN")
        if self.cycles >= self.next_dma:
            self.next_dma += 512 * MHZ
            self.samples()
        if self.r(USART) & 0x20 and self.inbox or self.r(USART) & 0x80 and self.fifo < 8:
            self.pending.add("USART")

    def level(self, name):
        return self.r(0xE000E400 + IRQ[name]) >> 4 & 15

    def interrupt(self):
        """Runs the most urgent waiting interrupt that may break in now."""
        u = self.u
        for name in sorted(self.pending, key=self.level):
            n = IRQ[name]
            if not self.r(0xE000E100 + 4 * (n // 32)) >> n % 32 & 1:
                continue
            if self.active and self.level(name) >= self.level(self.active[-1]) or u.reg_read(A.UC_ARM_REG_PRIMASK) & 1:
                return False
            self.pending.discard(name)
            saved, sp = u.context_save(), u.reg_read(A.UC_ARM_REG_SP)
            u.reg_write(A.UC_ARM_REG_SP, (sp - 104) & ~7)      # what the processor saves, with the number registers
            u.reg_write(A.UC_ARM_REG_LR, PAD | 1)
            self.active.append(name)
            t = self.cycles
            handler = struct.unpack("<I", u.mem_read(FLASH + 4 * (16 + n), 4))[0]
            self.go(handler, PAD)
            self.active.pop()
            self.busy.setdefault(name, []).append(self.cycles - t)
            u.context_restore(saved)
            return True
        return False

    def go(self, pc, until, cycles=1e18):
        u, end = self.u, self.cycles + cycles
        while pc & ~1 != until and self.cycles < end:
            n = int(self.rng.integers(50, 600))
            self.bad = None
            try:
                u.emu_start(pc | 1, until, count=n)
            except UcError as e:
                raise RuntimeError(self.bad or "%s at 0x%08x" % (e, u.reg_read(A.UC_ARM_REG_PC)))
            pc = u.reg_read(A.UC_ARM_REG_PC)
            self.cycles += n * CYCLES * (0.5 if pc & ~1 == until else 1) # ended somewhere on the way
            who = self.active[-1] if self.active else "main"
            sp = u.reg_read(A.UC_ARM_REG_SP)
            self.deepest[who] = min(sp, self.deepest.get(who, sp))
            assert self.cycles - self.fed < 250000 * MHZ, "watchdog, pc 0x%08x" % pc
            self.happen()
            while pc & ~1 != until and self.interrupt():
                pass
        return pc

    def run(self, ms):
        self.pc = self.go(self.pc, 0, ms * 1000 * MHZ)

    def say(self, text):
        self.inbox += text.encode() + b"\n"

    def stack_left(self):
        """Bytes between the end of the heap and the deepest use of the stack"""
        at = self.sym["_heap_end"]
        words = np.frombuffer(bytes(self.u.mem_read(at, self.sp0 - at)), "<u4")
        return 4 * int(np.argmax(words != FREE)), self.sp0 - at


failed = 0


def check(ok, what):
    global failed
    failed += not ok
    print("  %-4s %s" % ("ok" if ok else "FAIL", what), flush=True)


def until(n, text, ms):
    for _ in range(int(ms / 20)):
        n.run(20)
        if text.encode() in n.out:
            return True
    return False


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
    check(n.line() is True and n.ma < 0.1, "one switch open: it still drives, and no current flows")
    n.sw2, n.load = True, "laser"
    n.run(50)
    check(n.line() is not True and n.ma < 0.1, "stops when it sees light from a laser")


def main():
    if "interlock" in ELF:
        bench()
        print("RESULT:", "FAIL, %d" % failed if failed else "pass")
        return failed != 0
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
    check(until(n, "laser on", 15000), "laser on in setup: %.1f mA, %.1f mW" % (n.ma, n.mw))
    n.run(6000)
    n.say("laser store")
    n.run(100)
    n.say("laser off")
    n.run(100)
    check(n.ma < 0.5, "laser off by command")
    n.say("save")
    n.run(300)
    n.say("start")
    check(until(n, '"counting"', 30000), "air and laser start")
    n.out.clear()
    n.run(3500)
    print("      ", bytes(n.out).decode(errors="replace").strip().splitlines()[-1][:300])
    check(b'"result"' in n.out, "gives results, laser at %.2f mW" % n.mw)
    n.say("pulses raw")
    n.run(1500)
    n.sw1 = False
    n.run(3)
    check(n.line() is not True and n.dac(1) is None, "lid switch opened: both laser pins off within 3 ms")
    n.sw1 = True
    n.run(1000)
    check(n.ma < 0.5, "stays off when the switch closes again")
    left, size = n.stack_left()
    check(left > 1000, "stack: %d of %d bytes never used" % (left, size))
    for k, v in sorted(n.busy.items()):
        print("       %-6s %6d times, longest %4.0f us, mean %4.0f us" % (k, len(v), max(v) / MHZ, np.mean(v) / MHZ))
    check(n.longest_feed < 125000 * MHZ, "longest time between watchdog signals %.0f ms of 250" % (n.longest_feed / MHZ / 1000))
    check(n.flash_errors == 0, "flash written only where it was erased")
    check(n.sense_driven == 0, "the three sense pins were never outputs")

    # power off and on: the settings must be there
    m = Nano(flash=bytearray(n.u.mem_read(FLASH, 128 * 1024)), seed=2)
    m.run(300)
    m.say("get laser_ohm")
    m.run(100)
    check(b"1083" in m.out, "settings are still there after a power cut")
    print("RESULT:", "FAIL, %d" % failed if failed else "pass")
    return failed != 0


if __name__ == "__main__":
    sys.exit(main())
