"""Simulate the detector board of OpenOPC Micro from its schematic.

    python amplifier_micro.py DETECTOR.net

Every resistor, capacitor, diode and amplifier of the KiCad netlist is used. The regulator is an
ideal 3.3 V, the 5 V supply an ideal 5 V. Three questions: how high does each of the three outputs
go for a scatter signal of a given size, how noisy is it, and does it settle in time for the next scatter signal?
Needs ngspice.
"""
import math
import re
import sys
from multiprocessing import Pool

import numpy as np

from amplifier import OPA365, TLV9062, number, opamp, rename, spice
from netlist import read

OUT = {"HIGH": "/HIGH", "LOW": "/LOW", "LARGE": "/LARGE"}
KINDS = {"OPA365": ("opa365", [("3", "2", "6")], "7", "4"), "TLV9062": ("tlv9062", [("3", "2", "1"), ("5", "6", "7")], "8", "4")}


def deck(path, source, body, scale=None, diode_pf=25.0):
    values, nets = read(path)
    ends = {}
    for net, pins in nets.items():
        for ref, pin, _ in pins:
            ends.setdefault(ref, {})[pin] = rename(net)
    lines = [".title micro detector", opamp("opa365", OPA365), opamp("tlv9062", TLV9062), ".model dclamp D(IS=1e-12 N=0.05)",
             ".model bav D(IS=3e-15 N=1.05 RS=1 CJO=1.5p)"]
    for ref, e in ends.items():
        v = values[ref]
        if re.fullmatch(r"[RC]\d+", ref):
            lines.append(f"{ref} {e['1']} {e['2']} {number(v) * (scale or {}).get(ref, 1):.6g}")
        elif ref.startswith("FB"):
            lines.append(f"R{ref} {e['1']} {e['2']} 0.2")
        elif v.startswith("LP5907"):
            lines.append(f"V{ref} {e['5']} 0 DC 3.3 PWL(0 0 1m 3.3)")
        elif v == "BAV199":                                # two diodes in series, from pin 1 over 3 to 2
            lines += [f"D{ref}a {e['1']} {e['3']} bav", f"D{ref}b {e['3']} {e['2']} bav"]
        elif v == "BPW34":
            lines += [f"Cpd {e['1']} {e['2']} {diode_pf + 1}p", f"Ipd {e['1']} {e['2']} {source}"]
        for k, (model, units, vcc, vee) in KINDS.items():
            if v.startswith(k):
                lines += [f"X{ref}{i} {e[p]} {e[n]} {e[vcc]} {e[vee]} {e[o]} {model}" for i, (p, n, o) in enumerate(units)]
    lines.append(f"V5 {rename('/+5V_IN')} 0 DC 5 PWL(0 0 1m 5)")
    # the cable and the converter's input filter on the main board: 640 kHz
    lines += [f"Rx{k} {rename(n)} o{k} 249\nCx{k} o{k} 0 1n" for k, n in OUT.items()]
    return "\n".join([*lines, ".options reltol=1e-4 abstol=1e-13 gmin=1e-14 method=gear itl1=500", body, ".end"])


def small(path, **kw):
    """For each output: gain in V per A, bandwidth, highest hump above the flat part in dB, noise in nA (1 kHz up)."""
    out = {}
    for k in OUT:
        d = spice(deck(path, "DC 400n AC 1", f"""
.control
set wr_singlescale
set wr_vecnames=0
ac dec 60 100 100meg
wrdata ac.txt vdb(o{k})
noise v(o{k}) Ipd dec 60 100 100meg
setplot noise1
wrdata n.txt onoise_spectrum
.endc""", **kw))
        f, g = d["ac"].T
        n = np.interp(f, *d["n"].T)
        flat = np.interp(np.log(1e4), np.log(f), g)
        above = f > 1e4
        gain = 10 ** (flat / 20)
        band = f > 1e3
        shot = 2 * 1.602e-19 * 0.4e-6 * 10 ** (g / 10)
        noise = math.sqrt(np.trapezoid((n ** 2 + shot)[band], f[band])) / gain * 1e9
        out[k] = (gain, np.interp(3 - flat, -g[above], f[above]), g.max() - flat, noise)
    return out


def flash(path, peak_ua, width_us=9.0, **kw):
    """The board is switched on from nothing, and the scatter signal comes 1.5 s later, so the resting state is the real one.
    Step of each output, V, and time until each is back within 5 mV of rest, us."""
    s = width_us / 4
    source = f"DC 400n PWL({' '.join(f'{1.5e6 + t:.3f}u {0.4e-6 + peak_ua * 1e-6 * math.exp(-t * t / 2 / s / s):.6g}' for t in np.linspace(-4 * s, 4 * s, 81))})"
    d = spice(deck(path, source, f""".control
set wr_singlescale
set wr_vecnames=0
tran 1u 1.5012 1.4999 200u uic
wrdata t.txt {' '.join('v(o' + k + ')' for k in OUT)}
.endc""", **kw))["t"]
    t, out = (d[:, 0] - 1.5) * 1e6, {}
    for i, k in enumerate(OUT, 1):
        rest = np.interp(-20, t, d[:, i])
        dv = d[:, i] - rest
        j = np.argmax(abs(np.where(abs(t) < 40, dv, 0)))
        late = t[(abs(dv) > 5e-3) & (t > 0)]
        out[k] = (abs(dv[j]), rest, late.max() if len(late) else 0.0)
    return out


if __name__ == "__main__":
    p = sys.argv[1]
    for name, kw in (("typical parts", {}), ("photodiode 40 pF, C1 1.75 pF", dict(diode_pf=40, scale={"C1": 0.875})), ("photodiode 15 pF, C1 2.25 pF", dict(diode_pf=15, scale={"C1": 1.125}))):
        print(name)
        for k, (g, bw, hump, noise) in small(p, **kw).items():
            print(f"  {k:6s} {g * 1e-6:8.4f} V per uA, bandwidth {bw / 1e3:5.0f} kHz, hump {hump:4.2f} dB, noise {noise:6.2f} nA")
    print("\nScatter signal of 9 us: step of each output in V, and us until it is back within 5 mV")
    print("  uA        HIGH               LOW                LARGE")
    sizes = (0.0042, 0.024, 0.1, 0.3, 1, 3, 10, 30, 65)
    with Pool(4) as pool:
        results = pool.starmap(flash, [(p, ua) for ua in sizes], chunksize=1)
    for ua, r in zip(sizes, results):
        print(f"  {ua:<7g}" + "".join(f"  {v:6.4f} ({t:4.0f} us)  " for v, _, t in r.values()) + "   rest " + " ".join(f"{v[1]:.3f}" for v in r.values()))
