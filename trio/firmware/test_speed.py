"""Is the counting code fast enough for the board? Runs it on an emulated Cortex-M55 processor and adds up clock cycles.

The main board gets one such core at 800 MHz (STM32N657). The converters deliver 3 million samples a second, so there are
267 cycles for each. The search interrupts everything else. What it leaves is for measuring the signals it found, and each
stretch of samples has to be finished before too many others wait.

The emulator runs the real machine code, with the instructions that work on four numbers at once, but it knows no timing.
It counts instructions, and each counts as 1.45 cycles in the search and 1.55 in the measuring. Those two averages come from
a price list for every instruction that ran: 2 for the wide ones, 1.5 for a load, 2 for a taken branch, 14 for a division.
Two wide instructions can overlap on the real chip, so it should need fewer. Code, tables and samples are assumed to sit in
the fast memory. A real board has to be measured.

    python test_speed.py        needs arm-none-eabi-gcc and qemu-system-arm 7 or later; writes results/speed.csv
"""
import csv, pathlib, subprocess, tempfile
import numpy as np
import design as D, simulate as S
from common import AIR, PARTICLES, draw

MHZ = 800; EACH = MHZ*1e6/D.FS; PRICE = 1.45, 1.55; HERE = pathlib.Path(__file__).parent
FLAGS = "-mcpu=cortex-m55 -mthumb -mfloat-abi=hard -mfpu=auto -O2 -fno-math-errno -std=gnu11 -Wall -Wextra -Wdouble-promotion -Werror".split()
MAP = """ENTRY(start) MEMORY { CODE (rx): ORIGIN = 0, LENGTH = 512K  RAM (rwx): ORIGIN = 0x21000000, LENGTH = 4M }
SECTIONS { .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) . = ALIGN(4); } > CODE  .ARM.exidx : { *(.ARM.exidx*) *(.ARM.extab*) } > CODE
 data_from = LOADADDR(.data); .data : { . = ALIGN(4); data_at = .; *(.data*) *(.init_array*) *(.fini_array*) . = ALIGN(4); data_end = .; } > RAM AT > CODE
 .bss : { . = ALIGN(16); bss_at = .; *(.bss*) *(COMMON) . = ALIGN(16); bss_end = .; end = .; } > RAM  stack_top = ORIGIN(RAM) + LENGTH(RAM); }"""
FOUND = np.dtype([("kind", "u1"), ("clipped", "?"), ("rough", "?"), ("time", "u8"), ("flight", "f4", 2), ("height", "f4", (3, 6)), ("um", "f4"), ("optical", "f4"), ("flight_um", "f4"), ("misfit", "f4")], align=True)


def build(at):
    (at/"map.ld").write_text(MAP); elf = at/"speed.elf"
    subprocess.run(["arm-none-eabi-gcc", *FLAGS, "-I", HERE, "-nostartfiles", "--specs=rdimon.specs", "-T", at/"map.ld", *(HERE/f for f in ("speed.c", "scatter.c", "tables.c")), "-lm", "-o", elf], check=True)
    subprocess.run(["arm-none-eabi-gcc", *FLAGS, "-I", HERE, "-c", HERE/"scatter.c", "-o", at/"f.o"], check=True); subprocess.run(["arm-none-eabi-gcc", *FLAGS, "-I", HERE, "-c", HERE/"tables.c", "-o", at/"t.o"], check=True)
    text = subprocess.run(["arm-none-eabi-size", at/"f.o", at/"t.o"], capture_output=True, text=True, check=True).stdout.splitlines()[1:]
    return elf, sum(sum(map(int, r.split()[:3])) for r in text) + 6*2*16384


def run(x, at, elf):
    """samples, stretches, cycles of the search, cycles of the measuring, stretches lost, particles"""
    x = x[:len(x)//64*64].astype(np.int16); x.tofile(at/"in.bin")
    r = subprocess.run(["qemu-system-arm", "-M", "mps3-an547", "-nographic", "-monitor", "none", "-serial", "none", "-semihosting-config", "enable=on,target=native", "-icount", "shift=0", "-kernel", elf],
                       input=f"{at/'in.bin'} {at/'out.bin'} {31.25*PRICE[0]} {31.25*PRICE[1]} {EACH}\n", capture_output=True, text=True, timeout=600)
    if r.returncode: raise SystemExit(f"the emulated board stopped: {r.returncode} {r.stderr}")
    n, looks, _, one, two, lost = map(int, r.stdout.split()); return n, looks, one, two, lost, np.fromfile(at/"out.bin", FOUND)


def main():
    rows = []; S.build(); rng = np.random.default_rng(3); air = S.Air()
    head = ["test", "particles_per_cm3_above_0.1um", "stretches_per_s", "search_cycles_per_sample", "measure_us_per_stretch", "search_busy_pct", "measure_busy_pct", "sizes_from_violet_alone_pct", "stretches_lost"]
    with tempfile.TemporaryDirectory() as t:
        at = pathlib.Path(t); elf, memory = build(at)

        def add(name, dense, x):
            n, looks, one, two, lost, p = run(x, at, elf); seconds = n/D.FS; real = p[p["optical"] > .18]
            rows.append([name, dense, looks/seconds, one/n, two/looks/MHZ if looks else 0., 100*one/n/EACH, 100*two/MHZ/1e6/seconds, 100*real["rough"].mean() if len(real) else 0., lost])
            print(*[f"{v:.3g}" if isinstance(v, float) else v for v in rows[-1]], sep="\t", flush=True); return p
        print(*head, sep="\t"); add("no particles", 0, air.samples(rng, np.array([.3]), np.array([1e9]), 60000)[0])
        for d in (.13, .2, .3, .5, 1., 3., 8., 20.):
            x, _ = air.samples(rng, np.full(40, d), 5000. + 1500*np.arange(40), 65024); p = add(f"{d} um", "", x); q, _ = S.count(x)
            same = ~p["rough"]; assert len(p) == len(q) and (p["kind"] == q["kind"]).all() and np.allclose(p["um"][same], q["um"][same], rtol=3e-3), "board and computer version differ"
        for name, times in (("city air", 1), ("smoke", 1), ("smoke", 1.4), ("smoke", 2), ("smoke", 4)):   # 1.4 times: 10,000 per cm3, the maximum concentration
            groups, kind = AIR[name]; air = S.Air(index=PARTICLES[kind]); d = draw(groups, 3., rng, .1, 30.); dense = len(d)/3*times; n = 450048; m = rng.poisson(dense*D.ins.flow*(n - 6000)/D.FS)
            x, _ = air.samples(rng, rng.choice(d, m), 5000 + np.sort(rng.random(m))*(n - 6000), n); add(name + (f", {times} times as dense" if times > 1 else ""), round(dense), x)
    print(f"code, tables and samples: {memory/1024:.0f} KB")
    with open(HERE/"results/speed.csv", "w", newline="") as f: w = csv.writer(f); w.writerow(head); w.writerows([[f"{v:.3g}" if isinstance(v, float) else v for v in r] for r in rows])


if __name__ == "__main__": main()
