"""Simulate the detector amplifier and both converter channels from the real schematics.

    python amplifier.py DETECTOR.net MAIN.net [--csv pulses.csv]

Resistors and capacitors, and what they join, come from the KiCad netlists. The op-amps are
models with the data sheet's bandwidth, slew rate, noise and output limits, not the makers' own.
Needs ngspice.
"""
import argparse
import math
import pathlib
import re
import subprocess
import tempfile

import numpy as np

from netlist import read

# gain-bandwidth Hz, slew V/s, white noise V/rtHz, noise corner Hz, input capacitance F, output ohm
OPA365 = dict(gbw=50e6, slew=25e6, en=4.5e-9, corner=5e3, cin=8e-12, rout=30)
TLV9062 = dict(gbw=10e6, slew=6.5e6, en=10e-9, corner=2e3, cin=5e-12, rout=100)
DIODE_PF = 38.0       # BPW34 at 1 V bias, read between the data sheet's 0 V and 3 V values
TRACE_PF = 3.0


def number(text):
    m = re.match(r"([\d.]+)\s*([pnumkM]?)", text)
    return float(m[1]) * {"p": 1e-12, "n": 1e-9, "u": 1e-6, "m": 1e-3, "": 1, "k": 1e3, "M": 1e6}[m[2]]


def opamp(name, p):
    """One-pole amplifier with slew limit, output clamp and input noise."""
    gm = 1e-3
    c = gm / (2 * math.pi * p["gbw"])
    imax = p["slew"] * c
    rn = p["en"]**2 / (4 * 1.380649e-23 * 300.15)
    return f"""
.subckt {name} inp inn vcc vee out
Rn nz 0 {rn:.6g}
Vn nz2 0 0
En inx inp nz 0 1
Cd inx inn {p['cin']:.4g}
Rid inx inn 1e13
B1 0 x I={imax:.5g}*tanh({gm:.5g}*(V(inx)-V(inn))/{imax:.5g})
Rx x 0 {1e6 / gm:.5g}
Cx x 0 {c:.5g}
* the output cannot pass its supply pins
Dh x vh dclamp
Dl vl x dclamp
Bh vh 0 V=V(vcc)-0.035
Bl vl 0 V=V(vee)+0.035
Eo o1 0 x 0 1
Ro o1 out {p['rout']}
.ends"""


def rename(n):
    """A name ngspice accepts. Plus and minus must stay different."""
    return "0" if n == "GND" else re.sub(r"[^A-Za-z0-9_]", "_", n.replace("+", "p").replace("-", "n"))


def passives(nets, values, prefix, allow, scale=None):
    ends = {}
    for net, pins in nets.items():
        for ref, pin, _ in pins:
            ends.setdefault(ref, []).append(net)
    lines = []
    for ref, e in sorted(ends.items()):
        if ref[0] in "RC" and ref[1:].isdigit() and len(e) == 2 and set(e) & allow:
            v = number(values[ref]) * (scale or {}).get(prefix + ref, 1)
            v = max(v, 1e-3) if ref[0] == "R" else v
            lines.append(f"{ref[0]}{prefix}{ref} {prefix}{rename(e[0])} {prefix}{rename(e[1])} {v:.6g}".replace(f"{prefix}0 ", "0 ").replace(f" {prefix}0 ", " 0 "))
    return lines


def deck(det, main, source, base, scale=None, diode_pf=DIODE_PF, body=""):
    dv, dn = det
    mv, mn = main
    d_allow = {"/PD_K", "/VREF_1V0", "/DET_OUT", "Net-(C1-Pad2)", "Net-(D1-A)"}
    m_allow = {"SIG_LO", "SIG_HI", "Net-(U5A--)", "Net-(U5B-+)", "Net-(U5B--)", "Net-(C21-Pad2)"}

    def pin(nets, ref, number_):
        return next(n for n, p in nets.items() if any(r == ref and q == number_ for r, q, _ in p))
    u = {k: "d" + rename(pin(dn, "U1", k)) for k in ("2", "3", "6")}
    m = {k: "m" + rename(pin(mn, "U5", k)) for k in ("1", "2", "3", "5", "6", "7")}
    rail = "d" + rename("/+3V3_DET")
    lines = [".title detector chain from the schematics", opamp("opa365", OPA365), opamp("tlv9062", TLV9062),
             ".model dclamp D(IS=1e-12 N=0.05)",
             f"Vd {rail} 0 3.3", "Va ma3V3A 0 3.3", f"Vb mBASE_SET 0 {base}",
             *passives(dn, dv, "d", d_allow, scale), *passives(mn, mv, "m", m_allow, scale),
             f"X1 {u['3']} {u['2']} {rail} 0 {u['6']} opa365",
             f"X2 {m['3']} {m['2']} ma3V3A 0 {m['1']} tlv9062",
             f"X3 {m['5']} {m['6']} ma3V3A 0 {m['7']} tlv9062",
             f"Vcable d{rename('/DET_OUT')} m{rename('/Detector signal/DET_IN')} 0",
             f"Cpd {u['2']} 0 {diode_pf + TRACE_PF}p",
             f"Ipd {u['2']} 0 {source}", body, ".end"]
    return "\n".join(lines)


def spice(text):
    with tempfile.TemporaryDirectory() as t:
        p = pathlib.Path(t, "x.cir")
        p.write_text(text)
        r = subprocess.run(["ngspice", "-b", str(p)], capture_output=True, text=True, cwd=t)
        data = {f.stem: np.loadtxt(f, ndmin=2) for f in pathlib.Path(t).glob("*.txt")}
        if not data:
            raise SystemExit(r.stdout[-3000:] + r.stderr[-3000:] + text)
        return data


def base_for(stray_na):
    """Offset setting that puts the high-gain channel's rest level at 0.24 V, as the firmware does."""
    lo = 3.3 * 43.2 / 143.2 + stray_na * 0.499e-3
    return (16 * lo - 0.24) / 15


def ac(det, main, stray=10.0, **kw):
    d = spice(deck(det, main, f"DC {stray}n AC 1", base_for(stray), body=f"""
.control
set wr_singlescale
set wr_vecnames=0
ac dec 60 1k 100meg
wrdata ac.txt vdb(mSIG_LO) vdb(mSIG_HI)
noise v(mSIG_HI) Ipd dec 60 100 100meg
setplot noise1
wrdata nhi.txt onoise_spectrum
reset
noise v(mSIG_LO) Ipd dec 60 100 100meg
setplot noise3
wrdata nlo.txt onoise_spectrum
.endc""", **kw))
    a = d["ac"]
    out = {}
    for i, ch in ((1, "low"), (2, "high")):
        f, g = a[:, 0], a[:, i]
        out[ch] = (10**(g[0] / 20), np.interp(-(g[0] - 3), -g[f > 3e4], f[f > 3e4]), g.max() - g[0])
    for k, ch in (("nhi", "high"), ("nlo", "low")):
        f, n = d[k][:, 0], d[k][:, 1]
        shot = 2 * 1.602e-19 * (stray + 2) * 1e-9
        g = np.interp(f, a[:, 0], 10**(a[:, 2 if ch == "high" else 1] / 20))
        band = f > 1e3        # the firmware removes anything slower
        out[ch + " noise nA"] = math.sqrt(np.trapezoid(((n**2) + shot * g**2)[band], f[band])) / out[ch][0] * 1e9
    return out


def response(det, main, freqs, stray=10.0, **kw):
    """At freqs (Hz): complex gain of both channels in V per A, and noise in V per root Hz without shot noise."""
    d = spice(deck(det, main, f"DC {stray}n AC 1", base_for(stray), body="""
.control
set wr_singlescale
set wr_vecnames=0
ac dec 60 10 100meg
wrdata ac.txt vr(mSIG_LO) vi(mSIG_LO) vr(mSIG_HI) vi(mSIG_HI)
noise v(mSIG_LO) Ipd dec 60 10 100meg
setplot noise1
wrdata nlo.txt onoise_spectrum
reset
noise v(mSIG_HI) Ipd dec 60 10 100meg
setplot noise3
wrdata nhi.txt onoise_spectrum
.endc""", **kw))
    a = d["ac"]
    x = np.log(np.maximum(freqs, 10))
    lx = np.log(a[:, 0])
    gain = [np.interp(x, lx, a[:, i]) + 1j * np.interp(x, lx, a[:, i + 1]) for i in (1, 3)]
    noise = [np.interp(x, np.log(d[k][:, 0]), d[k][:, 1]) for k in ("nlo", "nhi")]
    return gain, noise


def pulse(det, main, peak_na, width_us=18.0, stray=10.0, stop_us=300, **kw):
    """Voltages at the converter for one Gaussian scatter signal, 1/e2 full width width_us."""
    s = width_us / 4
    body = f"""
Bpd2 dPDX 0 V=0
Bflash d_PD_K 0 I={peak_na * 1e-9:.6g}*exp(-0.5*((time-60u)/{s}u)^2)
.control
set wr_singlescale
set wr_vecnames=0
tran 0.1u {stop_us}u 0 0.1u
wrdata tr.txt v(mSIG_LO) v(mSIG_HI)
.endc"""
    return spice(deck(det, main, f"DC {stray}n", base_for(stray), body=body, **kw))["tr"]


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("detector")
    ap.add_argument("main")
    o = ap.parse_args()
    det, main = read(o.detector), read(o.main)
    r = ac(det, main)
    for ch in ("low", "high"):
        g, bw, peak = r[ch]
        print(f"{ch:4} gain channel: {g / 1e6:.3f} V per uA, bandwidth {bw / 1e3:.0f} kHz, peaking {peak:.2f} dB, "
              f"noise {r[ch + ' noise nA']:.3f} nA at the converter (converter's own steps not included)")
    print("\nScatter in nA, height read back in nA: low, high channel (18 us scatter signal)")
    for na in (5.2, 17.5, 72.6, 300, 400, 2860, 4400, 10000, 40000):
        t = pulse(det, main, na, stop_us=400)
        rest = t[(t[:, 0] > 20e-6) & (t[:, 0] < 35e-6)].mean(0)
        h = t[:, 1:].max(0) - rest[1:]
        late = np.flatnonzero(np.abs(t[:, 2] - rest[2]) > 0.01)
        back = t[late[-1], 0] * 1e6 - 60 if len(late) else 0
        print(f"  {na:7.1f}   {h[0] / r['low'][0] * 1e9:9.1f} {h[1] / r['high'][0] * 1e9:9.1f}   high channel back to rest {back:.0f} us after the peak")
    print("\nWorst parts: bandwidth and height kept at 18 us")
    for name, sc, pf in (("diode 70 pF, C1 -0.25 pF", {"dC1": 0.875}, 70), ("diode 25 pF, C1 +0.25 pF and 0.3 pF from the board", {"dC1": 1.275}, 25)):
        a = ac(det, main, scale=sc, diode_pf=pf)
        t = pulse(det, main, 5.2, scale=sc, diode_pf=pf)
        rest = t[(t[:, 0] > 20e-6) & (t[:, 0] < 35e-6)].mean(0)
        print(f"  {name:52s} {a['low'][1] / 1e3:.0f} kHz, peaking {a['low'][2]:.2f} dB, {100 * (t[:, 2].max() - rest[2]) / a['high'][0] / 5.2e-9:.1f}% kept, noise {a['high noise nA']:.3f} nA")
