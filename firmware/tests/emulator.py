"""An emulated STM32G4, for running a compiled program byte for byte without a board.

The other tests compile the firmware for a computer and leave out board/. Here the real binary runs, with small stand-ins
for the parts of the chip around the processor. That finds crashes, endless loops, forgotten pin settings and too little
memory. It can't show that the stand-ins behave as the real chip does. USB is left out. Interrupts come at random moments,
also inside each other, as on the chip.

An instrument makes a subclass of Chip with its own circuit: see emulate.py here and in nano/firmware/tests.
Needs unicorn and numpy.
"""
import datetime
import struct
import subprocess

import numpy as np
from unicorn import Uc, UcError, UC_ARCH_ARM, UC_HOOK_MEM_INVALID, UC_HOOK_MEM_WRITE, UC_MODE_MCLASS, UC_MODE_THUMB
from unicorn import arm_const as A

MHZ, CYCLES = 170, 1.4            # clock, and assumed clock cycles per instruction
FLASH, RAM, PAD = 0x08000000, 0x20000000, 0x10000000
GPIOA, GPIOB = 0x48000000, 0x48000400
ADC1, ADC2, ADC3, ADC4 = 0x50000000, 0x50000100, 0x50000400, 0x50000500
DAC, TIM3, TIM6, TIM7 = 0x50000800, 0x40000400, 0x40001000, 0x40001400
RCC, FLASH_REG, EXTI, DMA = 0x40021000, 0x40022000, 0x40010400, 0x40020000
USART1, USART3 = 0x40013800, 0x40004800
RTC, PWR = 0x40002800, 0x40007000
FREE = 0xA5A5A5A5


class Reset(Exception):
    pass


class Chip:
    IRQ = {"DMA": 11, "COVER": 23, "USART": 37, "FAN": 40, "TIM7": 55}
    RAM_SIZE = 32 * 1024
    BLOCK = 512                   # samples for each interrupt of the converters
    USART = USART1
    COVER_LINE = 8                # number of the pin COVER_OK, on port A

    def __init__(self, elf, flash=None, seed=1):
        self.rng = np.random.default_rng(seed)
        out = subprocess.run(["arm-none-eabi-nm", elf], capture_output=True, text=True, check=True).stdout
        self.sym = {f[2]: int(f[0], 16) for f in map(str.split, out.splitlines()) if len(f) == 3}
        self.arm = False                                       # the point COVER_OK
        self.reg, self.cycles, self.pending, self.active = {RCC + 0x94: 1 << 27}, 0.0, set(), []
        self.out, self.inbox, self.fifo = bytearray(), bytearray(), 0.0
        self.next_ms, self.next_dma, self.half = 0.0, 1e18, 0
        self.fed, self.longest_feed, self.busy = 0.0, 0.0, {}
        self.flash_errors = 0
        self.deepest = {}

        u = self.u = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
        u.ctl_set_cpu_model(A.UC_CPU_ARM_CORTEX_M4)
        u.mem_map(FLASH, 128 * 1024)
        u.mem_map(RAM, self.RAM_SIZE)
        u.mem_map(PAD, 4096)
        u.mem_map(0x1FFF7000, 4096)
        u.mem_write(0x1FFF75A8, struct.pack("<H", 1037))       # a chip's own readings at 30 and 130 C, here 25 C
        u.mem_write(0x1FFF75CA, struct.pack("<H", 1378))
        image = open(elf + ".bin", "rb").read()
        self.image = flash or bytearray(image + b"\xff" * (128 * 1024 - len(image)))
        u.mem_write(FLASH, bytes(self.image))
        u.mem_write(RAM, struct.pack("<I", FREE) * (self.RAM_SIZE // 4))
        for base, size in ((0x40000000, 0x30000), (0x48000000, 0x2000), (0x50000000, 0x1000), (0xE0000000, 0x100000)):
            u.mmio_map(base, size, self.read, base, self.write, base)
        u.hook_add(UC_HOOK_MEM_INVALID, self.invalid)
        u.hook_add(UC_HOOK_MEM_WRITE, self.flash_write, begin=FLASH, end=FLASH + 128 * 1024 - 1)
        self.sp0, self.start = struct.unpack("<II", self.image[:8])
        u.reg_write(A.UC_ARM_REG_SP, self.sp0)
        self.pc = self.start

    # ---- what an instrument adds ----
    def pins(self, port):
        """Levels of the input pins of GPIOA or GPIOB"""
        raise NotImplementedError

    def adc(self, base, channel):
        """Counts of an extra reading"""
        raise NotImplementedError

    def circuit(self, ms):
        """Let the circuit go on for ms"""

    def samples(self):
        """One value per us for each converter's DMA channel, in counts"""
        raise NotImplementedError

    def written(self, a, v):
        """After each write to a register"""

    def more_read(self, a):
        """Registers of parts that only this instrument uses, or None"""

    # ---- registers ----
    def r(self, a):
        return self.reg.get(a, 0)

    def read(self, uc, off, size, base):
        a = base + off
        v = self.r(a)
        more = self.more_read(a)
        if more is not None:
            return more
        if a == 0xE0001004:                                    # the cycle counter; waiting loops go faster
            self.cycles += 40
            return int(self.cycles) & 0xFFFFFFFF
        if a == TIM6 + 0x24:
            self.cycles += 3
            return int(self.cycles) % MHZ
        if a in (GPIOA + 0x10, GPIOB + 0x10):
            return self.pins(a - 0x10)
        if a in (ADC1, ADC2, ADC3, ADC4):
            return 0x7FF
        if a == RCC:
            return v | (v & 1 << 24) << 1
        if a == RCC + 8:
            return v & ~12 | (v & 3) << 2
        if a == RCC + 0x98:
            return v | (v & 1) << 1
        if a == FLASH_REG + 0x10 or a == 0x4000300C:           # flash and watchdog: ready
            return 0
        if a == FLASH_REG + 0x20:                              # two banks, as delivered
            return 1 << 22
        if a == self.USART + 0x1C:
            return (0x80 if self.fifo < 8 else 0) | (0x20 if self.inbox else 0) | 0x600000
        if a == self.USART + 0x24:
            return self.inbox.pop(0) if self.inbox else 0
        return v

    def write(self, uc, off, size, v, base):
        a = base + off
        if a in (GPIOA + 0x18, GPIOB + 0x18):
            o = a - 4
            self.reg[o] = (self.r(o) | v & 0xFFFF) & ~(v >> 16)
        elif a in (ADC1 + 8, ADC2 + 8, ADC3 + 8, ADC4 + 8):
            self.reg[a] = v & ~0x80000000
            if v & 8:                                          # start of extra readings, 1 to 4 of them
                order = self.r(a - 8 + 0x4C)
                for k in range((order & 3) + 1):
                    self.cycles += 60
                    self.reg[a - 8 + 0x80 + 4 * k] = self.adc(a - 8, order >> (9 + 6 * k) & 31)
        elif 0xE000E100 <= a < 0xE000E120:                     # interrupts are switched on bit by bit
            self.reg[a] = self.r(a) | v
        elif a in (EXTI + 0x14, DMA + 4):
            t = a if a != DMA + 4 else DMA
            self.reg[t] = self.r(t) & ~(v if t != DMA or not v & 1 else 15)
        elif a == 0x40003000 and v == 0xAAAA:
            self.longest_feed = max(self.longest_feed, self.cycles - self.fed)
            self.fed = self.cycles
        elif a == self.USART + 0x28:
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
            self.next_dma = self.cycles + self.BLOCK * MHZ
        self.written(a, v)

    def flash_write(self, uc, access, a, size, v, _):
        now = uc.mem_read(a, size)
        self.flash_errors += any(b != 255 for b in now) or not self.r(FLASH_REG + 0x14) & 1 or a < FLASH + 124 * 1024

    def invalid(self, uc, access, a, size, v, _):
        self.bad = "bad address 0x%08x at pc 0x%08x" % (a, uc.reg_read(A.UC_ARM_REG_PC))
        return False

    def mode(self, port, pin):
        """0 input, 1 output, 2 used by a part of the chip, 3 analog. All pins start as 3."""
        return self.reg.get(port, 0xFFFFFFFF) >> 2 * pin & 3

    def level(self, port, pin):
        """What the program drives there: True, False or None if it doesn't"""
        return bool(self.r(port + 0x14) >> pin & 1) if self.mode(port, pin) == 1 else None

    def dac(self, channel):
        on = self.r(DAC) >> (16 * channel) & 1
        return self.r(DAC + (0x14 if channel else 0x08)) / 4095 * 3.3 if on else None

    def edge(self, line, name):
        """A falling edge on an input that may raise an interrupt"""
        if self.r(EXTI) >> line & 1:
            self.reg[EXTI + 0x14] = self.r(EXTI + 0x14) | 1 << line
            self.pending.add(name)

    # ---- time and interrupts ----
    def happen(self):
        if self.cycles >= self.next_ms:
            self.next_ms += 1000 * MHZ
            self.circuit(1.0)
            self.fifo = max(0, self.fifo - 11.5)
            if self.r(TIM7) & 1:
                self.reg[TIM7 + 0x10] = 1
                self.pending.add("TIM7")
        if self.cycles >= self.next_dma:
            self.next_dma += self.BLOCK * MHZ
            for k, counts in enumerate(self.samples()):
                data = np.clip(counts, 0, 4095).astype("<u2").tobytes()
                self.u.mem_write(self.r(DMA + 0x14 * (k + 1)) + self.half * 2 * self.BLOCK, data)
            self.reg[DMA] = self.r(DMA) | (4, 2)[self.half]
            self.half ^= 1
            self.pending.add("DMA")
        if self.r(self.USART) & 0x20 and self.inbox or self.r(self.USART) & 0x80 and self.fifo < 8:
            self.pending.add("USART")

    def priority(self, name):
        return self.r(0xE000E400 + self.IRQ[name]) >> 4 & 15

    def interrupt(self):
        """Runs the most urgent waiting interrupt that may break in now."""
        u = self.u
        for name in sorted(self.pending, key=self.priority):
            n = self.IRQ[name]
            if not self.r(0xE000E100 + 4 * (n // 32)) >> n % 32 & 1:
                continue
            if self.active and self.priority(name) >= self.priority(self.active[-1]) or u.reg_read(A.UC_ARM_REG_PRIMASK) & 1:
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

    def until(self, text, ms):
        for _ in range(int(ms / 20)):
            self.run(20)
            if text.encode() in self.out:
                return True
        return False

    def stack_left(self):
        """Bytes between the end of the heap and the deepest use of the stack"""
        at = self.sym["_heap_end"]
        words = np.frombuffer(bytes(self.u.mem_read(at, self.sp0 - at)), "<u4")
        return 4 * int(np.argmax(words != FREE)), self.sp0 - at

    def print_times(self):
        for k, v in sorted(self.busy.items()):
            print("       %-6s %6d times, longest %4.0f us, mean %4.0f us" % (k, len(v), max(v) / MHZ, np.mean(v) / MHZ))


def crc(data, bits, poly, value=0):
    top = 1 << bits - 1
    for byte in data:
        for k in range(8):
            value = (value << 1 & 2 * top - 1) ^ (poly if bool(value & top) != bool(byte << k & 128) else 0)
    return value


def bcd(v):
    return v // 10 << 4 | v % 10


class Clock:
    """The clock in the chip. It has its own battery, so it outlives a Chip. The Chip counts its time in ms."""

    def __init__(self, crystal=True):
        self.crystal, self.reg, self.set_to, self.set_at, self.locked = crystal, {}, None, 0.0, True
        self.charging = 0

    def write(self, chip, a, v):
        """True if the register is one of the clock's"""
        if a == PWR + 0x0C:
            self.charging += v >> 8 & 1
        elif a == RCC + 0x90:
            assert chip.r(PWR) >> 8 & 1, "clock domain is still locked"
            self.reg["bdcr"] = v
        elif RTC <= a < RTC + 0x40:
            assert chip.r(RCC + 0x58) >> 10 & 1 and chip.r(PWR) >> 8 & 1, "the clock is locked"
            self.write_rtc(chip, a - RTC, v)
        else:
            return False
        return True

    def write_rtc(self, chip, a, v):
        if a == 0x24:
            self.locked = not (self.reg.get("key") == 0xCA and v == 0x53)
            self.reg["key"] = v
            return
        assert not self.locked, "clock written without its key"
        if a in (0, 4, 0x10):
            assert self.reg.get(0x0C, 0) & 0x80, "clock written while it runs"
        if a == 0x0C and self.reg.get(a, 0) & 0x80 and not v & 0x80:
            assert self.reg[0x10] == 127 << 16 | 255, "wrong division of 32768 Hz"
            t, d = self.reg[0], self.reg[4]
            num = [(x >> 4) * 10 + (x & 15) for x in (d >> 16 & 255, d >> 8 & 31, d & 63, t >> 16 & 63, t >> 8 & 127, t & 127)]
            self.set_to, self.set_at = datetime.datetime(2000 + num[0], *num[1:]), chip.ms
            assert d >> 13 & 7 == self.set_to.isoweekday(), "wrong day of the week"
        self.reg[a] = v

    def read(self, chip, a):
        """None if the register is not one of the clock's"""
        if a == RCC + 0x90:                                    # the crystal takes a second to start
            v = self.reg.get("bdcr", 0)
            self.reg.setdefault("on", chip.ms) if v & 1 else self.reg.pop("on", None)
            return v & ~2 | (2 if v & 1 and self.crystal and (self.set_to or chip.ms - self.reg["on"] > 1000) else 0)
        if a == RTC + 0x0C:
            v = self.reg.get(0x0C, 0)
            return v & 0x80 | v >> 1 & 0x40 | (0x10 if self.set_to else 0)
        if a in (RTC, RTC + 4) and self.set_to:
            t = self.set_to + datetime.timedelta(seconds=int((chip.ms - self.set_at) / 1000))
            return (bcd(t.hour) << 16 | bcd(t.minute) << 8 | bcd(t.second) if a == RTC else
                    bcd(t.year - 2000) << 16 | t.isoweekday() << 13 | bcd(t.month) << 8 | bcd(t.day))
        return None


class OutsideSensor:
    """The Sensirion sensor outside the box, bit by bit on two wires: PF0 data, PF1 clock"""
    PORT, DATA, CLOCK = 0x48001400, 1, 2

    def __init__(self, temp_c=12.0, humidity=60.0):
        words = [round((temp_c + 45) / 175 * 65535), round((humidity + 6) / 125 * 65535)]
        self.answer = b"".join(w.to_bytes(2, "big") + bytes([crc(w.to_bytes(2, "big"), 8, 0x31, 255)]) for w in words)
        self.fitted, self.measured, self.readings = True, None, 0
        self.lines, self.low, self.bits, self.state = 3, False, [], ""
        self.last_edge, self.shortest = 0, 1e9

    def level(self, chip):
        """Both wires. The chip may only ever pull them low."""
        r = chip.r
        out = 0
        for pin in (0, 1):
            driven = r(self.PORT) >> 2 * pin & 3 == 1
            assert not driven or r(self.PORT + 4) >> pin & 1, "a wire of the outside sensor is driven high"
            out |= (not driven or r(self.PORT + 0x14) >> pin & 1) << pin
        return out & ~(self.low and self.fitted)

    def write(self, chip, a, v):
        if a == self.PORT + 0x18:
            chip.reg[a - 4] = (chip.r(a - 4) | v & 0xFFFF) & ~(v >> 16)
            self.step(chip)

    def step(self, chip):
        old, new = self.lines, self.level(chip)
        self.lines = new
        if (old ^ new) & self.CLOCK:
            self.shortest = min(self.shortest, (chip.cycles - self.last_edge) / MHZ)
            self.last_edge = chip.cycles
            (self.rise if new & self.CLOCK else self.fall)(chip, new & self.DATA)
        elif new & self.CLOCK and old != new:                  # start or stop
            self.state, self.bits = ("" if new & self.DATA else "address"), []

    def rise(self, chip, data):
        if self.state:
            self.bits.append(data)

    def fall(self, chip, _):
        n = len(self.bits)
        if self.state == "send":
            if n == 9:
                if self.bits[8] or self.at == 5:
                    self.readings += self.at == 5
                    self.state, self.low, self.measured = "", False, None
                    self.lines = self.level(chip)
                    return
                self.at, self.bits, n = self.at + 1, [], 0
            self.low = n < 8 and not self.answer[self.at] >> 7 - n & 1
        elif self.state:
            byte = int("".join(map(str, self.bits[:8])) or "0", 2)
            if n == 8:
                ready = self.measured is not None and chip.cycles - self.measured > 8300 * MHZ
                self.low = byte == 0x88 or byte == 0x89 and ready if self.state == "address" else byte == 0xFD
            elif n == 9:
                ok, self.low, self.bits = self.low, False, []
                if self.state == "command" and ok:
                    self.measured = chip.cycles
                self.state = "" if not ok or self.state == "command" else "send" if byte & 1 else "command"
                if self.state == "send":
                    self.at, self.low = 0, not self.answer[0] >> 7
        self.lines = self.level(chip)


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


failed = 0


def check(ok, what):
    global failed
    failed += not ok
    print("  %-4s %s" % ("ok" if ok else "FAIL", what), flush=True)


def result():
    print("RESULT:", "FAIL, %d" % failed if failed else "pass")
    return failed != 0
