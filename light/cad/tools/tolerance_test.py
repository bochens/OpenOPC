#!/usr/bin/env python3
"""Finds the gaps in the 3D model that a printing error could close.

    python3 tolerance_test.py ../openopc_light.step [output folder]

A printed face may be up to PRINT mm out, and a bought part up to BOUGHT mm. Two parts that stand closer
than their two errors added up could touch, although they don't in the drawing. Parts that touch in the
drawing on purpose are listed as contacts. Parts of the same circuit board are left out.
"""
import json
import os
import sys

import fcl
import numpy as np

import assembly_test as test

PRINT, BOUGHT = 0.15, 0.05          # guesses for a tuned home printer
PRINTED = {"Base", "Optics block", "Mirror cell", "Inlet nozzle", "Outlet elbow", "Laser sleeve", "Lens tube",
           "Beam trap", "Air manifold", "Monitor cap", "Cover", "Inlet funnel", "Hose fitting", "Focus wheel",
           "Air manifold lid", "Pump link", "Pump deck", "Pump spacer"}


def main(path, out=None):
    m = test.Model(path)
    parts = [p for p in m.parts if p["name"] not in test.SOFT]
    contacts, tight, checked = set(), {}, 0
    for i, p in enumerate(parts):
        for q in parts[i + 1:]:
            if p["name"].startswith("Part on") and q["name"].startswith("Part on"):
                continue
            allowed = sum(PRINT if n in PRINTED else BOUGHT for n in (p["name"], q["name"]))
            if np.any(p["box"][0] - allowed > q["box"][1]) or np.any(q["box"][0] - allowed > p["box"][1]):
                continue
            checked += 1
            key = tuple(sorted((p["name"], q["name"])))
            if test.hits(p["solid"], q["solid"]):
                contacts.add(key)
                continue
            answer = fcl.DistanceResult()
            gap = fcl.distance(p["solid"], q["solid"], fcl.DistanceRequest(enable_nearest_points=True), answer)
            if gap < 0.012:
                contacts.add(key)
            elif gap < allowed:
                at = [round(float(v), 1) for v in answer.nearest_points[0]]
                if key not in tight or gap < tight[key][0]:
                    tight[key] = (round(float(gap), 3), round(allowed, 2), at)
    print("%d close pairs measured, %d touch on purpose or by thread, %d could close" % (checked, len(contacts), len(tight)))
    for (a, b), (gap, allowed, at) in sorted(tight.items(), key=lambda t: t[1][0]):
        print("  %.2f mm, errors up to %.2f: %s and %s at %s" % (gap, allowed, a, b, at))
    if out:
        json.dump({"contacts": sorted(contacts), "tight": [[*k, *v] for k, v in tight.items()], "pairs": checked},
                  open(os.path.join(out, "tolerance.json"), "w"), indent=1)


if __name__ == "__main__":
    main(*sys.argv[1:3])
