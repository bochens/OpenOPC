"""Build Trio on paper, in the order of ../README.md, one part at a time.

    python assembly_steps.py

Every step is checked backwards, with everything fitted before it still in place: the part must leave the way it came in, and a real
hex key or driver must reach each screw and have room to turn. Rubber, hoses and cables are fitted by hand and are not simulated.
Writes results/assembly_steps.csv.
"""
import csv
import multiprocessing as mp

import manifold3d as m3
import numpy as np

import model

X, Y, Z = np.eye(3)
SOFT = ("hose_", "cable_", "tube_flow", "tube_jet", "tube_chamber", "flow_coil", "coil_sleeve", "tee_clean", "glue", "seal_")
KEY = {0: 1.5, 2: 1.5, 2.5: 2.0, 3: 2.5, 4: 3.0}                       # screw thread: width of its key, mm. 0 is a set screw
LEGS = {1.5: (14, 45), 2.0: (16, 50), 2.5: (18, 56), 3.0: (20, 63)}    # short and long leg of an L key
SENSORS = ("ring", "45", "90", "135", "tilt")
solids, start = {}, {}


def like(*prefixes):
    return sorted(n for n in solids if n.startswith(prefixes))


def out_of_block(sensor):
    return model.screw(f"sensor_screw_{sensor}1")[1]


def plan():
    """(module, what, kind, parts, way out or extra screw length, parts that give way)"""
    m, steps = "laser arm", []

    def add(what, parts, *way, give=()):
        steps.append((m, what, "part", parts, way, give))

    def hand(what, parts):
        steps.append((m, what, "by hand", parts, (), ()))

    def screws(what, parts, extra=3.0):
        steps.append((m, what, "screw", parts, extra, ()))

    def join(what, other, *way):
        steps.append((m, what, "join", other, way, ()))

    hand("start", ["laser_arm"])
    add("four mirrors into their slots", like("mirror_"), (Z, 30))
    add("width lens, spacer, sheet lens, seal", ["width_lens", "lens_spacer", "sheet_lens", "arm_seal"], (X, 45))
    hand("glue round the sheet lens", ["glue_sheet"])
    add("black plug, violet side", ["plug_violet"], (-Y, 12))
    add("black plug, green side", ["plug_green"], (Y, 12))
    for c in ("violet", "red", "green"):
        add(f"{c} laser with its rubber ring and putty", [f"{p}_{c}" for p in ("laser", "diode", "lens", "focus_ring", "sleeve", "putty")], (-X, 45),
            give=(f"aim_ball_{c}", f"aim_spring_{c}"))
    hand("a nylon ball and a spring under each laser", like("aim_ball", "aim_spring"))
    screws("set screws behind the springs", like("aim_back"))
    screws("aiming screws", like("aim_screw"))
    m = "top tray"
    hand("start", ["top_tray"])
    add("air flow sensor", ["flow_sensor"], (X, 5), (Z, 45))
    add("plug of the flow sensor", ["flow_plug"], (-X, 12))
    screws("screws of the flow sensor", like("fs_screw"), 0.5)
    for s, way in (("a", -Y), ("b", Y)):
        add(f"cover switch {s}", [f"switch_{s}"], (way, 12))
        hand(f"nuts of switch {s}", like(f"switch_{s}_nut"))
        screws(f"screws of switch {s}", like(f"switch_{s}_screw"))
    m = "optics block"
    hand("start", ["block"])
    add("beam trap tube with its mirror", ["trap_tube", "trap_mirror"], (Z, 48))
    add("white patch and frame of the brightness monitor", ["monitor_frame", "monitor_white"], (-Z, 12))
    add("brightness monitor", ["monitor"], (-Z, 12))
    screws("screws of the monitor", like("monitor_screw"))
    add("outlet funnel", ["outlet"], (-Z, 45))
    hand("black silicone and lens glue", like("seal_", "glue4", "glue9", "glue1", "gluet", "gluer", "glue_wide"))
    for s in SENSORS:
        add(f"lens stack, {s}", [p + s for p in ("front", "gap", "rear", "tube", "press")], (out_of_block(s), 35))
        add(f"light sensor, {s}", [f"sensor{s}"], (out_of_block(s), 15))
        screws(f"screws of light sensor {s}", like(f"sensor_screw_{s}"))
    add("violet lens tube with its filter", ["wide_tube", "wide_lens", "wide_ring1", "wide_ring2", "wide_ring3", "violet_filter", "focus_lens", "wide_press"], (Y, 40))
    add("cap of the violet lens tube", ["wide_cap"], (Y, 15))
    screws("screws of the cap", like("cap_screw"))
    add("violet light sensor on its washers", ["focus_washers", "sensorwide"], (Y, 15))
    screws("screws of the violet sensor", like("sensor_screw_wide"))
    add("nozzle with its O-ring", ["nozzle", "oring"], (Z, 45))
    screws("screws of the nozzle", like("nozzle_screw"))
    add("needle holder with needle and inlet tube", ["needle_holder", "needle", "needle_sleeve", "inlet_tube"], (Z, 65))
    hand("hose barbs of the nozzle", ["barb1", "barb2", "barb3", "coil_sleeve"])
    join("laser arm onto the optics block", "laser arm", (-X, 20))
    screws("screws between arm and block", like("arm_screw"))
    join("top tray onto the laser arm", "top tray", (Z, 40))
    screws("screws of the top tray", like("tray_screw"))
    hand("foil tape over the focus slots, pressure barb", ["focus_tape", "barb_chamber"])
    add("clean-air filter into its clips", ["filter_clean"], (Z, 35), give=("top_tray",))
    hand("flow coil, hose tee", ["flow_coil", "tee_clean"])
    core, m = m, "board plate"
    hand("start", ["board_frame", "heat_pad"])
    add("main board, with its USB plug", ["main_board", "usb_plug"], (Z, 100))
    screws("screws of the board", like("board_screw"))
    m = "cover"
    hand("start", ["cover", "collar", "collar_seal", "power_socket", "data_socket", "data_seal"])
    m = "base"
    hand("start, with vent and feet", ["base", "vent", *like("foot")])
    add("pump between its soft pads", ["pump_pad", "pump", "pump_pad_top"], (Z, 45))
    add("clamp over the pump, with the sample filter in it", ["pump_strap", "filter_jet"], (Z, 45))
    screws("screws of the clamp", like("clamp_screw"))
    add("cover gasket", ["gasket"], (Z, 20))
    join("optical core down onto its three posts", core, (Z, 110))
    screws("screws of the core, from below", like("block_screw"))
    hand("hoses", like("hose_"))
    join("board plate in from the side", "board plate", (Z, 3.5), (Y, 60))
    screws("screws of the board plate, from below", like("frame_screw"))
    hand("cables and thin tubes", like("cable_", "tube_flow", "tube_jet", "tube_chamber"))
    join("cover straight down", "cover", (Z, 110))
    screws("screws of the cover, from below", like("cover_screw"))
    add("rain hat, pushed onto the tube", ["rain_hat"], (Z, 20))
    return steps


def blocked(parts, here, way):
    """slide the parts out, 1 mm at a time. '' if the way is free, else what they hit"""
    others, done = [(o, solids[o], model.box(solids[o])) for o in here if o not in parts], np.zeros(3)
    for direction, length in way:
        for t in np.r_[0.25, 0.5, np.arange(1, length + 1e-6)]:
            shift = done + direction * t
            for n in parts:
                b = model.box(solids[n]) + np.r_[shift, shift]
                for o, solid, c in others:
                    if (n, o) in model.THREADED or (b[:3] > c[3:] - 1e-3).any() or (c[:3] > b[3:] - 1e-3).any():
                        continue
                    if (solids[n].translate(shift.tolist()) ^ solid).volume() > 0.03 + start.get(frozenset((n, o)), 0):
                        return f"{n} hits {o} after {t:g} mm"
        done = done + direction * length
    return ""


def rod(at, along, length, radius):
    u = np.cross(along, X if abs(along[0]) < 0.9 else Y)
    u /= np.linalg.norm(u)
    return m3.Manifold.cylinder(length, radius, radius, 24).transform(np.c_[u, np.cross(along, u), along, at].tolist())


def tool(name, here):
    """a driver from straight behind, else a ball-end key leaning by up to 20 degrees, else the short leg of an L key with 60 degrees of swing"""
    seat, out, size, _ = model.screw(name)
    key, top = KEY[size], seat + out * size
    r = 0.58 * key
    boxes = [(o, solids[o], model.box(solids[o])) for o in here if o != name]

    def hits(t):
        c = model.box(t)
        return any((c[:3] < b[3:]).all() and (b[:3] < c[3:]).all() and (t ^ s).volume() > 0.02 for _, s, b in boxes)

    def driver(along):
        return hits(rod(top + along * 0.1, along, 100, r) + rod(top + along * 100, along, 90, 9))

    if not driver(out):
        return "straight driver"
    u = np.cross(out, X if abs(out[0]) < 0.9 else Y)
    u /= np.linalg.norm(u)
    v = np.cross(out, u)
    for lean in (10, 20):
        for a in np.radians(np.arange(0, 360, 15)):
            if not driver(out * np.cos(np.radians(lean)) + (u * np.cos(a) + v * np.sin(a)) * np.sin(np.radians(lean))):
                return f"ball-end key, leaning {lean} degrees"
    short, long = LEGS[key]
    free = [not hits(rod(top + out * 0.1, out, short, r) + rod(top + out * (short - r), u * np.cos(a) + v * np.sin(a), long, r)) for a in np.radians(np.arange(0, 360, 10))]
    run = best = 0
    for f in free + free:
        run = run + 1 if f else 0
        best = max(best, run)
    return f"L key, {min(360, 10 * (best - 1))} degrees of swing" if best >= 7 else ""


def check(job):
    module, what, kind, parts, way, here, give = job
    hard = {h for h in here if not h.startswith(SOFT)} - set(give)
    if kind != "screw":
        moving = {p for p in parts if not p.startswith(SOFT)}
        hit = blocked(moving, hard, way)
        return module, what, "", hit, not hit
    seat, out, size, length = model.screw(parts[0])
    hit, reach = blocked({parts[0]}, hard, [(out, length + way)]), tool(parts[0], here - {parts[0]})
    return module, f"{what}: {parts[0]}", reach or "NO TOOL FITS", hit, not hit and bool(reach)


if __name__ == "__main__":
    solids.update(model.parts())
    built, jobs, everything = {}, [], list(solids)
    for module, what, kind, parts, way, give in plan():
        have = built.setdefault(module, set())
        if kind == "join":
            jobs.append((module, what, kind, sorted(built[parts]), way, set(have), give))
            have |= built[parts]
            continue
        if kind == "screw":
            jobs += [(module, what, kind, [n], way, have | set(parts) - {n}, give) for n in parts]
        elif kind == "part":
            jobs.append((module, what, kind, parts, way, set(have), give))
        have |= set(parts)
    missing = sorted(set(everything) - built["base"])
    print("not in the plan:", *(missing or ["nothing"]))
    for i, a in enumerate(everything):                                # parts drawn a hair into each other, such as a pressed cable end
        for b in everything[i + 1:]:
            p, q = model.box(solids[a]), model.box(solids[b])
            if (p[:3] < q[3:]).all() and (q[:3] < p[3:]).all() and (shared := (solids[a] ^ solids[b]).volume()) > 1e-3:
                start[frozenset((a, b))] = shared
    with mp.get_context("fork").Pool() as pool:
        rows = pool.map(check, jobs, chunksize=1)
    (model.HERE / "results").mkdir(exist_ok=True)
    with open(model.HERE / "results/assembly_steps.csv", "w", newline="") as f:
        csv.writer(f).writerows([["module", "step", "tool", "blocked by", "result"], *[(*r[:4], "passed" if r[4] else "FAILED") for r in rows]])
    for r in rows:
        if not r[4]:
            print("FAILED", *r[:4], sep=" | ")
    print(f"{len(rows)} steps, {sum(r[4] for r in rows)} passed, {sum(bool(r[2]) for r in rows)} of them screws")
