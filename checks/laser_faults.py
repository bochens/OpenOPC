"""Break every part of the laser driver, one at a time, and see what the laser does.

    python laser_faults.py MAIN.net

Resistors, capacitors and what they join come from the KiCad netlist. Each is made open and
shorted in turn, and so are both junctions of each transistor. Three states are run:
  closed     cover closed, setting for 130 mA
  one open   LASER_EN high, setting at its highest, one switch open. Must stay dark.
  pins high  the same, with COVER_OK and COVER_MID also stuck at 3.3 V. Two faults, for information.
The first two states take the switch U6 at its worst: a TPS22917 turns on at 1.0 V and is
certainly off below 0.35 V; a TPS2553 turns on at 1.1 V at the latest and is certainly off below
0.66 V, and its current limit is taken at the top of its range (data sheet, equation 1).
Pads of U6 and U8 next to each other are also bridged with solder. The laser glows usefully from about 40 mA. Needs ngspice.
"""
import re
import subprocess
import sys
import tempfile
from multiprocessing.pool import ThreadPool

from amplifier import number, rename
from netlist import read

LASER_NETS = ("Net-(R42", "/Laser driver/", "Net-(U7", "Net-(Q", "Net-(C30", "Net-(C32", "Net-(JP1", "Net-(J11", "Net-(J10", "LASER_EN", "LASER_SET", "COVER_")
MODELS = """
.model PFET PMOS(LEVEL=1 VTO=-0.9 KP=12 LAMBDA=0.02)
.model NFET NMOS(LEVEL=1 VTO=1.2 KP=0.25)
.model LD D(IS=1e-17 N=2.35 RS=1.6)
.model DI D(IS=1e-9 N=0.1)
.subckt OP p n o vp
B1 0 x I=1e-3*tanh((V(p)-V(n))*31.4)
R1 x 0 1e8
C1 x 0 500p
Bc x2 0 V=min(max(V(x),0),max(V(vp),0))
Dhi x hx DI
Bh hx 0 V=max(V(vp),0)
Dlo 0 x DI
Ro x2 o 100
Co o 0 5p
.ends"""


def build(values, nets, fault, state, sw):
    ends = {}
    for net, pins in nets.items():
        for ref, pin, _ in pins:
            ends.setdefault(ref, {})[pin] = rename(net)
    n = lambda ref, pin: ends[ref][pin]
    out = [".title laser driver", MODELS]
    for ref, e in ends.items():
        if ref[0] not in "RC" or not ref[1:].isdigit() or len(e) != 2:
            continue
        names = [k for k, p in nets.items() if any(q[0] == ref for q in p)]
        if not any(k.startswith(LASER_NETS) for k in names):
            continue
        a, b = e["1"], e["2"]
        v = number(values[ref])
        kind = fault[1] if fault and fault[0] == ref else None
        if ref[0] == "R" or kind == "short":
            v = {"open": 1e10, "short": 0.05}.get(kind, max(v, 1e-3) if ref[0] == "R" else v)
            out.append(f"R{ref} {a} {b} {v:.6g}")
        elif kind != "open":
            out.append(f"C{ref} {a} {b} {v:.6g}")
    # transistors: pins 1 gate, 2 source, 3 drain
    for q, model in (("Q1", "NFET"), ("Q2", "NFET"), ("Q3", "NFET"), ("Q4", "PFET")):
        g, s, d = (n(q, p) for p in "123")
        k = fault[1] if fault and fault[0] == q else None
        if k != "removed":
            out.append(f"M{q} {d} {g} {s} {s} {model}")
        if k in ("D-S short", "G-S short", "G-D short"):
            x, y = {"D-S short": (d, s), "G-S short": (g, s), "G-D short": (g, d)}[k]
            out.append(f"Rf {x} {y} 0.05")
    out += [f"XA {n('U7', '3')} {n('U7', '2')} {n('U7', '1')} {n('U7', '8')} OP",
            f"XB {n('U7', '5')} {n('U7', '6')} {n('U7', '7')} {n('U7', '8')} OP"]
    vin, on, vout, qod = n("U6", "1"), n("U6", "3"), n("U6", "6"), n("U6", "5")
    dead = fault == ("U6", "in-out short")
    limiter = values["U6"].startswith("TPS2553")
    # worst case: turns on at the lowest voltage when it should be dark, at the highest when it should work
    edge = (0.7 if not limiter else 1.1 if state == "closed" else 0.66)
    gate = "1" if dead else f"(1/(1+exp(-(V({on})-{edge})*60)))"
    if limiter and not dead:
        r = {"open": 1e7, "short": 0.05}.get(fault[1] if fault and fault[0] == "R39" else None, number(values["R39"]))
        # pin open: next to no limit current. Pin shorted to ground: taken as no limit
        top = 1.7 if r < 1e4 else 0.05 if r > 1e6 else 22.98 / (r / 1000) ** 0.94
        out.append(f"Bu6 {vin} {vout} I={gate}*{top}*tanh(V({vin},{vout})/0.1/{top})+V({vin},{vout})*1e-9")
    else:
        out.append(f"Bu6 {vin} {vout} I=V({vin},{vout})*(20*{gate}+1e-9)")
    if not limiter:
        out.append(f"Bq {qod} 0 I=V({qod})*(1-{gate})/150")
    # the current sensor of r6 loads the laser supply; its output only goes to the processor
    if fault and fault[1].startswith("pins "):
        a, b = fault[1][5:].split("-")
        out.append(f"Rf {n(fault[0], a)} {n(fault[0], b)} 0.05")
    las = rename("/Laser driver/LASER_A")
    out += [f"Dl {las} 0 LD", f"Rid {las} 0 1e7", f"V5 {rename('+5V')} 0 5.2", f"V3 {rename('+3V3')} 0 3.3"]
    dac = 3.3 * 130 / 150.3 if state == "closed" else 3.3
    out += [f"Vdac {rename('LASER_SET')} 0 {dac:.4f}", f"Ven {rename('LASER_EN')} 0 3.3"]
    for i, (ref, p, q) in enumerate((("J11", "1", "2"), ("J5", "1", "2"), ("J10", "1", "2"))):
        is_open = state != "closed" and i == sw
        out.append(f"Rsw{i} {n(ref, p)} {n(ref, q)} {1e9 if is_open else 1}")
    jp = [n("JP1", "1"), n("JP1", "2")]
    out.append(f"Rjp {jp[0]} {jp[1]} 0.05")
    for net in ("COVER_OK", "COVER_MID"):
        out.append(f"V{net} {rename(net)} 0 3.3" if state == "pins high" else f"R{net} {rename(net)} 0 1e9")
    if limiter:
        out += [f"Rfl {n('U6', '4')} 0 1e9", f"Ril {n('U6', '5')} 0 1e9"]
    for net in ("JP1_SENSE", "LASER_IMON"):
        out.append(f"R{net} {rename(net)} 0 1e9")
    out.append(".option gmin=1e-13 reltol=1e-3\n.tran 20u 400m 0 200u uic\n.control\nrun\nlet il = @dl[id]\n"
               f"meas tran last avg v({las}) from=350m to=400m\nmeas tran top max v({las}) from=1m to=400m\n.endc\n.end")
    return "\n".join(out)


def current(v):
    """Laser current in mA from its voltage, by the same diode model."""
    import math
    lo, hi = 0.0, 5.0
    for _ in range(60):
        i = (lo + hi) / 2
        lo, hi = (i, hi) if 2.35 * 0.025865 * math.log(i / 1e-17 + 1) + 1.6 * i < v else (lo, i)
    return 1000 * lo


def solve(job):
    text = build(*job)
    with tempfile.NamedTemporaryFile("w", suffix=".cir") as f:
        f.write(text)
        f.flush()
        r = subprocess.run(["ngspice", "-b", f.name], capture_output=True, text=True, timeout=100)
    got = {k: float(v) for k, v in re.findall(r"^(last|top)\s*=\s*(\S+)", r.stdout, re.M)}
    return (current(got["last"]), current(got["top"])) if len(got) == 2 else (None, None)


if __name__ == "__main__":
    values, nets = read(sys.argv[1])
    refs = sorted({p[0] for k, ps in nets.items() if k.startswith(LASER_NETS) for p in ps if re.fullmatch(r"[RC]\d+", p[0])}, key=lambda r: (r[0], int(r[1:])))
    faults = [None] + [(r, k) for r in refs for k in ("open", "short")]
    faults += [(q, k) for q in ("Q1", "Q2", "Q3", "Q4") for k in ("removed", "D-S short", "G-S short", "G-D short")] + [("U6", "in-out short")]
    pins = {}
    for net, ps in nets.items():
        for ref, pin, _ in ps:
            pins.setdefault(ref, {})[pin] = net
    faults += [(u, f"pins {a}-{b}") for u, rows in (("U6", ("12", "23", "45", "56")), ("U7", ("12", "23", "34", "56", "67", "78")), ("U8", ("12", "23", "45")))
               for a, b in rows if pins[u][a] != pins[u][b]]
    states = [("closed", 0), ("one open", 0), ("one open", 1), ("one open", 2), ("pins high", 1)]
    jobs = [(values, nets, f, s, w) for f in faults for s, w in states]
    with ThreadPool(4) as p:
        res = p.map(solve, jobs, chunksize=4)
    k = len(states)
    print(f"{len(faults) - 1} faults in {len(refs)} resistors and capacitors, 4 transistors and U6")
    print("fault: laser mA with cover closed (steady / highest), then highest with trap, front, rear switch open, then with sense pins stuck high")
    bad = 0
    for i, f in enumerate(faults):
        r = res[i * k:(i + 1) * k]
        name = "none" if f is None else " ".join(f)
        show = f is None or any(a is None for a, _ in r) or r[0][1] > 155 or max(x[1] for x in r[1:]) > 1
        dark = all(x[1] is not None and x[1] < 5 for x in r[1:4])
        bad += not dark
        if show:
            num = lambda v: "?" if v is None else f"{v:.0f}"
            print(f"  {name:22s} {num(r[0][0]):>5} / {num(r[0][1]):<5}  " + "  ".join(num(x[1]) for x in r[1:]) + ("" if dark else "   NOT DARK WITH A SWITCH OPEN"))
    print(f"{bad} single faults leave the laser over 5 mA with a switch open")
