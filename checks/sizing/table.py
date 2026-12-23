"""Side-by-side table of the four instruments, from the files that sizing.py --save wrote.

    python table.py [DIR]
"""
import json
import pathlib
import sys

where = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "results")
runs = [json.loads((where / f"{n}.json").read_text()) for n in ("nano", "micro", "light", "trio") if (where / f"{n}.json").exists()]


def row(name, f):
    print("| " + " | ".join([name] + [f(o) for o in runs]) + " |")


def small(o, case, kind):
    c = o["cases"][case]
    blind = c["trigger"]["channel"] in c["trigger"]["blinded"]
    return "blind" if blind else f"{c['smallest'][kind]:.2f}"


row("", lambda o: o["instrument"].replace("OpenOPC ", ""))
print("| --- " * (len(runs) + 1) + "|")
row("Required range, um", lambda o: f"{o['claimed'][0]} to {o['claimed'][1]}")
row("Smallest outdoor particle, um: good / **expected** / bad case", lambda o: " / ".join([small(o, "good", "outdoor"), f"**{small(o, 'expected', 'outdoor')}**", small(o, "bad", "outdoor")]))
row("Smallest calibration sphere, um, expected", lambda o: small(o, "expected", "calibration spheres"))
row("Largest outdoor particle, um", lambda o: f"{min(o['cases']['expected']['largest']['outdoor'], 40):.0f}" + ("+" if o["cases"]["expected"]["largest"]["outdoor"] > 40 else ""))
for k, name in ((2, "Largest size error, outdoor"), (3, "Two sizes told apart from a ratio of"), (4, "Missed at 1,000 particles per cm3"), (5, "Worst count error in known mixtures")):
    def cell(o, k=k):
        _, v, _, good = o["verdict"][k]
        return (f"{v:.2f}" if k == 3 else f"{v:.0f}%") + ("" if good else " **fails**")
    row(name, cell)


def pm(o, air, cut, chance=False):
    x = o["cases"]["expected"]["pm"][air][cut]
    return f"{100 * x['error']:+.0f}%" if not chance else f"{100 * x['chance_minute']:.0f}% / {100 * x['chance_hour']:.0f}%"


row("PM10 error: city air / smoke / dust", lambda o: " / ".join(pm(o, a, "10") for a in ("city air", "smoke", "dust")) + (" (limit 50%)" if o["claims_pm"] else ""))
row("PM2.5 error: city air / smoke / dust", lambda o: " / ".join(pm(o, a, "2.5") for a in ("city air", "smoke", "dust")))
row("PM10 in city air, chance error of one minute / one hour", lambda o: pm(o, "city air", "10", True))
KINDS = ("calibration spheres", "sulfate-like", "moist", "mineral dust")


def worst(o):
    c, (low, high) = o["cases"]["expected"]["size_error"], o["claimed"]
    v, k, d = max((abs(x[0]), k, d) for k in KINDS for d, x in c[k].items() if x and low <= float(d) <= high)
    return f"{100 * c[k][d][0]:+.0f}% ({k}, {d} um)"


row("Largest size error, other particles (not a rule)", worst)
for kind in ("moist", "sulfate-like"):
    row(f"City air of {kind} particles: count from the smallest required size up", lambda o, kind=kind: f"{100 * o['cases']['expected']['mixture']['city air, ' + kind]['total']:+.0f}%")
row("Scatter over noise at 0.3 um, outdoor", lambda o: f"{o['cases']['expected']['flash_over_noise']['outdoor']['0.3']:.0f}")
row("Stray light in the expected case, nW", lambda o: f"{o['cases']['expected']['trigger']['stray_nw']:.0f}")
row("Stray light traced in the drawn parts, nW", lambda o: " / ".join("none yet" if v is None else f"{v:.2g}" for v in dict.fromkeys(o["traced_nw"].values())))
row("Assumed inputs", lambda o: str(sum(i["kind"] == "assumed" for i in o["inputs"])))
row("**Passes**", lambda o: f"{sum(v[3] for v in o['verdict'])} of {len(o['verdict'])}")
