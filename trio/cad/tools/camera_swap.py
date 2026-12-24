"""Put the camera holder back into a finished Trio, on paper: what has to come out, and whether each piece is free to leave.

    python camera_swap.py

The pieces are taken out of the finished instrument in the order of ../README.md, "Camera into a finished instrument". Plugs, hoses and
cables are pulled by hand and are not simulated. Each piece must slide out without touching what is still in place, and a hex key must
reach every screw that holds it. Writes results/camera_swap.csv.
"""
import csv

import assembly_steps as steps
import model

X, Y, Z = steps.X, steps.Y, steps.Z


def hard(names):
    return {n for n in names if not n.startswith(steps.SOFT)}


def modules():
    """{module: its parts}, as assembly_steps builds them"""
    built = {}
    for module, what, kind, parts, way, give in steps.plan():
        have = built.setdefault(module, set())
        have |= built[parts] if kind == "join" else set(parts)
    return built


def main():
    steps.solids.update(model.parts())
    solids = steps.solids
    names = list(solids)
    for i, a in enumerate(names):                                     # parts drawn a hair into each other, such as a pressed cable end
        for b in names[i + 1:]:
            p, q = model.box(solids[a]), model.box(solids[b])
            if (p[:3] < q[3:]).all() and (q[:3] < p[3:]).all() and (shared := (solids[a] ^ solids[b]).volume()) > 1e-3:
                steps.start[frozenset((a, b))] = shared
    built = modules()
    like = steps.like
    cover = hard(built["cover"]) | set(like("rain_hat", "air_probe", "probe_cap"))
    sensor = {"flow_sensor", *like("fs_screw")}
    arm_screws, core_screws = set(like("arm_screw")), set(like("block_screw"))
    core = (hard(built["optics block"]) | set(like("barb_chamber", "focus_tape", "flow_passage", "passage_bush"))) - sensor - {"filter_clean", "flow_plug"}
    block = core - hard(built["laser arm"]) - hard(built["top tray"]) - set(like("tray_screw", "barb_chamber", "focus_tape")) - arm_screws
    battery_door, card_door = set(like("battery_door", "door_seal", "door_screw")), set(like("card_door"))
    unplugged = {"card_ribbon", "usb_plug", "usb_elbow", "lamp_plug", "supply_plug", "key_plug"}
    here = hard(names) - unplugged
    rows = []

    def out(what, parts, way, here):
        hit = steps.blocked(parts, here - parts, way)
        rows.append([what, len(parts), "", hit, "passed" if not hit else "FAILED"])

    def key(what, screws, here):
        for n in sorted(screws):
            reach = steps.tool(n, here - {n})
            rows.append([f"{what}: {n}", 1, reach or "NO TOOL FITS", "", "passed" if reach else "FAILED"])

    key("screws of the battery door", like("door_screw"), here)
    here -= set(like("door_screw"))
    out("battery door: up 2.3 mm off its hooks, then out", battery_door - set(like("door_screw")), [(Z, 2.3), (-X, 30)], here)
    here -= battery_door
    key("screw of the card door", {"card_door_screw"}, here)
    here -= {"card_door_screw"}
    out("card door: down 2.5 mm, then out", card_door - {"card_door_screw"}, [(-Z, 2.5), (Y, 30)], here)
    here -= card_door
    key("cover screws, from below", like("cover_screw"), here)
    key("core screws, from below", core_screws, here)
    here -= set(like("cover_screw")) | core_screws
    out("cover straight up, with rain hat and air probe", cover, [(Z, 110)], here)
    here -= cover
    out("clean-air filter up out of its clips, with the flow tube wound round it", {"filter_clean"}, [(Z, 35)], here - {"top_tray"})   # the clips spring open
    here -= {"filter_clean"}
    out("plug of the flow sensor, 12 mm back", {"flow_plug"}, [(-X, 12)], here)
    here -= {"flow_plug"}
    key("screws of the flow sensor", like("fs_screw"), here)
    out("flow sensor with its two screws: 5 mm off its wall, then up", sensor, [(X, 5), (Z, 45)], here)
    here -= sensor
    out("core straight up: laser arm, top tray and optics block in one piece", core, [(Z, 110)], here)
    bench = set(core)
    key("on the bench, screws between arm and block", arm_screws, bench)
    out("on the bench, optics block 20 mm off the arm", block, [(X, 20)], bench - arm_screws)
    (model.HERE / "results").mkdir(exist_ok=True)
    with open(model.HERE / "results/camera_swap.csv", "w", newline="") as f:
        csv.writer(f).writerows([["step", "parts moved", "tool", "blocked by", "result"], *rows])
    for r in rows:
        print(*r, sep=" | ")
    print(f"{len(rows)} steps, {sum(r[4] == 'passed' for r in rows)} passed")


if __name__ == "__main__":
    main()
