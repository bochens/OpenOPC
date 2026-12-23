"""Is the counting code fast enough for the board? Runs it on an emulated Cortex-M7 processor and adds up clock cycles.

The main board gets one such core at 480 MHz (STM32H7R3). The converters deliver 3 million samples a second, so there
are 160 cycles for each. The search interrupts everything else. What it leaves is for measuring the flashes, and each
stretch of samples has to be finished before too many others wait.

The emulator runs the real machine code but knows no timing. The cycles come from a simple price list: 1 for most
instructions, 2 for a load, 3 for a taken branch, 14 for a division or square root of floats. That fits a processor
that starts one instruction at a time. This one can start two, so it should need fewer. Code, tables and samples are
assumed to sit in the fast memory. A real board has to be measured.

    python test_speed.py        needs arm-none-eabi-gcc, unicorn, capstone and pyelftools; writes results/speed.csv
"""
import csv, pathlib, subprocess, tempfile
import numpy as np, capstone
from elftools.elf.elffile import ELFFile
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS, UC_HOOK_BLOCK, UC_HOOK_MEM_INVALID
from unicorn import arm_const as A
import design as D, simulate as S
from common import AIR, PARTICLES, draw

MHZ = 480; EACH = MHZ*1e6/D.FS; HISTORY = 16384; RAM, SIZE, HALT, OUT = 0x20000000, 620*1024, 0x10000000, 0x30000000; HERE = pathlib.Path(__file__).parent
FLAGS = "-mcpu=cortex-m7 -mthumb -mfloat-abi=hard -mfpu=fpv5-d16 -O2 -funroll-loops -fno-math-errno -std=c11 -Wall -Wextra -Wdouble-promotion -Werror".split()
GLUE = """#include "flashes.h"
static finder f; int16_t ring[SENSORS][HISTORY]; uint32_t reported, lost[3];
static void got(const particle *p, void *u) { (void)u; ((particle *)0x30000000)[reported++] = *p; }
void begin(void) { finder_start(&f, &trio_design, (const int16_t (*)[HISTORY])ring, got, 0); }
void search(uint32_t taken) { finder_search(&f, taken); }
int look(void) { int r = finder_look(&f); lost[0] = f.crowded; lost[1] = f.missed; lost[2] = f.late; return r; }
"""
MAP = "ENTRY(begin) SECTIONS { . = 0x20000000; .text : { *(.text*) *(.rodata*) *(.data*) *(.ARM*) } .bss : { *(.bss*) *(COMMON) } end = .; }"


class Core:
    """One emulated processor core with the counting code in its memory."""

    def __init__(self):
        with tempfile.TemporaryDirectory() as t:
            t = pathlib.Path(t); (t/"glue.c").write_text(GLUE); (t/"map.ld").write_text(MAP)
            subprocess.run(["arm-none-eabi-gcc", *FLAGS, "-I", HERE, "-nostartfiles", "--specs=nosys.specs", "-T", t/"map.ld", t/"glue.c", HERE/"flashes.c", HERE/"tables.c", "-lm", "-o", t/"code.elf"], check=True, stderr=subprocess.DEVNULL)
            e = ELFFile(open(t/"code.elf", "rb")); self.at = {s.name: s["st_value"] for s in e.get_section_by_name(".symtab").iter_symbols()}
            parts = [(s["p_vaddr"], s.data()) for s in e.iter_segments() if s["p_filesz"]]
        self.memory = self.at["end"] - RAM; u = self.u = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS); u.ctl_set_cpu_model(A.UC_CPU_ARM_CORTEX_M7)
        u.mem_map(RAM, SIZE); u.mem_map(HALT, 4096); u.mem_map(OUT, 1 << 22); u.mem_write(HALT, bytes.fromhex("984700bf00bf"))              # blx r3
        for a, d in parts: u.mem_write(a, d)
        self.md = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_THUMB | capstone.CS_MODE_MCLASS); self.price = {}; self.cycles = 0
        u.hook_add(UC_HOOK_BLOCK, self.block); u.hook_add(UC_HOOK_MEM_INVALID, lambda *a: print("wrong address", hex(a[2])) or False)

    def cost(self, address, size):
        """cycles of a run of instructions without a branch in between; the branch at its end is counted as taken"""
        total = 0; name = ""
        for i in self.md.disasm(bytes(self.u.mem_read(address, size)), address):
            name = i.mnemonic.split(".")[0]
            if name.startswith(("ldm", "stm", "push", "pop", "vldm", "vstm", "vpush", "vpop")): total += 2 + i.op_str.count(",")
            elif name.startswith(("ldr", "vldr", "strd")): total += 2
            elif name.startswith(("vdiv", "vsqrt")): total += 14
            elif name.startswith(("sdiv", "udiv")): total += 8
            elif name.startswith(("vfma", "vfms", "vfnm", "vmla", "vmls", "vnml")): total += 3
            else: total += 1
        return total + (2 if name.startswith(("cb", "tb", "pop")) or name[0] == "b" and name[:3] not in ("bic", "bfi", "bfc") else 0)

    def block(self, u, address, size, _):
        k = address, size; p = self.price.get(k)
        if p is None: p = self.price[k] = self.cost(*k)
        self.cycles += p

    def call(self, name, argument=0):
        """returns the result and the cycles it took"""
        u = self.u; before = self.cycles; u.reg_write(A.UC_ARM_REG_SP, RAM + SIZE - 64); u.reg_write(A.UC_ARM_REG_R0, argument); u.reg_write(A.UC_ARM_REG_R3, self.at[name] | 1)
        u.emu_start(HALT | 1, HALT + 2); return u.reg_read(A.UC_ARM_REG_R0), self.cycles - before

    def numbers(self, name, count): return np.frombuffer(bytes(self.u.mem_read(self.at[name], 4*count)), np.uint32)


def run(x):
    """The core against the clock. Cycles of the search for each sample, of the measuring for each stretch"""
    c = Core(); c.call("begin"); first = 0; second = []; free = 0.; put = c.at["ring"]; n = len(x)//32*32; x = x[:n].T.copy(); known = 0
    for t in range(0, n, 32):
        for s in range(6): c.u.mem_write(put + 2*(s*HISTORY + t % HISTORY), x[s, t:t + 32].tobytes())
        q = c.call("search", t + 32)[1]; first += q; left = 1 - q/32/EACH; now = (t + 32)/D.FS
        while free <= now:                                                  # what the search leaves goes to whatever waits
            more, q = c.call("look")
            if not more: break
            second.append(q); start = max(free, now - 32/D.FS); free = start + q/MHZ/1e6/left
    while c.call("look")[0]: pass
    found = c.numbers("reported", 1)[0]; dt = np.dtype([("kind", "u1"), ("clipped", "?"), ("rough", "?"), ("time", "u8"), ("flight", "f4", 2), ("height", "f4", (3, 6)), ("um", "f4"), ("optical", "f4"), ("flight_um", "f4"), ("misfit", "f4")], align=True)
    p = np.frombuffer(bytes(c.u.mem_read(OUT, int(found)*dt.itemsize)), dt); return first/n, np.array(second), p, c.numbers("lost", 3), n/D.FS, c.memory


def main():
    rows = []; S.build(); rng = np.random.default_rng(3); air = S.Air(); head = ["test", "particles_per_cm3_above_0.1um", "stretches_per_s", "search_cycles_per_sample", "measure_us_per_stretch", "search_busy_pct", "measure_busy_pct", "sizes_from_violet_alone_pct", "stretches_lost"]
    def add(name, dense, x):
        one, two, p, lost, seconds, memory = run(x); real = p[p["optical"] > .18] if len(p) else p
        rows.append([name, dense, len(two)/seconds, one, two.mean()/MHZ if len(two) else 0., 100*one/EACH, 100*two.sum()/MHZ/1e6/seconds, 100*real["rough"].mean() if len(real) else 0., int(lost[1] + lost[2])])
        print(*[f"{v:.3g}" if isinstance(v, float) else v for v in rows[-1]], sep="\t", flush=True); return p, memory
    print(*head, sep="\t"); add("no particles", 0, air.samples(rng, np.array([.3]), np.array([1e9]), 60000)[0])
    for d in (.13, .2, .3, .5, 1., 3., 8.):
        x, _ = air.samples(rng, np.full(40, d), 5000. + 1500*np.arange(40), 65000); p, memory = add(f"{d} um", "", x); q, _ = S.count(x)
        same = ~p["rough"]; assert len(p) == len(q) and (p["kind"] == q["kind"]).all() and np.allclose(p["um"][same], q["um"][same], rtol=3e-3), "board and computer version differ"
    for name, times in (("city air", 1), ("smoke", 1), ("smoke", 2), ("smoke", 4)):
        groups, kind = AIR[name]; air = S.Air(index=PARTICLES[kind]); d = draw(groups, 3., rng, .1, 12.); dense = len(d)/3*times; n = 450000; m = rng.poisson(dense*D.ins.flow*(n - 6000)/D.FS)
        x, _ = air.samples(rng, rng.choice(d, m), 5000 + np.sort(rng.random(m))*(n - 6000), n); add(name + (f", {times} times as dense" if times > 1 else ""), round(dense), x)
    print(f"code, tables and samples: {memory/1024:.0f} KB of 620")
    with open(HERE/"results/speed.csv", "w", newline="") as f: w = csv.writer(f); w.writerow(head); w.writerows([[f"{v:.3g}" if isinstance(v, float) else v for v in r] for r in rows])


if __name__ == "__main__": main()
